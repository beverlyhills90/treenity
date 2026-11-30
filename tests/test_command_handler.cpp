#include <gtest/gtest.h>
#include <nlohmann/json.hpp>
#include <cerrno>
#include <stdlib.h>
import std;
import topic;
import command_handler;
import protocol;
import topic_registry;
import hash_map;
import subscriber_sender;
import fifo;
import logger;
import sender_owner;
import ipc_paths;

using namespace std::string_literals;

namespace {

struct TestDirectory{
	std::filesystem::path path;

	~TestDirectory(){
		if (!path.empty()){
			std::error_code error;
			std::filesystem::remove_all(path, error);
			EXPECT_FALSE(error) << error.message();
		}
	}
};

void expect_fifo_response(ServerRequestHandler& handler, auto request, const RESPONSE& expected){
	std::error_code error;
	const auto temporary_root = std::filesystem::temp_directory_path(error);
	ASSERT_FALSE(error) << error.message();
	std::string pattern = (temporary_root / "treenity-response-tests-XXXXXX").string();
	const auto created_directory = mkdtemp(pattern.data());
	ASSERT_NE(created_directory, nullptr) << std::error_code(errno, std::generic_category()).message();
	TestDirectory directory{created_directory};
	request.reply_path = (directory.path / "reply").string();

	Fifo reader{{.read = true, .owner = true}};
	const auto created = reader.create_channel(request.reply_path);
	ASSERT_TRUE(created.has_value()) << created.error().message();
	const auto opened = reader.open_channel(request.reply_path, true);
	ASSERT_TRUE(opened.has_value()) << opened.error().message();
	handler.handle(request);

	std::vector<std::byte> received;
	std::array<std::byte, 256> buffer{};
	const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(3);
	while (std::chrono::steady_clock::now() < deadline){
		const auto count = reader.read_from_channel(buffer);
		if (!count){
			ASSERT_EQ(count.error(), std::errc::resource_unavailable_try_again);
			std::this_thread::sleep_for(std::chrono::milliseconds(1));
			continue;
		}
		if (*count == 0){
			EXPECT_EQ(received, expected.serialize());
			return;
		}
		const auto bytes = std::span(buffer).first(*count);
		received.insert(received.end(), bytes.begin(), bytes.end());
	}
	ADD_FAILURE() << "No EOF after the response.";
}

}

const CREATE create_request{
	.reply_path = "",
	.topic = "events"
};

TEST(COMMAND_HANDLER, CreateTest){
	Logger logger{std::cerr};   // declared first: the topics, the owner and its Senders hold a reference to it
	TopicRegistry registry{logger};
	HashMap<SubscriberCard> client_map;
	SenderOwner senders;
	IpcPaths ipc_paths;
	ServerRequestHandler handler{registry, client_map, senders, logger, ipc_paths};
	const RESPONSE pos_responce {
		.request_type = CREATE::type,
		.status = 0,
		.text = ""
	};
	expect_fifo_response(handler, create_request, pos_responce);
	const auto search_res = registry.find_topic("events");
	ASSERT_NE(search_res, nullptr);

	const RESPONSE neg_response{
		.request_type = CREATE::type,
		.status = 2,
		.text = "Topic already exists."
	};
	expect_fifo_response(handler, create_request, neg_response);
	const CREATE new_request{
		.reply_path = "",
		.topic = "test events"
	};
	const RESPONSE forbidden_response{
		.request_type = CREATE::type,
		.status = 1,
		.text = "Forbidden topic name."
	};
	expect_fifo_response(handler, new_request, forbidden_response);
}

TEST(COMMAND_HANDLER, ExtraCreateTests){
	Logger logger{std::cerr};   // declared first: the topics, the owner and its Senders hold a reference to it
	TopicRegistry registry{logger};
	HashMap<SubscriberCard> client_map;
	SenderOwner senders;
	IpcPaths ipc_paths;
	ServerRequestHandler handler{registry, client_map, senders, logger, ipc_paths};
	CREATE empty_path{
		.reply_path = "",
		.topic = "test"
	};
	handler.handle(empty_path);
	EXPECT_EQ(registry.find_topic(empty_path.topic), nullptr);
	empty_path.reply_path =  "/tmp/reply\0extra"s;
	handler.handle(empty_path);
	EXPECT_EQ(registry.find_topic(empty_path.topic), nullptr);
}

TEST(COMMAND_HANDLER, ListTest){
	Logger logger{std::cerr};   // declared first: the topics, the owner and its Senders hold a reference to it
	TopicRegistry registry{logger};
	HashMap<SubscriberCard> client_map;
	SenderOwner senders;
	IpcPaths ipc_paths;
	ServerRequestHandler handler{registry, client_map, senders, logger, ipc_paths};
	LIST command{
		.reply_path = ""
	};
	RESPONSE response{
		.request_type = LIST::type,
		.status = 0,
		.text = ""
	};
	expect_fifo_response(handler, command, response);
}


TEST(COMMAND_HANDLER, InfoTest){
	Logger logger{std::cerr};   // declared first: the topics, the owner and its Senders hold a reference to it
	TopicRegistry registry{logger};
	HashMap<SubscriberCard> client_map;
	SenderOwner senders;
	IpcPaths ipc_paths;
	ServerRequestHandler handler{registry, client_map, senders, logger, ipc_paths};
	INFO command{
		.reply_path = "",
		.client_id = "test_id"
	};
	RESPONSE response{
		.request_type=INFO::type,
		.status=2,
		.text="Client not found."
	};
	expect_fifo_response(handler, command, response);
	client_map.insert("test_id", {.topic="test_topic", .offset = 2, .prefix = "", .ipc_path = "test", .channel=nullptr});
	RESPONSE new_responce{
		.request_type=INFO::type,
		.status=0,
		.text = nlohmann::json{
			{"client", "test_id"},
			{"topic", "test_topic"},
			{"offset", 2},
			{"prefix", ""},
			{"ipc", "test"}
		}.dump()
	};
	expect_fifo_response(handler, command, new_responce);
}


