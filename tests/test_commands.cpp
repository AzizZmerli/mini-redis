// Tests for src/commands.c: a command goes in, a RESP reply comes out
#include <gtest/gtest.h>
#include <cstdio>
#include <cstring>
#include <string>

extern "C" {
#include "commands.h"
}

class CommandsTest : public ::testing::Test {
protected:
    HashTable table;
    Database db;
    CommandResult last_result;

    void SetUp() override {
        ht_init(&table);
        db.table = &table;
        db.save_file = "test_commands.mrdb";
    }
    void TearDown() override {
        ht_free(&table);
        remove("test_commands.mrdb");
    }

    // run("SET", "name", "Aziz") returns the reply text
    std::string run(std::initializer_list<const char *> words) {
        Request req;
        Reply reply;
        req.argc = 0;
        for (const char *w : words) {
            strcpy(req.argv[req.argc], w);
            req.argc++;
        }
        reply_init(&reply);
        last_result = execute_command(&db, &req, &reply);
        return std::string(reply.data, reply.length);
    }
};

TEST_F(CommandsTest, Ping) {
    EXPECT_EQ(run({"PING"}), "+PONG\r\n");
    EXPECT_EQ(run({"ping", "hi"}), "$2\r\nhi\r\n");
}

TEST_F(CommandsTest, SetGetDel) {
    EXPECT_EQ(run({"SET", "name", "Aziz"}), "+OK\r\n");
    EXPECT_EQ(run({"GET", "name"}), "$4\r\nAziz\r\n");
    EXPECT_EQ(run({"DEL", "name", "other"}), ":1\r\n");
    EXPECT_EQ(run({"GET", "name"}), "$-1\r\n");
}

TEST_F(CommandsTest, SetWithExpire) {
    EXPECT_EQ(run({"SET", "code", "1234", "EX", "60"}), "+OK\r\n");
    std::string ttl = run({"TTL", "code"});
    EXPECT_TRUE(ttl == ":60\r\n" || ttl == ":59\r\n");
    EXPECT_EQ(run({"SET", "code", "1234", "EX", "abc"}).substr(0, 4), "-ERR");
    EXPECT_EQ(run({"SET", "code", "1234", "XX", "5"}).substr(0, 4), "-ERR");
}

TEST_F(CommandsTest, IncrAndDecr) {
    EXPECT_EQ(run({"INCR", "visits"}), ":1\r\n");
    EXPECT_EQ(run({"INCR", "visits"}), ":2\r\n");
    EXPECT_EQ(run({"DECR", "visits"}), ":1\r\n");
    run({"SET", "name", "Aziz"});
    EXPECT_EQ(run({"INCR", "name"}), "-ERR value is not an integer\r\n");
}

TEST_F(CommandsTest, ExistsTtlExpire) {
    run({"SET", "a", "1"});
    EXPECT_EQ(run({"EXISTS", "a", "b"}), ":1\r\n");
    EXPECT_EQ(run({"TTL", "a"}), ":-1\r\n");
    EXPECT_EQ(run({"TTL", "b"}), ":-2\r\n");
    EXPECT_EQ(run({"EXPIRE", "a", "100"}), ":1\r\n");
    EXPECT_EQ(run({"EXPIRE", "a", "x"}).substr(0, 4), "-ERR");
}

TEST_F(CommandsTest, KeysDbsizeFlushall) {
    run({"SET", "user:1", "a"});
    run({"SET", "user:2", "b"});
    run({"SET", "page", "c"});
    EXPECT_EQ(run({"DBSIZE"}), ":3\r\n");
    EXPECT_EQ(run({"KEYS", "user:*"}).substr(0, 4), "*2\r\n");
    EXPECT_EQ(run({"FLUSHALL"}), "+OK\r\n");
    EXPECT_EQ(run({"KEYS", "*"}), "*0\r\n");
}

TEST_F(CommandsTest, Errors) {
    EXPECT_EQ(run({"FLY", "away"}), "-ERR unknown command 'FLY'\r\n");
    EXPECT_EQ(run({"GET"}), "-ERR wrong number of arguments (usage: GET key)\r\n");
}

TEST_F(CommandsTest, QuitAndShutdown) {
    EXPECT_EQ(run({"QUIT"}), "+OK\r\n");
    EXPECT_EQ(last_result, CLOSE_CLIENT);

    run({"SET", "a", "1"});
    EXPECT_EQ(run({"SHUTDOWN"}), "+OK\r\n");
    EXPECT_EQ(last_result, STOP_SERVER);
    FILE *fp = fopen("test_commands.mrdb", "rb");   // SHUTDOWN saved the file
    ASSERT_TRUE(fp != NULL);
    fclose(fp);
}
