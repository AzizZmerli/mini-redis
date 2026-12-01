// Tests for src/protocol.c
#include <gtest/gtest.h>
#include <string>

extern "C" {
#include "protocol.h"
}

static int parse(const std::string &text, Request *req, const char **error) {
    return parse_request(text.c_str(), (int)text.size(), req, error);
}

TEST(ParseTest, FullRequest) {
    Request req;
    const char *error = NULL;
    std::string text = "*3\r\n$3\r\nSET\r\n$4\r\nname\r\n$4\r\nAziz\r\n";
    EXPECT_EQ(parse(text, &req, &error), (int)text.size());
    EXPECT_EQ(req.argc, 3);
    EXPECT_STREQ(req.argv[0], "SET");
    EXPECT_STREQ(req.argv[1], "name");
    EXPECT_STREQ(req.argv[2], "Aziz");
}

TEST(ParseTest, IncompleteRequestWaits) {
    Request req;
    const char *error = NULL;
    EXPECT_EQ(parse("*2\r\n$3\r\nGET\r\n$4\r\nna", &req, &error), 0);
    EXPECT_EQ(parse("*2\r", &req, &error), 0);
}

TEST(ParseTest, TwoRequestsInOneBuffer) {
    Request req;
    const char *error = NULL;
    std::string one = "*1\r\n$4\r\nPING\r\n";
    EXPECT_EQ(parse(one + one, &req, &error), (int)one.size());
}

TEST(ParseTest, BadInputIsRejected) {
    Request req;
    const char *error = NULL;
    EXPECT_EQ(parse("hello\r\n", &req, &error), -1);           // no '*'
    EXPECT_EQ(parse("*abc\r\n", &req, &error), -1);            // not a number
    EXPECT_EQ(parse("*100\r\n", &req, &error), -1);            // too many words
    EXPECT_EQ(parse("*1\r\n$-5\r\nhello\r\n", &req, &error), -1);  // negative length
    EXPECT_EQ(parse("*1\r\n+PING\r\n", &req, &error), -1);     // missing '$'
    EXPECT_TRUE(error != NULL);
}

TEST(ParseTest, WordTooLong) {
    Request req;
    const char *error = NULL;
    EXPECT_EQ(parse("*1\r\n$999\r\n", &req, &error), -1);
}

TEST(ReplyTest, AllTypes) {
    Reply reply;
    reply_init(&reply);
    reply_simple(&reply, "OK");
    reply_error(&reply, "bad");
    reply_integer(&reply, 42);
    reply_bulk(&reply, "Aziz");
    reply_null(&reply);
    reply_array(&reply, 2);
    EXPECT_STREQ(reply.data, "+OK\r\n-ERR bad\r\n:42\r\n$4\r\nAziz\r\n$-1\r\n*2\r\n");
}