TEST(COMMAND_HANDLER, ProduceOpenTest){
	Logger logger{std::cerr};   // declared first: the topics, the owner and its Senders hold a reference to it
	TopicRegistry registry{logger};
	HashMap<SubscriberCard> client_map;
	SenderOwner senders;
	IpcPaths ipc_paths;
	ServerRequestHandler handler{registry, client_map, senders, logger, ipc_paths};
	PRODUCE_OPEN command{
		.reply_path = "",
		.topic = "events"
	};
	RESPONSE non_found_response{
		.request_type = PRODUCE_OPEN::type,
		.status = 2,
		.text = "Topic not found."
	};
	RESPONSE found_response{
		.request_type=PRODUCE_OPEN::type,
		.status = 0,
		.text = ""
	};

	expect_fifo_response(handler, command, non_found_response);
	ASSERT_EQ(registry.register_topic(command.topic, client_map), 0);
	expect_fifo_response(handler, command, found_response);
}


TEST(COMMAND_HANDLER, ProduceTest){
	Logger logger{std::cerr};   // declared first: the topics, the owner and its Senders hold a reference to it
	TopicRegistry registry{logger};
	HashMap<SubscriberCard> client_map;
	SenderOwner senders;
	IpcPaths ipc_paths;
	ServerRequestHandler handler{registry, client_map, senders, logger, ipc_paths};
	PRODUCE produce_commmand {
		.reply_path = "",
		.topic = "events",
		.key = "",
		.value = "Test Message."
	};

	RESPONSE non_found_response{
		.request_type = PRODUCE::type,
		.status = 2,
		.text = "Topic not found."
	};
	RESPONSE found_response{
		.request_type=PRODUCE::type,
		.status = 0,
		.text = ""
	};

	expect_fifo_response(handler, produce_commmand, non_found_response);
	ASSERT_EQ(registry.register_topic(produce_commmand.topic, client_map), 0);
	expect_fifo_response(handler, produce_commmand, found_response);

	auto invalid_command = produce_commmand;
	invalid_command.topic = "bad topic";
	expect_fifo_response(handler, invalid_command,
		{.request_type = PRODUCE::type, .status = 1, .text = "Invalid topic name."});

	auto* topic = registry.find_topic(produce_commmand.topic);
	ASSERT_NE(topic, nullptr);
	topic->stop();
	expect_fifo_response(handler, produce_commmand,
		{.request_type = PRODUCE::type, .status = 3, .text = "Failed to enqueue message."});
}

TEST(COMMAND_HANDLER, ListRejectsInvalidReplyPath){
	std::ostringstream log;
	Logger logger{log};
	TopicRegistry registry{logger};
	HashMap<SubscriberCard> client_map;
	SenderOwner senders;
	IpcPaths ipc_paths;
	ServerRequestHandler handler{registry, client_map, senders, logger, ipc_paths};
	const LIST command{
		.reply_path = ""
	};

	handler.handle(command);
	logger.stop();
	EXPECT_NE(log.str().find("Invalid reply FIFO path"), std::string::npos);
}

TEST(COMMAND_HANDLER, InfoRejectsInvalidReplyPath){
	std::ostringstream log;
	Logger logger{log};
	TopicRegistry registry{logger};
	HashMap<SubscriberCard> client_map;
	SenderOwner senders;
	IpcPaths ipc_paths;
	ServerRequestHandler handler{registry, client_map, senders, logger, ipc_paths};
	const INFO command{
		.reply_path = "",
		.client_id = "test_id"
	};

	handler.handle(command);
	logger.stop();
	EXPECT_NE(log.str().find("Invalid reply FIFO path"), std::string::npos);
}

TEST(COMMAND_HANDLER, ProduceOpenRejectsInvalidReplyPath){
	std::ostringstream log;
	Logger logger{log};
	TopicRegistry registry{logger};
	HashMap<SubscriberCard> client_map;
	SenderOwner senders;
	IpcPaths ipc_paths;
	ServerRequestHandler handler{registry, client_map, senders, logger, ipc_paths};
	const PRODUCE_OPEN command{
		.reply_path = "",
		.topic = "events"
	};

	handler.handle(command);
	logger.stop();
	EXPECT_NE(log.str().find("Invalid reply FIFO path"), std::string::npos);
}

TEST(COMMAND_HANDLER, ProduceRejectsInvalidReplyPath){
	std::ostringstream log;
	Logger logger{log};
	TopicRegistry registry{logger};
	HashMap<SubscriberCard> client_map;
	SenderOwner senders;
	IpcPaths ipc_paths;
	ServerRequestHandler handler{registry, client_map, senders, logger, ipc_paths};
	const PRODUCE command{
		.reply_path = "",
		.topic = "events",
		.key = "user.created",
		.value = "Test Message."
	};

	handler.handle(command);
	logger.stop();
	EXPECT_NE(log.str().find("Invalid reply FIFO path"), std::string::npos);
}

namespace {

class SubscribeHandlerTest : public testing::Test{
protected:
	Logger logger{std::cerr};
	TestDirectory directory;
	Fifo reader{{.read = true, .owner = true}};
	Fifo second_reader{{.read = true, .owner = true}};
	HashMap<SubscriberCard> clients;
	SenderOwner senders;
	TopicRegistry registry{logger};
	IpcPaths ipc_paths;
	ServerRequestHandler handler{registry, clients, senders, logger, ipc_paths};
	std::string fifo_path;

	void SetUp() override{
		std::error_code error;
		const auto temporary_root = std::filesystem::temp_directory_path(error);
		ASSERT_FALSE(error) << error.message();
		std::string pattern = (temporary_root / "treenity-subscribe-tests-XXXXXX").string();
		const auto created_directory = mkdtemp(pattern.data());
		ASSERT_NE(created_directory, nullptr)
			<< std::error_code(errno, std::generic_category()).message();
		directory.path = created_directory;
		fifo_path = (directory.path / "reply").string();

		const auto created = reader.create_channel(fifo_path);
		ASSERT_TRUE(created.has_value()) << created.error().message();
		const auto opened = reader.open_channel(fifo_path, true);
		ASSERT_TRUE(opened.has_value()) << opened.error().message();
		ASSERT_EQ(registry.register_topic("events", clients), 0);
	}

	SUBSCRIBE make_request() const{
		return SUBSCRIBE{
			.reply_path = fifo_path,
			.client_id = "client0",
			.topic = "events",
			.prefix = "user.",
			.has_offset = 0,
			.offset = 0
		};
	}

