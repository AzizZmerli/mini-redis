// Tests for src/hashtable.c
#include <gtest/gtest.h>

extern "C" {
#include "hashtable.h"
}

class HashTableTest : public ::testing::Test {
protected:
    HashTable table;
    char value[MAX_VALUE_LEN + 1];
    void SetUp() override { ht_init(&table); }
    void TearDown() override { ht_free(&table); }
};

TEST_F(HashTableTest, SetGetDelete) {
    EXPECT_EQ(ht_set(&table, "name", "Aziz", 0), STATUS_OK);
    EXPECT_EQ(ht_get(&table, "name", value), STATUS_OK);
    EXPECT_STREQ(value, "Aziz");
    EXPECT_EQ(ht_delete(&table, "name"), 1);
    EXPECT_EQ(ht_delete(&table, "name"), 0);
    EXPECT_EQ(ht_get(&table, "name", value), STATUS_NOT_FOUND);
}

TEST_F(HashTableTest, ManyKeysInLinkedLists) {
    char key[16];
    for (int i = 0; i < 3000; i++) {        // more keys than buckets
        snprintf(key, sizeof(key), "key%d", i);
        ASSERT_EQ(ht_set(&table, key, key, 0), STATUS_OK);
    }
    EXPECT_EQ(ht_get(&table, "key2999", value), STATUS_OK);
    EXPECT_STREQ(value, "key2999");
}

TEST_F(HashTableTest, Incr) {
    long long result = 0;
    EXPECT_EQ(ht_incr(&table, "visits", &result), STATUS_OK);
    EXPECT_EQ(ht_incr(&table, "visits", &result), STATUS_OK);
    EXPECT_EQ(result, 2);
    ht_set(&table, "name", "Aziz", 0);
    EXPECT_EQ(ht_incr(&table, "name", &result), STATUS_NOT_INTEGER);
}

TEST_F(HashTableTest, ExpireAndTtl) {
    ht_set(&table, "old", "v", time(NULL) - 1);         // already expired
    EXPECT_EQ(ht_get(&table, "old", value), STATUS_NOT_FOUND);
    ht_set(&table, "code", "1234", time(NULL) + 100);
    EXPECT_GE(ht_ttl(&table, "code"), 99);
    ht_set(&table, "k", "v", 0);
    EXPECT_EQ(ht_ttl(&table, "k"), -1);
    EXPECT_EQ(ht_ttl(&table, "nothing"), -2);
}

TEST_F(HashTableTest, KeysAndPatterns) {
    char out[256];
    ht_set(&table, "user:1", "a", 0);
    ht_set(&table, "user:2", "b", 0);
    ht_set(&table, "page", "c", 0);
    EXPECT_EQ(ht_keys(&table, "user:*", out, sizeof(out)), 2);
    EXPECT_EQ(ht_keys(&table, "*", out, sizeof(out)), 3);
    EXPECT_TRUE(match_pattern("h?llo", "hello"));
    EXPECT_FALSE(match_pattern("user:*", "page"));
}

TEST(HashTest, MaskSameAsModulo) {
    unsigned long h = hash_key("name");
    EXPECT_EQ(h & (NUM_BUCKETS - 1), h % NUM_BUCKETS);
}

// 8 threads x 1000 INCR on the same key: the mutex must not lose any
static void *incr_1000(void *arg) {
    long long result;
    for (int i = 0; i < 1000; i++) {
        ht_incr((HashTable *)arg, "counter", &result);
    }
    return NULL;
}

TEST_F(HashTableTest, ThreadsDoNotLoseUpdates) {
    pthread_t threads[8];
    for (int i = 0; i < 8; i++) pthread_create(&threads[i], NULL, incr_1000, &table);
    for (int i = 0; i < 8; i++) pthread_join(threads[i], NULL);
    ht_get(&table, "counter", value);
    EXPECT_STREQ(value, "8000");
}
