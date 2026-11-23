#include <gtest/gtest.h>
import std;
import client_args;

// TODO 1.3: client argument parsing (module client_args, src/client/client_args.ixx).
// Syntax from the subject:
//   ./client <server_fifo> create <topic>
//   ./client <server_fifo> list
//   ./client <server_fifo> subscribe <topic> <client_id> [--prefix <prefix>] [--offset <offset>] [--raw]
//   ./client <server_fifo> produce <topic>
//   ./client <server_fifo> info <client_id>
// Topic names and client IDs: ^[a-zA-Z0-9_.-]{1,32}$ (PROTOCOL.md:231).
// A prefix matches keys, which are arbitrary bytes, so it is not checked
// against that pattern. No --prefix means an empty prefix: all keys.
// --offset is a decimal u32 (the wire field, PROTOCOL.md:223); no --offset and
// --offset 0 are different requests. Options after the positionals, any order.
// parse_args() gets argv without the program name and returns either the
// parsed command or an error text; a bad argument is exit code 1
// (PROTOCOL.md:258). It prints nothing itself.

namespace {

std::expected<ClientArgs, std::string> parse(std::initializer_list<std::string_view> args){
	const std::vector<std::string_view> v{args};
	return parse_args(v);
}

void expect_error(std::initializer_list<std::string_view> args){
	const auto parsed = parse(args);
	ASSERT_FALSE(parsed.has_value()) << "accepted invalid arguments";
	EXPECT_FALSE(parsed.error().empty()) << "error text is printed to stderr, must not be empty";
}

}

// --- create ---

TEST(ClientArgs, CreateParsesServerAndTopic){
	const auto parsed = parse({"/tmp/operator.server.1337", "create", "user_events"});
	ASSERT_TRUE(parsed.has_value()) << parsed.error();
	EXPECT_EQ(parsed->server_fifo, "/tmp/operator.server.1337");
	ASSERT_TRUE(std::holds_alternative<CreateArgs>(parsed->command));
	EXPECT_EQ(std::get<CreateArgs>(parsed->command).topic, "user_events");
}

TEST(ClientArgs, CreateAcceptsAllAllowedTopicCharacters){
	const auto parsed = parse({"/tmp/s", "create", "aZ09_.-"});
	ASSERT_TRUE(parsed.has_value()) << parsed.error();
	EXPECT_EQ(std::get<CreateArgs>(parsed->command).topic, "aZ09_.-");
}

TEST(ClientArgs, CreateAcceptsTopicOf32Characters){
	const std::string topic(32, 't');
	const auto parsed = parse({"/tmp/s", "create", topic});
	ASSERT_TRUE(parsed.has_value()) << parsed.error();
	EXPECT_EQ(std::get<CreateArgs>(parsed->command).topic, topic);
}

TEST(ClientArgs, CreateWithoutTopicIsError){
	expect_error({"/tmp/s", "create"});
}

TEST(ClientArgs, CreateWithExtraArgumentIsError){
	expect_error({"/tmp/s", "create", "orders", "more"});
}

TEST(ClientArgs, CreateRejectsTopicOf33Characters){
	expect_error({"/tmp/s", "create", std::string(33, 't')});
}

TEST(ClientArgs, CreateRejectsEmptyTopic){
	expect_error({"/tmp/s", "create", ""});
}

TEST(ClientArgs, CreateRejectsForbiddenTopicCharacters){
	for (const std::string_view topic : {"user events", "a/b", "a:b", "тема", "a\nb", "a,b"}){
		SCOPED_TRACE(topic);
		expect_error({"/tmp/s", "create", topic});
	}
}

TEST(ClientArgs, CreateRejectsOptions){
	// options belong to subscribe/produce, not to create
	expect_error({"/tmp/s", "create", "orders", "--prefix", "user."});
}

// --- list ---

TEST(ClientArgs, ListParsesServer){
	const auto parsed = parse({"/tmp/operator.server.1337", "list"});
	ASSERT_TRUE(parsed.has_value()) << parsed.error();
	EXPECT_EQ(parsed->server_fifo, "/tmp/operator.server.1337");
	EXPECT_TRUE(std::holds_alternative<ListArgs>(parsed->command));
}

TEST(ClientArgs, ListWithExtraArgumentIsError){
	expect_error({"/tmp/s", "list", "orders"});
}

TEST(ClientArgs, ListRejectsOptions){
	expect_error({"/tmp/s", "list", "--prefix", "user."});
}

// --- subscribe ---