	SubscriberCard saved_card() const{
		return SubscriberCard{
			.topic = "events",
			.offset = 7,
			.prefix = "old.",
			.ipc_path = (directory.path / "old_reply").string(),
			.channel = nullptr
		};
	}

	void expect_subscribe_rejection(const SUBSCRIBE& command, std::uint8_t status, const std::string& text){
		expect_fifo_response(handler, command, RESPONSE{.request_type = SUBSCRIBE::type, .status = status, .text = text});
	}

	void expect_subscribe_success(const SUBSCRIBE& command, Fifo& reply_reader){
		handler.handle(command);
		const auto expected = RESPONSE{.request_type = SUBSCRIBE::type, .status = 0, .text = ""}.serialize();
		std::vector<std::byte> received(expected.size());
		auto remaining = std::span{received};
		const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(3);
		while (!remaining.empty() && std::chrono::steady_clock::now() < deadline){
			const auto count = reply_reader.read_from_channel(remaining);
			if (!count){
				ASSERT_EQ(count.error(), std::errc::resource_unavailable_try_again);
				std::this_thread::sleep_for(std::chrono::milliseconds(1));
				continue;
			}
			ASSERT_GT(*count, 0u) << "Subscriber FIFO closed before the response.";
			remaining = remaining.subspan(*count);
		}
		ASSERT_TRUE(remaining.empty()) << "Timed out reading the subscription response.";
		EXPECT_EQ(received, expected);
	}

	// Active = the card has a channel and its Sender has not closed it.
	bool is_active(const std::string& client_id) const{
		const auto card = clients.find(client_id);
		return card.has_value() && card->channel && !card->channel->is_close();
	}

	void expect_no_subscription(){
		EXPECT_EQ(clients.get_size(), 0u);
	}

	// Reads the subscriber FIFO until EOF, i.e. until the owner has destroyed the Sender.
	std::vector<std::byte> read_until_eof(){
		std::vector<std::byte> received;
		std::array<std::byte, 256> buffer{};
		const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(3);
		while (std::chrono::steady_clock::now() < deadline){
			const auto count = reader.read_from_channel(buffer);
			if (count.has_value() && *count == 0)
				return received;
			if (count.has_value()){
				const auto bytes = std::span(buffer).first(*count);
				received.insert(received.end(), bytes.begin(), bytes.end());
				continue;
			}
			EXPECT_EQ(count.error(), std::make_error_code(std::errc::resource_unavailable_try_again));
			std::this_thread::sleep_for(std::chrono::milliseconds(1));
		}
		ADD_FAILURE() << "The Sender was not destroyed: no EOF on the subscriber FIFO.";
		return received;
	}

	void expect_subscription(const SUBSCRIBE& command, std::uint32_t offset){
		const auto card = clients.find(command.client_id);
		ASSERT_TRUE(card.has_value());
		EXPECT_EQ(card->topic, command.topic);
		EXPECT_EQ(card->offset, offset);
		EXPECT_EQ(card->prefix, command.prefix);
		EXPECT_EQ(card->ipc_path, command.reply_path);
		ASSERT_NE(card->channel, nullptr);
		EXPECT_FALSE(card->channel->is_close());
		EXPECT_EQ(clients.get_size(), 1u);
	}

	void expect_saved_metadata(const SubscriberCard& expected){
		const auto card = clients.find("client0");
		ASSERT_TRUE(card.has_value());
		EXPECT_EQ(card->topic, expected.topic);
		EXPECT_EQ(card->offset, expected.offset);
		EXPECT_EQ(card->prefix, expected.prefix);
		EXPECT_EQ(card->ipc_path, expected.ipc_path);
		EXPECT_EQ(card->channel, expected.channel);
		EXPECT_EQ(clients.get_size(), 1u);
	}
};

}

TEST_F(SubscribeHandlerTest, RejectsInvalidReplyPath){
	auto command = make_request();
	command.reply_path = "";

	handler.handle(command);
	expect_no_subscription();
}

TEST_F(SubscribeHandlerTest, RejectsInvalidTopicName){
	auto command = make_request();
	command.topic = "bad topic";

	expect_subscribe_rejection(command, 1, "Invalid topic name.");
	expect_no_subscription();
}

TEST_F(SubscribeHandlerTest, RejectsInvalidClientId){
	auto command = make_request();
	command.client_id = "bad id";

	expect_subscribe_rejection(command, 1, "Invalid client id.");
	expect_no_subscription();
}

TEST_F(SubscribeHandlerTest, RejectsMissingTopic){
	auto command = make_request();
	command.topic = "missing";

	expect_subscribe_rejection(command, 2, "Topic not found.");
	expect_no_subscription();
}

TEST_F(SubscribeHandlerTest, RegistersNewClientFromZero){
	const auto command = make_request();

	expect_subscribe_success(command, reader);
	expect_subscription(command, 0);
}

TEST_F(SubscribeHandlerTest, RegistersNewClientWithExplicitOffset){
	auto command = make_request();
	command.has_offset = 1;
	command.offset = 42;

	expect_subscribe_success(command, reader);
	expect_subscription(command, 42);
}

TEST_F(SubscribeHandlerTest, RejectsActiveClientWithoutChangingSubscription){
	const auto first = make_request();
	ASSERT_NO_FATAL_FAILURE(expect_subscribe_success(first, reader));
	const auto original = clients.find(first.client_id);
	ASSERT_TRUE(original.has_value());

	auto duplicate = first;
	duplicate.prefix = "changed.";
	duplicate.has_offset = 1;
	duplicate.offset = 123;

	expect_subscribe_rejection(duplicate, 2, "Client has an active subscribe.");
	expect_subscription(first, 0);
	// Still the first Sender's channel: the duplicate did not replace it.
	const auto current = clients.find(first.client_id);
	ASSERT_TRUE(current.has_value());
	EXPECT_EQ(current->channel, original->channel);
}

TEST_F(SubscribeHandlerTest, SenderFailureDoesNotCreateSubscription){
	auto command = make_request();
	command.reply_path = (directory.path / "missing_fifo").string();

	handler.handle(command);
	expect_no_subscription();
}

