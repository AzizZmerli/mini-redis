// Tests for src/persistence.c
#include <gtest/gtest.h>
#include <cstdio>

extern "C" {
#include "persistence.h"
}

TEST(SaveTest, SaveThenLoad) {
    HashTable before, after;
    char value[MAX_VALUE_LEN + 1];
    int loaded = 0;

    ht_init(&before);
    ht_set(&before, "name", "Aziz", 0);
    ht_set(&before, "code", "1234", time(NULL) + 100);
    ht_set(&before, "old", "x", time(NULL) - 1);       // expired: not saved
    ASSERT_EQ(save_database(&before, "test.mrdb"), STATUS_OK);
    ht_free(&before);

    ht_init(&after);
    ASSERT_EQ(load_database(&after, "test.mrdb", &loaded), STATUS_OK);
    EXPECT_EQ(loaded, 2);
    ht_get(&after, "name", value);
    EXPECT_STREQ(value, "Aziz");
    EXPECT_GT(ht_ttl(&after, "code"), 0);
    ht_free(&after);
    remove("test.mrdb");
}

TEST(SaveTest, MissingAndWrongFile) {
    HashTable table;
    int loaded = 0;
    ht_init(&table);
    EXPECT_EQ(load_database(&table, "no_such_file.mrdb", &loaded), STATUS_OK);

    FILE *fp = fopen("wrong.mrdb", "wb");
    fputs("not our file", fp);
    fclose(fp);
    EXPECT_EQ(load_database(&table, "wrong.mrdb", &loaded), STATUS_FILE_ERROR);
    remove("wrong.mrdb");
    ht_free(&table);
}
