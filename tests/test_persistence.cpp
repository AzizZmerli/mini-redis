// Tests for saving and loading the database (src/persistence.c).
#include <gtest/gtest.h>
#include <cstdio>
#include <cstdlib>
#include <string>

extern "C" {
#include "persistence.h"
}

static const char *TEST_FILE = "test_persistence.mrdb";

static std::string get(HashTable *t, const char *key) {
    char *value = nullptr;
    if (ht_get(t, key, &value) != STATUS_OK) return "<nil>";
    std::string s(value);
    free(value);
    return s;
}

TEST(Persistence, SaveAndLoadRoundTrip) {
    HashTable *original = ht_create(0);
    ht_set(original, "name", "Aziz");
    ht_set(original, "msg", "hello world\nwith a newline");   // spaces + newline
    ht_set(original, "empty", "");
    ht_set(original, "temp", "v");
    ht_expire(original, "temp", 1000);
    ASSERT_EQ(persistence_save(original, TEST_FILE), STATUS_OK);
    ht_destroy(original);

    HashTable *loaded = ht_create(0);
    size_t count = 0;
    ASSERT_EQ(persistence_load(loaded, TEST_FILE, &count), STATUS_OK);
    EXPECT_EQ(count, 4u);
    EXPECT_EQ(get(loaded, "name"), "Aziz");
    EXPECT_EQ(get(loaded, "msg"), "hello world\nwith a newline");
    EXPECT_EQ(get(loaded, "empty"), "");

    long long ttl = 0;
    EXPECT_EQ(ht_ttl(loaded, "temp", &ttl), STATUS_OK);
    EXPECT_GT(ttl, 0);                    // expiry was saved too
    ht_destroy(loaded);
    std::remove(TEST_FILE);
}

TEST(Persistence, MissingFileIsNotAnError) {
    HashTable *t = ht_create(0);
    size_t count = 99;
    EXPECT_EQ(persistence_load(t, "this_file_does_not_exist.mrdb", &count), STATUS_OK);
    EXPECT_EQ(count, 0u);
    ht_destroy(t);
}

TEST(Persistence, RejectsWrongHeader) {
    FILE *f = std::fopen(TEST_FILE, "w");
    ASSERT_NE(f, nullptr);
    std::fputs("NOT A SAVE FILE\n", f);
    std::fclose(f);

    HashTable *t = ht_create(0);
    size_t count = 0;
    EXPECT_EQ(persistence_load(t, TEST_FILE, &count), STATUS_IO_ERROR);
    ht_destroy(t);
    std::remove(TEST_FILE);
}

TEST(Persistence, RejectsCorruptedRecord) {
    FILE *f = std::fopen(TEST_FILE, "w");
    ASSERT_NE(f, nullptr);
    std::fputs(PERSISTENCE_HEADER, f);
    std::fputs("4 100 0\nname\nshort\n", f);   // says 100 bytes, only 5 there
    std::fclose(f);

    HashTable *t = ht_create(0);
    size_t count = 0;
    EXPECT_EQ(persistence_load(t, TEST_FILE, &count), STATUS_IO_ERROR);
    EXPECT_EQ(count, 0u);
    ht_destroy(t);
    std::remove(TEST_FILE);
}