TEST_F(SubscribeHandlerTest, QueueFailureDoesNotCreateSubscription){
	auto topic = registry.find_topic("events");
	ASSERT_NE(topic, nullptr);
	topic->stop();

	handler.handle(make_request());
	auto expected = RESPONSE{
		.request_type = SUBSCRIBE::type,
		.status = 3,
		.text = "Failed to enqueue message."
	}.serialize();
	const auto shutdown = SHUTDOWN{}.serialize();
	expected.insert(expected.end(), shutdown.begin(), shutdown.end());
	EXPECT_EQ(read_until_eof(), expected);
	expect_no_subscription();
}

TEST_F(SubscribeHandlerTest, SenderOwnerFailureDoesNotCreateSubscription){
	senders.stop();
	const auto request = make_request();
	handler.handle(request);
	const auto error = RESPONSE{
		.request_type = SUBSCRIBE::type,
		.status = 3,
		.text = std::format("Fail to add sender for {}({:?})", request.client_id, request.reply_path)
	}.serialize();
	const auto received = read_until_eof();
	EXPECT_FALSE(std::ranges::search(received, error).empty());
	expect_no_subscription();
}

TEST_F(SubscribeHandlerTest, QueueFailurePreservesSavedMetadata){
	const auto saved = saved_card();
	ASSERT_TRUE(clients.insert("client0", saved));
	auto topic = registry.find_topic("events");
	ASSERT_NE(topic, nullptr);
	topic->stop();
	auto command = make_request();
	command.has_offset = 1;
	command.offset = 42;

	handler.handle(command);
	auto expected = RESPONSE{
		.request_type = SUBSCRIBE::type,
		.status = 3,
		.text = "Failed to enqueue message."
	}.serialize();
	const auto shutdown = SHUTDOWN{}.serialize();
	expected.insert(expected.end(), shutdown.begin(), shutdown.end());
	EXPECT_EQ(read_until_eof(), expected);
	expect_saved_metadata(saved);
	EXPECT_FALSE(is_active("client0"));
}

TEST_F(SubscribeHandlerTest, ResumesSavedOffsetAndRefreshesConnection){
	ASSERT_TRUE(clients.insert("client0", saved_card()));
	const auto command = make_request();

	expect_subscribe_success(command, reader);
	expect_subscription(command, 7);
}

TEST_F(SubscribeHandlerTest, StartsFromZeroWhenChangingTopicsWithoutOffset){
	ASSERT_TRUE(clients.insert("client0", saved_card()));
	ASSERT_EQ(registry.register_topic("orders", clients), 0);
	auto command = make_request();
	command.topic = "orders";

	expect_subscribe_success(command, reader);
	expect_subscription(command, 0);
}

TEST_F(SubscribeHandlerTest, ExplicitOffsetOverridesSavedOffset){
	ASSERT_TRUE(clients.insert("client0", saved_card()));
	auto command = make_request();
	command.has_offset = 1;
	command.offset = 42;

	expect_subscribe_success(command, reader);
	expect_subscription(command, 42);
}

TEST_F(SubscribeHandlerTest, ExplicitZeroOverridesSavedOffset){
	ASSERT_TRUE(clients.insert("client0", saved_card()));
	auto command = make_request();
	command.has_offset = 1;
	command.offset = 0;

	expect_subscribe_success(command, reader);
	expect_subscription(command, 0);
}

TEST_F(SubscribeHandlerTest, FailedSenderDoesNotLeaveOldPrefix){
	auto failed = make_request();
	failed.reply_path = (directory.path / "missing_fifo").string();
	failed.prefix = "old.";
	handler.handle(failed);
	expect_no_subscription();

	auto retried = make_request();
	retried.prefix = "new.";
	handler.handle(retried);
	expect_subscription(retried, 0);

	const PRODUCE unwanted{
		.reply_path = "",
		.topic = "events",
		.key = "old.event",
		.value = "unexpected"
	};
	const PRODUCE marker{
		.reply_path = "",
		.topic = "events",
		.key = "new.marker",
		.value = "marker"
	};
	const RESPONSE acknowledged{.request_type = PRODUCE::type, .status = 0, .text = ""};
	expect_fifo_response(handler, unwanted, acknowledged);
	expect_fifo_response(handler, marker, acknowledged);

	auto* topic = registry.find_topic(retried.topic);
	ASSERT_NE(topic, nullptr);
	topic->stop();
	senders.stop();

	auto expected = RESPONSE{.request_type = SUBSCRIBE::type, .status = 0, .text = ""}.serialize();
	const auto message = MSG{
		.offset = 1, .key = marker.key, .value = marker.value
	}.serialize();
	const auto shutdown = SHUTDOWN{}.serialize();
	expected.insert(expected.end(), message.begin(), message.end());
	expected.insert(expected.end(), shutdown.begin(), shutdown.end());
	EXPECT_EQ(read_until_eof(), expected);
}

TEST_F(SubscribeHandlerTest, DisconnectReleasesActiveIdAndPreservesMetadata){
	const auto request = make_request();
	handler.handle(request);
	expect_subscription(request, 0);
	const auto saved = clients.find(request.client_id);
	ASSERT_TRUE(saved.has_value());
	auto* topic = registry.find_topic(request.topic);
	ASSERT_NE(topic, nullptr);

	std::promise<void> resume_topic;
	auto resume = resume_topic.get_future().share();
	ASSERT_TRUE(topic->send_command(Subscribe{
		.client_id = "pause",
		.prefix = "",
		.finish = [resume](bool) {
			resume.wait();
			return false;
		}
	}));
	EXPECT_TRUE(topic->send_command(Produce{.key = "user.before", .value = "value"}));

	const DISCONNECT disconnect{
		.reply_path = "",
		.client_id = request.client_id
	};
	auto disconnected = std::async(std::launch::async, [&] { handler.handle(disconnect); });
	EXPECT_EQ(disconnected.wait_for(std::chrono::milliseconds(50)), std::future_status::timeout);
	resume_topic.set_value();
	disconnected.get();
	EXPECT_FALSE(is_active(request.client_id));
	auto expected = *saved;
	expected.channel = nullptr;
	expect_saved_metadata(expected);

	auto frames = RESPONSE{.request_type = SUBSCRIBE::type, .status = 0, .text = ""}.serialize();
	const auto message = MSG{.offset = 0, .key = "user.before", .value = "value"}.serialize();
	const auto shutdown = SHUTDOWN{}.serialize();
	frames.insert(frames.end(), message.begin(), message.end());
	frames.insert(frames.end(), shutdown.begin(), shutdown.end());
	EXPECT_EQ(read_until_eof(), frames);
}