TEST(ClientArgs, SubscribeParsesTopicAndClientId){
	const auto parsed = parse({"/tmp/s", "subscribe", "user_events", "client0"});
	ASSERT_TRUE(parsed.has_value()) << parsed.error();
	EXPECT_EQ(parsed->server_fifo, "/tmp/s");
	ASSERT_TRUE(std::holds_alternative<SubscribeArgs>(parsed->command));
	const auto& sub = std::get<SubscribeArgs>(parsed->command);
	EXPECT_EQ(sub.topic, "user_events");
	EXPECT_EQ(sub.client_id, "client0");
	EXPECT_EQ(sub.prefix, "") << "no --prefix means all keys";
	EXPECT_FALSE(sub.offset.has_value()) << "no --offset";
	EXPECT_FALSE(sub.raw);
}

TEST(ClientArgs, SubscribeParsesPrefix){
	// the subject's example
	const auto parsed = parse({"/tmp/operator.server.1337", "subscribe", "user_events", "client0", "--prefix", "user.create"});
	ASSERT_TRUE(parsed.has_value()) << parsed.error();
	const auto& sub = std::get<SubscribeArgs>(parsed->command);
	EXPECT_EQ(sub.topic, "user_events");
	EXPECT_EQ(sub.client_id, "client0");
	EXPECT_EQ(sub.prefix, "user.create");
}

TEST(ClientArgs, SubscribePrefixIsNotATopicName){
	// keys are arbitrary bytes: a prefix may hold spaces, ':' or '/' and be longer than 32
	const std::string long_prefix(40, 'k');
	for (const std::string_view prefix : {std::string_view{"user create"}, std::string_view{"a:b/c"}, std::string_view{long_prefix}}){
		SCOPED_TRACE(prefix);
		const auto parsed = parse({"/tmp/s", "subscribe", "orders", "client0", "--prefix", prefix});
		ASSERT_TRUE(parsed.has_value()) << parsed.error();
		EXPECT_EQ(std::get<SubscribeArgs>(parsed->command).prefix, prefix);
	}
}

TEST(ClientArgs, SubscribeWithoutTopicIsError){
	expect_error({"/tmp/s", "subscribe"});
}

TEST(ClientArgs, SubscribeWithoutClientIdIsError){
	expect_error({"/tmp/s", "subscribe", "orders"});
	expect_error({"/tmp/s", "subscribe", "orders", "--prefix", "user."});
}

TEST(ClientArgs, SubscribeWithExtraArgumentIsError){
	expect_error({"/tmp/s", "subscribe", "orders", "client0", "more"});
	expect_error({"/tmp/s", "subscribe", "orders", "client0", "--prefix", "user.", "more"});
}

TEST(ClientArgs, SubscribeRejectsInvalidTopic){
	expect_error({"/tmp/s", "subscribe", "a/b", "client0"});
	expect_error({"/tmp/s", "subscribe", std::string(33, 't'), "client0"});
}

TEST(ClientArgs, SubscribeRejectsInvalidClientId){
	for (const std::string_view id : {"client 0", "a/b", "", "клиент"}){
		SCOPED_TRACE(id);
		expect_error({"/tmp/s", "subscribe", "orders", id});
	}
	expect_error({"/tmp/s", "subscribe", "orders", std::string(33, 'c')});
}

TEST(ClientArgs, SubscribeAcceptsClientIdOf32Characters){
	const std::string id(32, 'c');
	const auto parsed = parse({"/tmp/s", "subscribe", "orders", id});
	ASSERT_TRUE(parsed.has_value()) << parsed.error();
	EXPECT_EQ(std::get<SubscribeArgs>(parsed->command).client_id, id);
}

TEST(ClientArgs, SubscribePrefixWithoutValueIsError){
	expect_error({"/tmp/s", "subscribe", "orders", "client0", "--prefix"});
}

TEST(ClientArgs, SubscribeRepeatedPrefixIsError){
	expect_error({"/tmp/s", "subscribe", "orders", "client0", "--prefix", "a", "--prefix", "b"});
}

TEST(ClientArgs, SubscribeUnknownOptionIsError){
	expect_error({"/tmp/s", "subscribe", "orders", "client0", "--prefx", "user."});
	expect_error({"/tmp/s", "subscribe", "orders", "client0", "-p", "user."});
}

TEST(ClientArgs, SubscribeParsesOffset){
	const auto parsed = parse({"/tmp/s", "subscribe", "orders", "client0", "--offset", "42"});
	ASSERT_TRUE(parsed.has_value()) << parsed.error();
	const auto& sub = std::get<SubscribeArgs>(parsed->command);
	ASSERT_TRUE(sub.offset.has_value());
	EXPECT_EQ(*sub.offset, 42u);
	EXPECT_EQ(sub.prefix, "");
	EXPECT_FALSE(sub.raw);
}

