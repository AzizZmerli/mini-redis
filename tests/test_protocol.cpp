// Unit tests for the RESP parser and reply builders (src/protocol.c).
#include <gtest/gtest.h>
#include <cstring>
#include <string>

extern "C" {
#include "protocol.h"
}

// Helper: parse a whole std::string.
static ParseResult parse(const std::string &text, Request *req, size_t *consumed,
                         const char **error = nullptr) {
    const char *err = nullptr;
    ParseResult r = parse_request(text.data(), text.size(), req, consumed, &err);
    if (error) *error = err;
    return r;
}

TEST(Protocol, ParsesRespArray) {
    std::string input = "*3\r\n$3\r\nSET\r\n$4\r\nname\r\n$4\r\nAziz\r\n";
    Request req;
    size_t consumed = 0;
    ASSERT_EQ(parse(input, &req, &consumed), PARSE_OK);
    ASSERT_EQ(req.argc, 3);
    EXPECT_STREQ(req.argv[0], "SET");
    EXPECT_STREQ(req.argv[1], "name");
    EXPECT_STREQ(req.argv[2], "Aziz");
    EXPECT_EQ(consumed, input.size());
    request_free(&req);
}

TEST(Protocol, ParsesInlineCommand) {
    Request req;
    size_t consumed = 0;
    ASSERT_EQ(parse("GET   name\r\n", &req, &consumed), PARSE_OK);
    ASSERT_EQ(req.argc, 2);
    EXPECT_STREQ(req.argv[0], "GET");
    EXPECT_STREQ(req.argv[1], "name");
    request_free(&req);
}

TEST(Protocol, IncompleteRequestWaitsForMoreData) {
    Request req;
    size_t consumed = 0;
    // Bulk string says 4 bytes but only 2 have arrived.
    EXPECT_EQ(parse("*2\r\n$3\r\nGET\r\n$4\r\nna", &req, &consumed), PARSE_INCOMPLETE);
    EXPECT_EQ(req.argc, 0);              // nothing leaked
    EXPECT_EQ(parse("GET name", &req, &consumed), PARSE_INCOMPLETE);   // no newline yet
}

TEST(Protocol, TwoRequestsInOneBuffer) {
    std::string input = "*1\r\n$4\r\nPING\r\n*1\r\n$4\r\nPING\r\n";
    Request req;
    size_t consumed = 0;
    ASSERT_EQ(parse(input, &req, &consumed), PARSE_OK);
    EXPECT_EQ(consumed, input.size() / 2);   // only the first one is consumed
    request_free(&req);
}

TEST(Protocol, RejectsNegativeLength) {
    Request req;
    size_t consumed = 0;
    const char *error = nullptr;
    EXPECT_EQ(parse("*1\r\n$-5\r\nhello\r\n", &req, &consumed, &error), PARSE_ERROR);
    EXPECT_NE(error, nullptr);
}

TEST(Protocol, RejectsTooManyArguments) {
    Request req;
    size_t consumed = 0;
    EXPECT_EQ(parse("*100000\r\n", &req, &consumed), PARSE_ERROR);
}

TEST(Protocol, RejectsGarbageNumber) {
    Request req;
    size_t consumed = 0;
    EXPECT_EQ(parse("*abc\r\n", &req, &consumed), PARSE_ERROR);
}

TEST(Protocol, RejectsMissingDollar) {
    Request req;
    size_t consumed = 0;
    EXPECT_EQ(parse("*1\r\n+PING\r\n", &req, &consumed), PARSE_ERROR);
}

TEST(Protocol, ReplyFormats) {
    Buffer out;
    buffer_init(&out);
    reply_simple(&out, "OK");
    reply_error(&out, "ERR bad");
    reply_integer(&out, 42);
    reply_bulk(&out, "Aziz");
    reply_null(&out);
    reply_array_header(&out, 2);
    std::string text(out.data, out.length);
    EXPECT_EQ(text, "+OK\r\n-ERR bad\r\n:42\r\n$4\r\nAziz\r\n$-1\r\n*2\r\n");
    buffer_free(&out);
}

TEST(Buffer, AppendGrowsAndConsumeShifts) {
    Buffer b;
    buffer_init(&b);
    std::string big(1000, 'x');
    ASSERT_EQ(buffer_append(&b, big.data(), big.size()), STATUS_OK);
    EXPECT_EQ(b.length, 1000u);
    EXPECT_GE(b.capacity, 1000u);

    buffer_consume(&b, 990);
    EXPECT_EQ(b.length, 10u);
    buffer_consume(&b, 50);              // more than stored: just empties
    EXPECT_EQ(b.length, 0u);
    buffer_free(&b);
}