TEST_F(SubscribeHandlerTest, SubscribeAgainAfterDisconnect){
	auto request = make_request();
	request.has_offset = 1;
	request.offset = 5;
	handler.handle(request);
	expect_subscription(request, 5);
	const DISCONNECT disconnect{
		.reply_path = "",
		.client_id = request.client_id
	};
	handler.handle(disconnect);
	auto frames = RESPONSE{.request_type = SUBSCRIBE::type, .status = 0, .text = ""}.serialize();
	const auto shutdown = SHUTDOWN{}.serialize();
	frames.insert(frames.end(), shutdown.begin(), shutdown.end());
	EXPECT_EQ(read_until_eof(), frames);

	// The ID is free again and the saved offset is resumed.
	const auto again = make_request();
	handler.handle(again);
	expect_subscription(again, 5);
	handler.handle(disconnect);
	EXPECT_EQ(read_until_eof(), frames);
}

TEST_F(SubscribeHandlerTest, DisconnectClosesSenderAfterTopicStops){
	const auto request = make_request();
	handler.handle(request);
	expect_subscription(request, 0);
	auto* topic = registry.find_topic(request.topic);
	ASSERT_NE(topic, nullptr);
	topic->stop();

	handler.handle(DISCONNECT{.reply_path = "", .client_id = request.client_id});
	EXPECT_FALSE(is_active(request.client_id));
	const auto saved = clients.find(request.client_id);
	ASSERT_TRUE(saved.has_value());
	EXPECT_EQ(saved->channel, nullptr);

	auto frames = RESPONSE{.request_type = SUBSCRIBE::type, .status = 0, .text = ""}.serialize();
	const auto shutdown = SHUTDOWN{}.serialize();
	frames.insert(frames.end(), shutdown.begin(), shutdown.end());
	EXPECT_EQ(read_until_eof(), frames);
}

TEST_F(SubscribeHandlerTest, DeadClientCanSubscribeAgain){
	const auto first = make_request();
	handler.handle(first);
	expect_subscription(first, 0);
	const auto dead = clients.find(first.client_id);
	ASSERT_TRUE(dead.has_value());
	// What a Sender does when its client is gone: it closes its channel.
	dead->channel->close();
	ASSERT_FALSE(is_active(first.client_id));
	ASSERT_TRUE(senders.remove(first.client_id));

	auto expected = RESPONSE{.request_type = SUBSCRIBE::type, .status = 0, .text = ""}.serialize();
	const auto shutdown = SHUTDOWN{}.serialize();
	expected.insert(expected.end(), shutdown.begin(), shutdown.end());
	ASSERT_EQ(read_until_eof(), expected);

	handler.handle(first);
	expect_subscription(first, 0);
	const auto card = clients.find(first.client_id);
	ASSERT_TRUE(card.has_value());
	EXPECT_NE(card->channel, dead->channel);
	senders.stop();
	EXPECT_EQ(read_until_eof(), expected);
}

TEST_F(SubscribeHandlerTest, DisconnectOfInactiveClientKeepsMetadata){
	const auto saved = saved_card();
	ASSERT_TRUE(clients.insert("client0", saved));
	const DISCONNECT disconnect{
		.reply_path = "",
		.client_id = "client0"
	};

	handler.handle(disconnect);
	expect_saved_metadata(saved);
}

TEST_F(SubscribeHandlerTest, InfoReplacesInvalidUtf8InPrefix){
	const SubscriberCard card{
		.topic = "events",
		.offset = 7,
		.prefix = "user.\xff.created",
		.ipc_path = fifo_path,
		.channel = nullptr
	};
	ASSERT_TRUE(clients.insert("client0", card));
	const INFO request{
		.reply_path = fifo_path,
		.client_id = "client0"
	};

	expect_fifo_response(handler, request, RESPONSE{
		.request_type = INFO::type,
		.status = 0,
		.text = nlohmann::json{
			{"client", request.client_id},
			{"topic", card.topic},
			{"offset", card.offset},
			{"prefix", "user.\uFFFD.created"},
			{"ipc", card.ipc_path}
		}.dump()
	});
	expect_saved_metadata(card);
}

namespace {

class CommitHandlerTest : public SubscribeHandlerTest{
protected:
	void start_subscription(const std::string& client_id, std::uint32_t offset,
	                        Fifo& reply_reader, const std::string& reply_path){
		auto command = make_request();
		command.client_id = client_id;
		command.reply_path = reply_path;
		command.has_offset = 1;
		command.offset = offset;
		ASSERT_NO_FATAL_FAILURE(expect_subscribe_success(command, reply_reader));
		ASSERT_TRUE(clients.find(client_id).has_value());
		ASSERT_TRUE(is_active(client_id));
	}

	void start_subscription(const std::string& client_id, std::uint32_t offset){
		start_subscription(client_id, offset, reader, fifo_path);
	}

	void expect_card(const std::string& client_id, const SubscriberCard& expected){
		const auto card = clients.find(client_id);
		ASSERT_TRUE(card.has_value());
		EXPECT_EQ(card->topic, expected.topic);
		EXPECT_EQ(card->offset, expected.offset);
		EXPECT_EQ(card->prefix, expected.prefix);
		EXPECT_EQ(card->ipc_path, expected.ipc_path);
		EXPECT_EQ(card->channel, expected.channel);
	}
};

}

TEST_F(CommitHandlerTest, UpdatesOnlyOffsetOfActiveClientWithoutResponse){
	ASSERT_NO_FATAL_FAILURE(start_subscription("client0", 7));
	const auto saved = clients.find("client0");
	ASSERT_TRUE(saved.has_value());
	const COMMIT command{
		.reply_path = "",
		.client_id = "client0",
		.next_offset = 8
	};

	handler.handle(command);
	auto expected = *saved;
	expected.offset = 8;
	expect_card("client0", expected);   // same channel: the same Sender is still in use
	EXPECT_EQ(clients.get_size(), 1u);
	EXPECT_TRUE(is_active("client0"));
	senders.stop();
	EXPECT_EQ(read_until_eof(), SHUTDOWN{}.serialize());
}