TEST(ClientArgs, SubscribeOffsetZeroIsExplicit){
	const auto parsed = parse({"/tmp/s", "subscribe", "orders", "client0", "--offset", "0"});
	ASSERT_TRUE(parsed.has_value()) << parsed.error();
	const auto& sub = std::get<SubscribeArgs>(parsed->command);
	ASSERT_TRUE(sub.offset.has_value()) << "--offset 0 differs from no --offset";
	EXPECT_EQ(*sub.offset, 0u);
}

TEST(ClientArgs, SubscribeAcceptsLargestOffset){
	const auto parsed = parse({"/tmp/s", "subscribe", "orders", "client0", "--offset", "4294967295"});
	ASSERT_TRUE(parsed.has_value()) << parsed.error();
	EXPECT_EQ(std::get<SubscribeArgs>(parsed->command).offset, std::optional<std::uint32_t>{4294967295u});
}

TEST(ClientArgs, SubscribeRejectsBadOffset){
	for (const std::string_view offset : {"", "-1", "+1", "abc", "1x", "x1", " 1", "1 ", "1.5", "0x10", "4294967296", "99999999999999999999"}){
		SCOPED_TRACE(offset);
		expect_error({"/tmp/s", "subscribe", "orders", "client0", "--offset", offset});
	}
}

TEST(ClientArgs, SubscribeOffsetWithoutValueIsError){
	expect_error({"/tmp/s", "subscribe", "orders", "client0", "--offset"});
}

TEST(ClientArgs, SubscribeRepeatedOffsetIsError){
	expect_error({"/tmp/s", "subscribe", "orders", "client0", "--offset", "1", "--offset", "2"});
}

TEST(ClientArgs, SubscribeParsesRaw){
	const auto parsed = parse({"/tmp/s", "subscribe", "orders", "client0", "--raw"});
	ASSERT_TRUE(parsed.has_value()) << parsed.error();
	const auto& sub = std::get<SubscribeArgs>(parsed->command);
	EXPECT_TRUE(sub.raw);
	EXPECT_FALSE(sub.offset.has_value());
	EXPECT_EQ(sub.prefix, "");
}

TEST(ClientArgs, SubscribeRawTakesNoValue){
	// "yes" is an extra argument, not the value of --raw
	expect_error({"/tmp/s", "subscribe", "orders", "client0", "--raw", "yes"});
}

TEST(ClientArgs, SubscribeParsesAllOptions){
	const auto parsed = parse({"/tmp/s", "subscribe", "orders", "client0", "--prefix", "user.", "--offset", "7", "--raw"});
	ASSERT_TRUE(parsed.has_value()) << parsed.error();
	const auto& sub = std::get<SubscribeArgs>(parsed->command);
	EXPECT_EQ(sub.topic, "orders");
	EXPECT_EQ(sub.client_id, "client0");
	EXPECT_EQ(sub.prefix, "user.");
	EXPECT_EQ(sub.offset, std::optional<std::uint32_t>{7u});
	EXPECT_TRUE(sub.raw);
}

TEST(ClientArgs, SubscribeOptionsInAnyOrder){
	const auto parsed = parse({"/tmp/s", "subscribe", "orders", "client0", "--raw", "--offset", "7", "--prefix", "user."});
	ASSERT_TRUE(parsed.has_value()) << parsed.error();
	const auto& sub = std::get<SubscribeArgs>(parsed->command);
	EXPECT_EQ(sub.prefix, "user.");
	EXPECT_EQ(sub.offset, std::optional<std::uint32_t>{7u});
	EXPECT_TRUE(sub.raw);
}

TEST(ClientArgs, OffsetAndRawBelongToSubscribe){
	expect_error({"/tmp/s", "create", "orders", "--raw"});
	expect_error({"/tmp/s", "list", "--offset", "1"});
	expect_error({"/tmp/s", "info", "client0", "--raw"});
}

// --- produce ---

TEST(ClientArgs, ProduceParsesTopic){
	const auto parsed = parse({"/tmp/operator.server.1337", "produce", "user_events"});
	ASSERT_TRUE(parsed.has_value()) << parsed.error();
	EXPECT_EQ(parsed->server_fifo, "/tmp/operator.server.1337");
	ASSERT_TRUE(std::holds_alternative<ProduceArgs>(parsed->command));
	EXPECT_EQ(std::get<ProduceArgs>(parsed->command).topic, "user_events");
}

