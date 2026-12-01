// Tests for src/hashtable.c
#include <gtest/gtest.h>
#include <string>

extern "C" {
#include <pthread.h>
#include "hashtable.h"
}

// A new empty table for every test
class HashTableTest : public ::testing::Test {
protected:
    HashTable table;
    void SetUp() override { ht_init(&table); }
    void TearDown() override { ht_free(&table); }
};

TEST_F(HashTableTest, SetAndGet) {
    char value[MAX_VALUE_LEN + 1];
    EXPECT_EQ(ht_set(&table, "name", "Aziz", 0), STATUS_OK);
    EXPECT_EQ(ht_get(&table, "name", value), STATUS_OK);
    EXPECT_STREQ(value, "Aziz");
}

TEST_F(HashTableTest, GetMissingKey) {
    char value[MAX_VALUE_LEN + 1];
    EXPECT_EQ(ht_get(&table, "nothing", value), STATUS_NOT_FOUND);
}

TEST_F(HashTableTest, SetTwiceReplacesValue) {
    char value[MAX_VALUE_LEN + 1];
    ht_set(&table, "k", "first", 0);
    ht_set(&table, "k", "second", 0);
    ht_get(&table, "k", value);
    EXPECT_STREQ(value, "second");
    EXPECT_EQ(ht_count(&table), 1);
}

TEST_F(HashTableTest, Delete) {
    ht_set(&table, "k", "v", 0);
    EXPECT_EQ(ht_delete(&table, "k"), 1);
    EXPECT_EQ(ht_delete(&table, "k"), 0);
    EXPECT_FALSE(ht_exists(&table, "k"));
}

TEST_F(HashTableTest, ManyKeysAllFound) {
    // 3000 keys in 1024 buckets: many buckets get a linked list
    char key[32];
    for (int i = 0; i < 3000; i++) {
        snprintf(key, sizeof(key), "key%d", i);
        ASSERT_EQ(ht_set(&table, key, "x", 0), STATUS_OK);
    }
    EXPECT_EQ(ht_count(&table), 3000);
    EXPECT_TRUE(ht_exists(&table, "key0"));
    EXPECT_TRUE(ht_exists(&table, "key2999"));
}

TEST_F(HashTableTest, TooLongIsRejected) {
    std::string long_key(MAX_KEY_LEN + 1, 'a');
    std::string long_value(MAX_VALUE_LEN + 1, 'b');
    EXPECT_EQ(ht_set(&table, long_key.c_str(), "v", 0), STATUS_TOO_LONG);
    EXPECT_EQ(ht_set(&table, "k", long_value.c_str(), 0), STATUS_TOO_LONG);
}

TEST_F(HashTableTest, Increment) {
    long long result = 0;
    EXPECT_EQ(ht_incr(&table, "visits", 1, &result), STATUS_OK);
    EXPECT_EQ(result, 1);
    EXPECT_EQ(ht_incr(&table, "visits", 1, &result), STATUS_OK);
    EXPECT_EQ(result, 2);
    EXPECT_EQ(ht_incr(&table, "visits", -5, &result), STATUS_OK);
    EXPECT_EQ(result, -3);
}

TEST_F(HashTableTest, IncrementText) {
    long long result = 0;
    ht_set(&table, "name", "Aziz", 0);
    EXPECT_EQ(ht_incr(&table, "name", 1, &result), STATUS_NOT_INTEGER);
}

TEST_F(HashTableTest, IncrementTooBig) {
    long long result = 0;
    ht_set(&table, "big", "999999999999999999", 0);
    EXPECT_EQ(ht_incr(&table, "big", 1, &result), STATUS_OUT_OF_RANGE);
}

TEST_F(HashTableTest, ExpiredKeyIsGone) {
    // expiry time already in the past
    ht_set(&table, "old", "v", time(NULL) - 1);
    EXPECT_FALSE(ht_exists(&table, "old"));
    EXPECT_EQ(ht_count(&table), 0);
}

TEST_F(HashTableTest, Ttl) {
    EXPECT_EQ(ht_ttl(&table, "nothing"), -2);
    ht_set(&table, "k", "v", 0);
    EXPECT_EQ(ht_ttl(&table, "k"), -1);
    EXPECT_EQ(ht_expire(&table, "k", 100), 1);
    EXPECT_GE(ht_ttl(&table, "k"), 99);
    EXPECT_EQ(ht_expire(&table, "nothing", 100), 0);
}

TEST_F(HashTableTest, KeysWithPattern) {
    char keys[MAX_KEYS_REPLY][MAX_KEY_LEN + 1];
    ht_set(&table, "user:1", "a", 0);
    ht_set(&table, "user:2", "b", 0);
    ht_set(&table, "page", "c", 0);
    EXPECT_EQ(ht_keys(&table, "user:*", keys, MAX_KEYS_REPLY), 2);
    EXPECT_EQ(ht_keys(&table, "*", keys, MAX_KEYS_REPLY), 3);
}

TEST(PatternTest, Recursion) {
    EXPECT_TRUE(match_pattern("*", "anything"));
    EXPECT_TRUE(match_pattern("user:*", "user:42"));
    EXPECT_TRUE(match_pattern("h?llo", "hello"));
    EXPECT_FALSE(match_pattern("h?llo", "heello"));
    EXPECT_FALSE(match_pattern("user:*", "page"));
}

TEST(HashTest, BucketIndexUsesMask) {
    // & (NUM_BUCKETS - 1) must give the same as % NUM_BUCKETS
    unsigned long h = hash_key("name");
    EXPECT_EQ(h & (NUM_BUCKETS - 1), h % NUM_BUCKETS);
}

// 8 threads each do INCR 1000 times on the same key.
// Thanks to the mutex, no update is lost.
static void *incr_many_times(void *arg) {
    HashTable *t = (HashTable *)arg;
    long long result;
    for (int i = 0; i < 1000; i++) {
        ht_incr(t, "counter", 1, &result);
    }
    return NULL;
}

TEST_F(HashTableTest, ThreadsDoNotLoseUpdates) {
    pthread_t threads[8];
    char value[MAX_VALUE_LEN + 1];
    for (int i = 0; i < 8; i++) {
        pthread_create(&threads[i], NULL, incr_many_times, &table);
    }
    for (int i = 0; i < 8; i++) {
        pthread_join(threads[i], NULL);
    }
    ht_get(&table, "counter", value);
    EXPECT_STREQ(value, "8000");
}