TEST_F(CommitHandlerTest, UnknownClientIsNotCreated){
	const COMMIT command{
		.reply_path = "",
		.client_id = "unknown",
		.next_offset = 8
	};

	handler.handle(command);
	EXPECT_FALSE(clients.find(command.client_id).has_value());
	expect_no_subscription();
}

TEST_F(CommitHandlerTest, InactiveClientKeepsSavedMetadata){
	const auto saved = saved_card();
	ASSERT_TRUE(clients.insert("client0", saved));
	const COMMIT command{
		.reply_path = "",
		.client_id = "client0",
		.next_offset = 8
	};

	handler.handle(command);
	expect_saved_metadata(saved);
	EXPECT_FALSE(is_active("client0"));
}

TEST_F(CommitHandlerTest, InvalidClientIdDoesNotChangeExistingSubscription){
	ASSERT_NO_FATAL_FAILURE(start_subscription("client0", 7));
	const auto saved = clients.find("client0");
	ASSERT_TRUE(saved.has_value());
	const COMMIT command{
		.reply_path = "",
		.client_id = "bad id",
		.next_offset = 8
	};

	handler.handle(command);
	EXPECT_FALSE(clients.find(command.client_id).has_value());
	expect_saved_metadata(*saved);
	EXPECT_TRUE(is_active("client0"));
}

TEST_F(CommitHandlerTest, UpdatesOnlyTheRequestedClient){
	ASSERT_NO_FATAL_FAILURE(start_subscription("client0", 7));
	const auto second_path = (directory.path / "second_reply").string();
	const auto created = second_reader.create_channel(second_path);
	ASSERT_TRUE(created.has_value()) << created.error().message();
	const auto opened = second_reader.open_channel(second_path, true);
	ASSERT_TRUE(opened.has_value()) << opened.error().message();
	ASSERT_NO_FATAL_FAILURE(start_subscription("client1", 20, second_reader, second_path));
	const auto first = clients.find("client0");
	const auto second = clients.find("client1");
	ASSERT_TRUE(first.has_value());
	ASSERT_TRUE(second.has_value());
	const COMMIT command{
		.reply_path = "",
		.client_id = "client0",
		.next_offset = 8
	};

	handler.handle(command);
	auto expected = *first;
	expected.offset = 8;
	expect_card("client0", expected);
	expect_card("client1", *second);
	EXPECT_EQ(clients.get_size(), 2u);
	EXPECT_TRUE(is_active("client0"));
	EXPECT_TRUE(is_active("client1"));
}

TEST_F(CommitHandlerTest, RepeatedCommitKeepsTheSameNextOffset){
	ASSERT_NO_FATAL_FAILURE(start_subscription("client0", 7));
	const auto saved = clients.find("client0");
	ASSERT_TRUE(saved.has_value());
	const COMMIT command{
		.reply_path = "",
		.client_id = "client0",
		.next_offset = 8
	};

	handler.handle(command);
	auto expected = *saved;
	expected.offset = 8;
	expect_card("client0", expected);
	handler.handle(command);
	expect_card("client0", expected);
	EXPECT_EQ(clients.get_size(), 1u);
	EXPECT_TRUE(is_active("client0"));
}

TEST_F(CommitHandlerTest, ClosedChannelWithoutShutdownIsStillRejected){
	ASSERT_NO_FATAL_FAILURE(start_subscription("client0", 7));
	senders.stop();
	const auto saved = clients.find("client0");
	ASSERT_TRUE(saved.has_value());
	ASSERT_FALSE(is_active("client0"));

	handler.handle(COMMIT{.reply_path = "", .client_id = "client0", .next_offset = 8});
	expect_card("client0", *saved);
}

TEST_F(CommitHandlerTest, ShutdownAcceptsCommitAfterSendersStop){
	ASSERT_NO_FATAL_FAILURE(start_subscription("client0", 7));
	handler.begin_shutdown();
	senders.stop();
	EXPECT_EQ(read_until_eof(), SHUTDOWN{}.serialize());
	const auto saved = clients.find("client0");
	ASSERT_TRUE(saved.has_value());
	ASSERT_FALSE(is_active("client0"));

	handler.handle(COMMIT{.reply_path = "", .client_id = "client0", .next_offset = 8});
	auto expected = *saved;
	expected.offset = 8;
	expect_card("client0", expected);  
	EXPECT_EQ(clients.get_size(), 1u);
}

TEST_F(CommitHandlerTest, ShutdownAcceptsCommitOfStillActiveClient){
	ASSERT_NO_FATAL_FAILURE(start_subscription("client0", 7));
	handler.begin_shutdown();
	const auto saved = clients.find("client0");
	ASSERT_TRUE(saved.has_value());

	handler.handle(COMMIT{.reply_path = "", .client_id = "client0", .next_offset = 9});
	auto expected = *saved;
	expected.offset = 9;
	expect_card("client0", expected);
	EXPECT_TRUE(is_active("client0"));
}

TEST_F(CommitHandlerTest, ShutdownStillRejectsDisconnectedClient){
	const auto saved = saved_card();   // channel == nullptr: disconnected earlier
	ASSERT_TRUE(clients.insert("client0", saved));
	handler.begin_shutdown();

	handler.handle(COMMIT{.reply_path = "", .client_id = "client0", .next_offset = 8});
	expect_saved_metadata(saved);
}

TEST_F(CommitHandlerTest, ShutdownDoesNotCreateUnknownClient){
	handler.begin_shutdown();

	handler.handle(COMMIT{.reply_path = "", .client_id = "unknown", .next_offset = 8});
	expect_no_subscription();
}

TEST_F(CommitHandlerTest, ShutdownRejectsInvalidClientId){
	ASSERT_NO_FATAL_FAILURE(start_subscription("client0", 7));
	handler.begin_shutdown();
	senders.stop();
	const auto saved = clients.find("client0");
	ASSERT_TRUE(saved.has_value());

	handler.handle(COMMIT{.reply_path = "", .client_id = "bad id", .next_offset = 8});
	EXPECT_FALSE(clients.find("bad id").has_value());
	expect_card("client0", *saved);
}

