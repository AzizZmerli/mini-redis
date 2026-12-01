// Tests for split_words() in src/protocol.c
#include <gtest/gtest.h>

extern "C" {
#include "protocol.h"
}

TEST(SplitTest, Words) {
    char line[] = "SET   name  Aziz";
    char *words[5];
    ASSERT_EQ(split_words(line, words, 5), 3);
    EXPECT_STREQ(words[0], "SET");
    EXPECT_STREQ(words[1], "name");
    EXPECT_STREQ(words[2], "Aziz");
}

TEST(SplitTest, EmptyAndTooMany) {
    char empty[] = "   ";
    char many[] = "a b c d e f g";
    char *words[5];
    EXPECT_EQ(split_words(empty, words, 5), 0);
    EXPECT_EQ(split_words(many, words, 5), 6);   // more than 5 = too many
}
