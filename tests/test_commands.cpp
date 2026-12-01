// Tests for src/commands.c: a command line goes in, a reply comes out
#include <gtest/gtest.h>
#include <cstdio>
#include <cstring>
#include <string>

extern "C" {
#include "commands.h"
#include "config.h"
}

class CommandsTest : public ::testing::Test {
protected:
    HashTable table;
    CommandResult result;
    void SetUp() override { ht_init(&table); }
    void TearDown() override { ht_free(&table); remove(SAVE_FILE); }

    std::string run(const char *command) {
        char line[LINE_SIZE], reply[REPLY_SIZE];
        strcpy(line, command);
        result = execute_command(&table, line, reply, sizeof(reply));
        return reply;
    }
};

TEST_F(CommandsTest, SetGetDel) {
    EXPECT_EQ(run("SET name Aziz"), "OK");
    EXPECT_EQ(run("get name"), "\"Aziz\"");
    EXPECT_EQ(run("DEL name"), "(integer) 1");
    EXPECT_EQ(run("GET name"), "(nil)");
}

TEST_F(CommandsTest, ExpireIncrKeys) {
    EXPECT_EQ(run("SET code 1234 EX 60"), "OK");
    std::string ttl = run("TTL code");
    EXPECT_TRUE(ttl == "(integer) 60" || ttl == "(integer) 59");
    EXPECT_EQ(run("INCR visits"), "(integer) 1");
    EXPECT_EQ(run("INCR code"), "(integer) 1235");
    EXPECT_EQ(run("KEYS nothing*"), "(empty)");
}

TEST_F(CommandsTest, Errors) {
    EXPECT_EQ(run("FLY away"), "(error) unknown command 'FLY'");
    EXPECT_EQ(run("GET"), "(error) usage: GET key");
    EXPECT_EQ(run("SET code 1234 EX abc"), "(error) usage: SET key value [EX seconds]");
    run("SET name Aziz");
    EXPECT_EQ(run("INCR name"), "(error) value is not an integer");
    EXPECT_EQ(run("a b c d e f"), "(error) empty command or too many words");
}

TEST_F(CommandsTest, QuitAndShutdown) {
    EXPECT_EQ(run("QUIT"), "OK");
    EXPECT_EQ(result, CLOSE_CLIENT);
    EXPECT_EQ(run("SHUTDOWN"), "OK");
    EXPECT_EQ(result, STOP_SERVER);
    FILE *fp = fopen(SAVE_FILE, "rb");      // SHUTDOWN saved the database
    ASSERT_TRUE(fp != NULL);
    fclose(fp);
}