TEST_F(CommitHandlerTest, ShutdownCommitsOfTwoClientsAreIndependent){
	ASSERT_NO_FATAL_FAILURE(start_subscription("client0", 7));
	const auto second_path = (directory.path / "second_reply").string();
	const auto created = second_reader.create_channel(second_path);
	ASSERT_TRUE(created.has_value()) << created.error().message();
	const auto opened = second_reader.open_channel(second_path, true);
	ASSERT_TRUE(opened.has_value()) << opened.error().message();
	ASSERT_NO_FATAL_FAILURE(start_subscription("client1", 20, second_reader, second_path));
	handler.begin_shutdown();
	senders.stop();
	const auto first = clients.find("client0");
	const auto second = clients.find("client1");
	ASSERT_TRUE(first.has_value());
	ASSERT_TRUE(second.has_value());

	handler.handle(COMMIT{.reply_path = "", .client_id = "client1", .next_offset = 25});
	handler.handle(COMMIT{.reply_path = "", .client_id = "client0", .next_offset = 8});
	auto expected_first = *first;
	expected_first.offset = 8;
	auto expected_second = *second;
	expected_second.offset = 25;
	expect_card("client0", expected_first);
	expect_card("client1", expected_second);
}


TEST_F(SubscribeHandlerTest, RemembersReplyFifoOfAnsweredRequest){
	handler.handle(LIST{.reply_path = fifo_path});
	EXPECT_TRUE(ipc_paths.contains(fifo_path));
	EXPECT_EQ(ipc_paths.size(), 1u);
}

TEST_F(SubscribeHandlerTest, RemembersSubscriberFifo){
	const auto request = make_request();
	ASSERT_NO_FATAL_FAILURE(expect_subscribe_success(request, reader));
	EXPECT_TRUE(ipc_paths.contains(request.reply_path));
	EXPECT_EQ(ipc_paths.size(), 1u);
}

TEST_F(SubscribeHandlerTest, RemembersFifoOfRejectedSubscribe){
	auto request = make_request();
	request.topic = "missing";
	handler.handle(request);   // status 2 goes to the client's FIFO
	EXPECT_TRUE(ipc_paths.contains(request.reply_path));
}

TEST_F(SubscribeHandlerTest, DoesNotRememberInvalidReplyPath){
	handler.handle(LIST{.reply_path = ""});
	auto request = make_request();
	request.reply_path = "";
	handler.handle(request);
	EXPECT_EQ(ipc_paths.size(), 0u);
}

TEST_F(SubscribeHandlerTest, DoesNotRememberFifoItCouldNotOpen){
	const auto missing = (directory.path / "missing_fifo").string();
	handler.handle(LIST{.reply_path = missing});
	auto request = make_request();
	request.reply_path = missing;
	handler.handle(request);
	EXPECT_EQ(ipc_paths.size(), 0u);
}

TEST_F(SubscribeHandlerTest, RepeatedRequestsRememberThePathOnce){
	handler.handle(LIST{.reply_path = fifo_path});
	handler.handle(LIST{.reply_path = fifo_path});
	handler.handle(INFO{.reply_path = fifo_path, .client_id = "client0"});
	EXPECT_EQ(ipc_paths.size(), 1u);
}

TEST_F(SubscribeHandlerTest, CleanupRemovesFifoLeftByCrashedSubscriber){
	const auto request = make_request();
	ASSERT_NO_FATAL_FAILURE(expect_subscribe_success(request, reader));
	// The client is gone without unlinking its FIFO; the server exits.
	senders.stop();
	EXPECT_EQ(ipc_paths.remove_all(), 1u);
	EXPECT_FALSE(std::filesystem::exists(request.reply_path));
}

TEST_F(SubscribeHandlerTest, CleanupKeepsRegularFileGivenAsReplyPath){
	const auto file = (directory.path / "not_a_fifo").string();
	std::ofstream{file} << "keep me";
	handler.handle(LIST{.reply_path = file});
	senders.stop();   // whatever was written, the file must survive the cleanup
	ipc_paths.remove_all();
	EXPECT_TRUE(std::filesystem::is_regular_file(file));
}

namespace {

class SubscribeOffsetTest : public SubscribeHandlerTest{
protected:
	Topic* topic = nullptr;
	std::string second_path;

	void SetUp() override{
		SubscribeHandlerTest::SetUp();
		if (HasFatalFailure())
			return;
		topic = registry.find_topic("events");
		ASSERT_NE(topic, nullptr);
	}

	void open_second_reader(){
		second_path = (directory.path / "second_reply").string();
		const auto created = second_reader.create_channel(second_path);
		ASSERT_TRUE(created.has_value()) << created.error().message();
		const auto opened = second_reader.open_channel(second_path, true);
		ASSERT_TRUE(opened.has_value()) << opened.error().message();
	}

	void produce(std::initializer_list<std::string_view> keys){
		for (const auto key : keys)
			ASSERT_TRUE(topic->send_command(Produce{.key = std::string{key}, .value = "v"}));
	}

	void subscribe(const std::string& client_id, std::optional<std::uint32_t> offset,
	               const std::string& reply_path){
		auto command = make_request();
		command.client_id = client_id;
		command.reply_path = reply_path;
		command.has_offset = offset ? 1 : 0;
		command.offset = offset.value_or(0);
		handler.handle(command);
		ASSERT_TRUE(is_active(client_id)) << client_id << " was not subscribed";
	}

	void subscribe(const std::string& client_id, std::optional<std::uint32_t> offset){
		subscribe(client_id, offset, fifo_path);
	}

	void disconnect(const std::string& client_id){
		handler.handle(DISCONNECT{.reply_path = "", .client_id = client_id});
	}

	static std::vector<std::byte> read_until_eof(Fifo& from){
		std::vector<std::byte> received;
		std::array<std::byte, 256> buffer{};
		const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(3);
		while (std::chrono::steady_clock::now() < deadline){
			const auto count = from.read_from_channel(buffer);
			if (count.has_value() && *count == 0)
				return received;
			if (count.has_value()){
				const auto bytes = std::span(buffer).first(*count);
				received.insert(received.end(), bytes.begin(), bytes.end());
				continue;
			}
			EXPECT_EQ(count.error(), std::make_error_code(std::errc::resource_unavailable_try_again));
			std::this_thread::sleep_for(std::chrono::milliseconds(1));
		}
		ADD_FAILURE() << "No EOF on the subscriber FIFO.";
		return received;
	}

