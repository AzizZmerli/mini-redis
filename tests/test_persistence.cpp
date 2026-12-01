// Tests for src/persistence.c
#include <gtest/gtest.h>
#include <cstdio>
#include <cstring>

extern "C" {
#include "persistence.h"
}

static const char *FILE_NAME = "test_save.mrdb";

TEST(SaveTest, SaveThenLoad) {
    HashTable before, after;
    char value[MAX_VALUE_LEN + 1];
    int loaded = 0;

    ht_init(&before);
    ht_set(&before, "name", "Aziz", 0);
    ht_set(&before, "msg", "hello world", 0);
    ht_set(&before, "temp", "v", time(NULL) + 1000);
    ASSERT_EQ(save_database(&before, FILE_NAME), STATUS_OK);
    ht_free(&before);

    ht_init(&after);
    ASSERT_EQ(load_database(&after, FILE_NAME, &loaded), STATUS_OK);
    EXPECT_EQ(loaded, 3);
    ht_get(&after, "msg", value);
    EXPECT_STREQ(value, "hello world");
    EXPECT_GT(ht_ttl(&after, "temp"), 0);       // the expiry time was saved too
    ht_free(&after);
    remove(FILE_NAME);
}

TEST(SaveTest, NoFileIsOk) {
    HashTable table;
    int loaded = 5;
    ht_init(&table);
    EXPECT_EQ(load_database(&table, "does_not_exist.mrdb", &loaded), STATUS_OK);
    EXPECT_EQ(loaded, 0);
    ht_free(&table);
}

TEST(SaveTest, WrongFileIsRejected) {
    HashTable table;
    int loaded = 0;
    FILE *fp = fopen(FILE_NAME, "wb");
    fputs("this is not our file", fp);
    fclose(fp);

    ht_init(&table);
    EXPECT_EQ(load_database(&table, FILE_NAME, &loaded), STATUS_FILE_ERROR);
    ht_free(&table);
    remove(FILE_NAME);
}

TEST(SaveTest, ShortFileIsRejected) {
    HashTable table;
    FileHeader header;
    int loaded = 0;
    FILE *fp = fopen(FILE_NAME, "wb");
    memset(&header, 0, sizeof(header));
    strcpy(header.tag, FILE_TAG);
    header.count = 5;                            // says 5 keys but has none
    fwrite(&header, sizeof(header), 1, fp);
    fclose(fp);

    ht_init(&table);
    EXPECT_EQ(load_database(&table, FILE_NAME, &loaded), STATUS_FILE_ERROR);
    ht_free(&table);
    remove(FILE_NAME);
}
