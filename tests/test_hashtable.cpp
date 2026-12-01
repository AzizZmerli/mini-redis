// Unit tests for the hash table (src/hashtable.c).
#include <gtest/gtest.h>
#include <cstdlib>
#include <string>
#include <thread>
#include <vector>

extern "C" {
#include "hashtable.h"
}

// A fixture creates a fresh table before each test and frees it after.
class HashTableTest : public ::testing::Test {
protected:
    HashTable *table = nullptr;
    void SetUp() override { table = ht_create(4); ASSERT_NE(table, nullptr); }
    void TearDown() override { ht_destroy(table); }

    // Small helper: returns the value as a std::string, or "<nil>".
    std::string get(const char *key) {
        char *value = nullptr;
        if (ht_get(table, key, &value) != STATUS_OK) return "<nil>";
        std::string result(value);
        free(value);
        return result;
    }
};

TEST_F(HashTableTest, CapacityIsRoundedUpToPowerOfTwo) {
    HashTable *t = ht_create(10);
    ASSERT_NE(t, nullptr);
    EXPECT_EQ(t->capacity, 16u);
    EXPECT_EQ(t->capacity & (t->capacity - 1), 0u);   // power of two check
    ht_destroy(t);
}

TEST_F(HashTableTest, SetThenGet) {
    EXPECT_EQ(ht_set(table, "name", "Aziz"), STATUS_OK);
    EXPECT_EQ(get("name"), "Aziz");
}

TEST_F(HashTableTest, GetMissingKey) {
    char *value = nullptr;
    EXPECT_EQ(ht_get(table, "missing", &value), STATUS_NOT_FOUND);
    EXPECT_EQ(value, nullptr);
}

TEST_F(HashTableTest, OverwriteKeepsOneEntry) {
    ht_set(table, "k", "v1");
    ht_set(table, "k", "v2");
    EXPECT_EQ(get("k"), "v2");
    EXPECT_EQ(ht_count(table), 1u);
}

TEST_F(HashTableTest, DeleteRemovesKey) {
    ht_set(table, "k", "v");
    EXPECT_EQ(ht_delete(table, "k"), STATUS_OK);
    EXPECT_EQ(ht_delete(table, "k"), STATUS_NOT_FOUND);
    EXPECT_FALSE(ht_exists(table, "k"));
}

TEST_F(HashTableTest, GrowsAndKeepsAllKeys) {
    // 4 buckets to start: inserting 1000 keys forces many resizes.
    for (int i = 0; i < 1000; i++) {
        std::string key = "key" + std::to_string(i);
        ASSERT_EQ(ht_set(table, key.c_str(), key.c_str()), STATUS_OK);
    }
    EXPECT_EQ(ht_count(table), 1000u);
    EXPECT_GE(table->capacity, 1024u);
    EXPECT_EQ(get("key0"), "key0");
    EXPECT_EQ(get("key999"), "key999");
}

TEST_F(HashTableTest, IncrementCreatesAndAdds) {
    long long result = 0;
    EXPECT_EQ(ht_incr_by(table, "counter", 1, &result), STATUS_OK);
    EXPECT_EQ(result, 1);
    EXPECT_EQ(ht_incr_by(table, "counter", 5, &result), STATUS_OK);
    EXPECT_EQ(result, 6);
    EXPECT_EQ(get("counter"), "6");
}

TEST_F(HashTableTest, IncrementRejectsText) {
    long long result = 0;
    ht_set(table, "name", "Aziz");
    EXPECT_EQ(ht_incr_by(table, "name", 1, &result), STATUS_NOT_INTEGER);
}

TEST_F(HashTableTest, IncrementDetectsOverflow) {
    long long result = 0;
    ht_set(table, "big", "9223372036854775807");   // LLONG_MAX
    EXPECT_EQ(ht_incr_by(table, "big", 1, &result), STATUS_OVERFLOW);
}

TEST_F(HashTableTest, TtlValues) {
    long long ttl = 0;
    EXPECT_EQ(ht_ttl(table, "missing", &ttl), STATUS_NOT_FOUND);

    ht_set(table, "k", "v");
    EXPECT_EQ(ht_ttl(table, "k", &ttl), STATUS_OK);
    EXPECT_EQ(ttl, -1);                             // no expiry

    EXPECT_EQ(ht_expire(table, "k", 100), STATUS_OK);
    EXPECT_EQ(ht_ttl(table, "k", &ttl), STATUS_OK);
    EXPECT_GE(ttl, 99);
    EXPECT_LE(ttl, 100);
}

TEST_F(HashTableTest, ExpiredKeyDisappears) {
    // Expiry time in the past: the key must behave as if it does not exist.
    ht_set_with_expiry(table, "old", "v", time(nullptr) - 1);
    EXPECT_FALSE(ht_exists(table, "old"));
    EXPECT_EQ(ht_count(table), 0u);
}

TEST_F(HashTableTest, ExpireZeroDeletes) {
    ht_set(table, "k", "v");
    EXPECT_EQ(ht_expire(table, "k", 0), STATUS_OK);
    EXPECT_FALSE(ht_exists(table, "k"));
}

TEST_F(HashTableTest, KeysWithPattern) {
    ht_set(table, "user:1", "a");
    ht_set(table, "user:2", "b");
    ht_set(table, "page", "c");

    size_t count = 0;
    char **keys = ht_keys(table, "user:*", &count);
    EXPECT_EQ(count, 2u);
    ht_free_keys(keys, count);

    keys = ht_keys(table, "*", &count);
    EXPECT_EQ(count, 3u);
    ht_free_keys(keys, count);
}

TEST(PatternMatch, Wildcards) {
    EXPECT_TRUE(pattern_match("*", "anything"));
    EXPECT_TRUE(pattern_match("user:*", "user:42"));
    EXPECT_TRUE(pattern_match("h?llo", "hello"));
    EXPECT_FALSE(pattern_match("h?llo", "heello"));
    EXPECT_FALSE(pattern_match("user:*", "page"));
    EXPECT_TRUE(pattern_match("", ""));
}

TEST_F(HashTableTest, NullArgumentsAreRejected) {
    char *value = nullptr;
    EXPECT_EQ(ht_set(nullptr, "k", "v"), STATUS_INVALID_ARG);
    EXPECT_EQ(ht_set(table, nullptr, "v"), STATUS_INVALID_ARG);
    EXPECT_EQ(ht_get(table, "k", nullptr), STATUS_INVALID_ARG);
    EXPECT_EQ(ht_get(nullptr, "k", &value), STATUS_INVALID_ARG);
}

// 8 threads each run INCR 1000 times. Without the mutex, some updates
// would be lost and the final value would be less than 8000.
TEST_F(HashTableTest, ConcurrentIncrementsAreNotLost) {
    const int threads = 8;
    const int per_thread = 1000;
    std::vector<std::thread> workers;
    for (int t = 0; t < threads; t++) {
        workers.emplace_back([this]() {
            long long result;
            for (int i = 0; i < per_thread; i++) {
                ht_incr_by(table, "counter", 1, &result);
            }
        });
    }
    for (auto &w : workers) w.join();
    EXPECT_EQ(get("counter"), std::to_string(threads * per_thread));
}