	static std::vector<std::string> frames(std::span<const std::byte> bytes){
		std::vector<std::string> out;
		while (bytes.size() >= 5){
			std::uint32_t len = 0;
			for (std::size_t i = 0; i < 4; ++i)
				len |= std::to_integer<std::uint32_t>(bytes[1 + i]) << (8 * i);
			if (bytes.size() < 5 + std::size_t{len})
				break;
			const auto frame = bytes.first(5 + std::size_t{len});
			const auto type = std::to_integer<std::uint8_t>(frame[0]);
			if (type == MSG::type){
				const auto msg = MSG::deserialize(frame);
				out.push_back(msg ? std::format("MSG {} {}", msg->offset, msg->key) : "broken MSG");
			}
			else if (type == RESPONSE::type){
				const auto response = RESPONSE::deserialize(frame);
				out.push_back(response ? std::format("RESPONSE {}", response->status) : "broken RESPONSE");
			}
			else if (type == SHUTDOWN::type)
				out.push_back(SHUTDOWN::deserialize(frame) ? "SHUTDOWN" : "broken SHUTDOWN");
			else
				out.push_back(std::format("unknown frame type {}", type));
			bytes = bytes.subspan(5 + std::size_t{len});
		}
		if (!bytes.empty())
			out.push_back(std::format("{} trailing bytes", bytes.size()));
		return out;
	}

	std::vector<std::string> received(Fifo& from){
		return frames(read_until_eof(from));
	}

	std::vector<std::string> received(){
		return received(reader);
	}
};

using Frames = std::vector<std::string>;

}

TEST_F(SubscribeOffsetTest, OffsetPastTheEndSkipsLiveMessagesBelowIt){
	produce({"user.0", "user.1"});
	subscribe("client0", 4);
	produce({"user.2", "user.3", "user.4", "user.5"});
	disconnect("client0");

	EXPECT_EQ(received(), (Frames{"RESPONSE 0", "MSG 4 user.4", "MSG 5 user.5", "SHUTDOWN"}));
}

TEST_F(SubscribeOffsetTest, OffsetPastTheEndOfEmptyTopic){
	subscribe("client0", 2);
	produce({"user.0", "user.1", "user.2", "user.3"});
	disconnect("client0");

	EXPECT_EQ(received(), (Frames{"RESPONSE 0", "MSG 2 user.2", "MSG 3 user.3", "SHUTDOWN"}));
}

TEST_F(SubscribeOffsetTest, OffsetPastTheEndKeepsThePrefixFilter){
	produce({"user.0"});
	subscribe("client0", 3);   // prefix "user."
	produce({"other.1", "user.2", "other.3", "user.4", "other.5"});
	disconnect("client0");

	EXPECT_EQ(received(), (Frames{"RESPONSE 0", "MSG 4 user.4", "SHUTDOWN"}));
}

TEST_F(SubscribeOffsetTest, ResumedOffsetPastTheEndSkipsLiveMessagesBelowIt){
	ASSERT_TRUE(clients.insert("client0", saved_card()));
	produce({"user.0", "user.1"});
	subscribe("client0", std::nullopt);
	produce({"user.2", "user.3", "user.4", "user.5", "user.6", "user.7", "user.8"});
	disconnect("client0");

	EXPECT_EQ(received(), (Frames{"RESPONSE 0", "MSG 7 user.7", "MSG 8 user.8", "SHUTDOWN"}));
}

TEST_F(SubscribeOffsetTest, OnlyTheSubscriberWithTheOffsetSkips){
	ASSERT_NO_FATAL_FAILURE(open_second_reader());
	subscribe("client0", 0);
	subscribe("client1", 3, second_path);
	produce({"user.0", "user.1", "user.2", "user.3", "user.4"});
	disconnect("client0");
	disconnect("client1");

	EXPECT_EQ(received(reader), (Frames{"RESPONSE 0",
		"MSG 0 user.0", "MSG 1 user.1", "MSG 2 user.2", "MSG 3 user.3", "MSG 4 user.4", "SHUTDOWN"}));
	EXPECT_EQ(received(second_reader), (Frames{"RESPONSE 0", "MSG 3 user.3", "MSG 4 user.4", "SHUTDOWN"}));
}


TEST_F(SubscribeOffsetTest, NewClientGetsTheWholeHistoryThenLiveMessages){
	produce({"user.0", "user.1"});
	subscribe("client0", std::nullopt);
	produce({"user.2"});
	disconnect("client0");

	EXPECT_EQ(received(), (Frames{"RESPONSE 0", "MSG 0 user.0", "MSG 1 user.1", "MSG 2 user.2", "SHUTDOWN"}));
}

TEST_F(SubscribeOffsetTest, OffsetInsideTheHistoryReplaysItThenLiveMessages){
	produce({"user.0", "user.1", "user.2", "user.3"});
	subscribe("client0", 2);
	produce({"user.4"});
	disconnect("client0");

	EXPECT_EQ(received(), (Frames{"RESPONSE 0", "MSG 2 user.2", "MSG 3 user.3", "MSG 4 user.4", "SHUTDOWN"}));
}

TEST_F(SubscribeOffsetTest, OffsetAtTheEndGetsOnlyNewMessages){
	produce({"user.0", "user.1"});
	subscribe("client0", 2);
	produce({"user.2", "user.3"});
	disconnect("client0");

	EXPECT_EQ(received(), (Frames{"RESPONSE 0", "MSG 2 user.2", "MSG 3 user.3", "SHUTDOWN"}));
}

TEST_F(SubscribeOffsetTest, LowerOffsetAfterDisconnectReplaysAgain){
	subscribe("client0", 0);
	produce({"user.0", "user.1", "user.2"});
	disconnect("client0");
	ASSERT_EQ(received(), (Frames{"RESPONSE 0", "MSG 0 user.0", "MSG 1 user.1", "MSG 2 user.2", "SHUTDOWN"}));

	subscribe("client0", 1);
	produce({"user.3"});
	disconnect("client0");

	EXPECT_EQ(received(), (Frames{"RESPONSE 0", "MSG 1 user.1", "MSG 2 user.2", "MSG 3 user.3", "SHUTDOWN"}));
}
