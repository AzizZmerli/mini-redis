// Tests for the command layer (src/commands.c): request in, RESP reply out.
#include <gtest/gtest.h>
#include <cstdio>
#include <string>

extern "C" {
#include "commands.h"
}

class CommandsTest : public ::testing::Test {
protected:
    HashTable *table = nullptr;
    Database db{};
    const char *save_path = "test_commands_dump.mrdb";

    void SetUp() override {
        table = ht_create(0);
        ASSERT_NE(table, nullptr);
        db.table = table;
        db.save_path = save_path;
    }
    void TearDown() override {
        ht_destroy(table);
        std::remove(save_path);
    }

    // Runs one inline command, e.g. run("SET a 1"), and returns the raw reply.
    std::string run(const std::string &command, CommandResult *result = nullptr) {
        std::string line = command + "\n";
        Request req;
        size_t consumed = 0;
        const char *error = nullptr;
        EXPECT_EQ(parse_request(line.data(), line.size(), &req, &consumed, &error), PARSE_OK);

        Buffer out;
        buffer_init(&out);
        CommandResult r = execute_command(&db, &req, &out);
        if (result) *result = r;
        std::string reply(out.data ? out.data : "", out.length);
        buffer_free(&out);
        request_free(&req);
        return reply;
    }
};

TEST_F(CommandsTest, Ping) {
    EXPECT_EQ(run("PING"), "+PONG\r\n");
    EXPECT_EQ(run("ping hello"), "$5\r\nhello\r\n");   // lower case works too
}

TEST_F(CommandsTest, SetGetDel) {
    EXPECT_EQ(run("SET name Aziz"), "+OK\r\n");
    EXPECT_EQ(run("GET name"), "$4\r\nAziz\r\n");
    EXPECT_EQ(run("DEL name missing"), ":1\r\n");
    EXPECT_EQ(run("GET name"), "$-1\r\n");
}

TEST_F(CommandsTest, SetWithExpiry) {
    EXPECT_EQ(run("SET code 1234 EX 60"), "+OK\r\n");
    std::string ttl = run("TTL code");
    EXPECT_TRUE(ttl == ":60\r\n" || ttl == ":59\r\n");
    EXPECT_EQ(run("SET code 1234 EX -5").substr(0, 4), "-ERR");
    EXPECT_EQ(run("SET code 1234 PX 5"), "-ERR syntax error\r\n");
}

TEST_F(CommandsTest, ExistsCountsKeys) {
    run("SET a 1");
    run("SET b 2");
    EXPECT_EQ(run("EXISTS a b c"), ":2\r\n");
}

TEST_F(CommandsTest, IncrAndDecr) {
    EXPECT_EQ(run("INCR visits"), ":1\r\n");
    EXPECT_EQ(run("INCR visits"), ":2\r\n");
    EXPECT_EQ(run("DECR visits"), ":1\r\n");
    run("SET name Aziz");
    EXPECT_EQ(run("INCR name").substr(0, 4), "-ERR");
}

TEST_F(CommandsTest, TtlConventions) {
    EXPECT_EQ(run("TTL missing"), ":-2\r\n");
    run("SET k v");
    EXPECT_EQ(run("TTL k"), ":-1\r\n");
    EXPECT_EQ(run("EXPIRE k 100"), ":1\r\n");
    EXPECT_EQ(run("EXPIRE missing 100"), ":0\r\n");
    EXPECT_EQ(run("EXPIRE k abc").substr(0, 4), "-ERR");
}

TEST_F(CommandsTest, KeysAndDbsize) {
    run("SET user:1 a");
    run("SET user:2 b");
    run("SET page c");
    EXPECT_EQ(run("DBSIZE"), ":3\r\n");
    std::string reply = run("KEYS user:*");
    EXPECT_EQ(reply.substr(0, 4), "*2\r\n");
    EXPECT_EQ(run("FLUSHALL"), "+OK\r\n");
    EXPECT_EQ(run("DBSIZE"), ":0\r\n");
    EXPECT_EQ(run("KEYS *"), "*0\r\n");
}

TEST_F(CommandsTest, WrongNumberOfArguments) {
    EXPECT_EQ(run("GET").substr(0, 30), "-ERR wrong number of arguments");
    EXPECT_EQ(run("GET a b").substr(0, 30), "-ERR wrong number of arguments");
}

TEST_F(CommandsTest, UnknownCommand) {
    EXPECT_EQ(run("FLY away"), "-ERR unknown command 'FLY'\r\n");
}

TEST_F(CommandsTest, QuitClosesConnection) {
    CommandResult result = RESULT_CONTINUE;
    EXPECT_EQ(run("QUIT", &result), "+OK\r\n");
    EXPECT_EQ(result, RESULT_CLOSE);
}

TEST_F(CommandsTest, SaveWritesFile) {
    run("SET a 1");
    EXPECT_EQ(run("SAVE"), "+OK\r\n");
    FILE *f = std::fopen(save_path, "r");
    ASSERT_NE(f, nullptr);
    std::fclose(f);
}

TEST(CommandLookup, CaseInsensitive) {
    ASSERT_NE(lookup_command("get"), nullptr);
    EXPECT_EQ(lookup_command("GeT")->type, CMD_GET);
    EXPECT_EQ(lookup_command("NOPE"), nullptr);
    EXPECT_EQ(lookup_command(nullptr), nullptr);
}