TEST(ClientArgs, ProduceWithoutTopicIsError){
	expect_error({"/tmp/s", "produce"});
}

TEST(ClientArgs, ProduceWithExtraArgumentIsError){
	// messages come from stdin, not from argv
	expect_error({"/tmp/s", "produce", "orders", "user.create:{}"});
}

TEST(ClientArgs, ProduceRejectsInvalidTopic){
	expect_error({"/tmp/s", "produce", "a/b"});
	expect_error({"/tmp/s", "produce", std::string(33, 't')});
}

TEST(ClientArgs, ProduceRejectsPrefix){
	expect_error({"/tmp/s", "produce", "orders", "--prefix", "user."});
}

// --- info ---

TEST(ClientArgs, InfoParsesClientId){
	const auto parsed = parse({"/tmp/operator.server.1337", "info", "client0"});
	ASSERT_TRUE(parsed.has_value()) << parsed.error();
	ASSERT_TRUE(std::holds_alternative<InfoArgs>(parsed->command));
	EXPECT_EQ(std::get<InfoArgs>(parsed->command).client_id, "client0");
}

TEST(ClientArgs, InfoWithoutClientIdIsError){
	expect_error({"/tmp/s", "info"});
}

TEST(ClientArgs, InfoWithExtraArgumentIsError){
	expect_error({"/tmp/s", "info", "client0", "orders"});
}

TEST(ClientArgs, InfoRejectsInvalidClientId){
	expect_error({"/tmp/s", "info", "client 0"});
	expect_error({"/tmp/s", "info", std::string(33, 'c')});
}

// --- common ---

TEST(ClientArgs, NoArgumentsIsError){
	expect_error({});
}

TEST(ClientArgs, ServerWithoutCommandIsError){
	expect_error({"/tmp/s"});
}

TEST(ClientArgs, EmptyServerPathIsError){
	expect_error({"", "list"});
}

TEST(ClientArgs, ServerPathWithZeroByteIsError){
	using namespace std::string_view_literals;
	expect_error({"/tmp/s\0x"sv, "list"});
}

TEST(ClientArgs, UnknownCommandIsError){
	expect_error({"/tmp/s", "delete", "orders"});
}

TEST(ClientArgs, CommandIsCaseSensitive){
	expect_error({"/tmp/s", "CREATE", "orders"});
	expect_error({"/tmp/s", "List"});
}

TEST(ClientArgs, CommandBeforeServerIsError){
	// the server FIFO always comes first; "list" here is the server path
	// and "/tmp/s" an unknown command
	expect_error({"list", "/tmp/s"});
}

TEST(ClientArgs, ErrorsNameTheProblem){
	// different mistakes give different texts, not one generic message
	const auto unknown = parse({"/tmp/s", "delete"});
	const auto missing = parse({"/tmp/s", "create"});
	const auto bad_topic = parse({"/tmp/s", "create", "a/b"});
	ASSERT_FALSE(unknown.has_value());
	ASSERT_FALSE(missing.has_value());
	ASSERT_FALSE(bad_topic.has_value());
	EXPECT_NE(unknown.error(), missing.error());
	EXPECT_NE(missing.error(), bad_topic.error());
	EXPECT_NE(unknown.error(), bad_topic.error());
}

TEST(ClientArgs, PrintsNothing){
	testing::internal::CaptureStdout();
	testing::internal::CaptureStderr();
	(void)parse({"/tmp/s", "create", "orders"});
	(void)parse({"/tmp/s", "create", "a/b"});
	(void)parse({"/tmp/s", "nope"});
	(void)parse({});
	EXPECT_EQ(testing::internal::GetCapturedStdout(), "");
	EXPECT_EQ(testing::internal::GetCapturedStderr(), "");
}

TEST(ClientArgs, ResultDoesNotPointIntoTheInput){
	// the parsed strings are copies: the caller's buffers may go away
	std::string server = "/tmp/s";
	std::string command = "create";
	std::string topic = "orders";
	const std::vector<std::string_view> args{server, command, topic};
	const auto parsed = parse_args(args);
	ASSERT_TRUE(parsed.has_value()) << parsed.error();
	server.assign(server.size(), 'X');
	topic.assign(topic.size(), 'X');
	EXPECT_EQ(parsed->server_fifo, "/tmp/s");
	EXPECT_EQ(std::get<CreateArgs>(parsed->command).topic, "orders");
}
