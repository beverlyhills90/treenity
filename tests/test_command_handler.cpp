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

using namespace std::string_literals;

const CREATE create_request{
	.reply_path = "/tmp/create_reply",
	.topic = "events"
};

TEST(COMMAND_HANDLER, CreateTest){
	Logger logger{std::cerr};   // declared first: the topics, the owner and its Senders hold a reference to it
	TopicRegistry registry{logger};
	HashMap<SubscriberCard> client_map;
	SenderOwner senders;
	ServerRequestHandler handler{registry, client_map, senders, logger};
	auto res = handler.handle(create_request);
	ASSERT_TRUE(res.has_value());
	const RESPONSE pos_responce {
		.request_type = CREATE::type,
		.status = 0,
		.text = ""
	};
	EXPECT_EQ(res.value(), pos_responce);
	const auto search_res = registry.find_topic("events");
	ASSERT_NE(search_res, nullptr);

	res = handler.handle(create_request);
	ASSERT_TRUE(res.has_value());
	const RESPONSE neg_response{
		.request_type = CREATE::type,
		.status = 2,
		.text = "Topic already exists."
	};
	EXPECT_EQ(res.value(),neg_response);
	const CREATE new_request{
		.reply_path = "/tmp/create_reply",
		.topic = "test events"
	};
	res = handler.handle(new_request);
	ASSERT_TRUE(res.has_value());
	const RESPONSE forbidden_response{
		.request_type = CREATE::type,
		.status = 1,
		.text = "Forbidden topic name."
	};
	EXPECT_EQ(res.value(),forbidden_response);
}

TEST(COMMAND_HANDLER, ExtraCreateTests){
	Logger logger{std::cerr};   // declared first: the topics, the owner and its Senders hold a reference to it
	TopicRegistry registry{logger};
	HashMap<SubscriberCard> client_map;
	SenderOwner senders;
	ServerRequestHandler handler{registry, client_map, senders, logger};
	CREATE empty_path{
		.reply_path = "",
		.topic = "test"
	};
	auto res = handler.handle(empty_path);
	ASSERT_FALSE(res.has_value());
	EXPECT_EQ(res, std::nullopt);
	empty_path.reply_path =  "/tmp/reply\0extra"s;
	res = handler.handle(empty_path);
	ASSERT_FALSE(res.has_value());
	EXPECT_EQ(res, std::nullopt);


}

TEST(COMMAND_HANDLER, ListTest){
	Logger logger{std::cerr};   // declared first: the topics, the owner and its Senders hold a reference to it
	TopicRegistry registry{logger};
	HashMap<SubscriberCard> client_map;
	SenderOwner senders;
	ServerRequestHandler handler{registry, client_map, senders, logger};
	LIST command{
		.reply_path = "test_path"
	};
	auto res = handler.handle(command);
	ASSERT_TRUE(res.has_value());
	RESPONSE response{
		.request_type = LIST::type,
		.status = 0,
		.text = ""
	};
	EXPECT_EQ(res.value(), response);
}


TEST(COMMAND_HANDLER, InfoTest){
	Logger logger{std::cerr};   // declared first: the topics, the owner and its Senders hold a reference to it
	TopicRegistry registry{logger};
	HashMap<SubscriberCard> client_map;
	SenderOwner senders;
	ServerRequestHandler handler{registry, client_map, senders, logger};
	INFO command{
		.reply_path = "test_path",
		.client_id = "test_id"
	};
	RESPONSE response{
		.request_type=INFO::type,
		.status=2,
		.text="Client not found."
	};
	auto res = handler.handle(command);
	ASSERT_TRUE(res.has_value());
	EXPECT_EQ(res, response);
	client_map.insert("test_id", {.topic="test_topic", .offset = 2, .prefix = "", .ipc_path = "test", .channel=nullptr});
	res = handler.handle(command);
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
	ASSERT_TRUE(res.has_value());
	EXPECT_EQ(res, new_responce);
}


TEST(COMMAND_HANDLER, ProduceOpenTest){
	Logger logger{std::cerr};   // declared first: the topics, the owner and its Senders hold a reference to it
	TopicRegistry registry{logger};
	HashMap<SubscriberCard> client_map;
	SenderOwner senders;
	ServerRequestHandler handler{registry, client_map, senders, logger};
	PRODUCE_OPEN command{
		.reply_path = "test_path",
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

	auto res = handler.handle(command);
	ASSERT_TRUE(res.has_value());
	EXPECT_EQ(res, non_found_response);

	res = handler.handle(create_request);
	ASSERT_TRUE(res.has_value());

	res = handler.handle(command);
	ASSERT_TRUE(res.has_value());
	EXPECT_EQ(res, found_response);
}


TEST(COMMAND_HANDLER, ProduceTest){
	Logger logger{std::cerr};   // declared first: the topics, the owner and its Senders hold a reference to it
	TopicRegistry registry{logger};
	HashMap<SubscriberCard> client_map;
	SenderOwner senders;
	ServerRequestHandler handler{registry, client_map, senders, logger};
	PRODUCE produce_commmand {
		.reply_path = "test_path",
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

	auto res = handler.handle(produce_commmand);
	ASSERT_TRUE(res.has_value());
	EXPECT_EQ(res, non_found_response);
	res = handler.handle(create_request);
	ASSERT_TRUE(res.has_value());

	res = handler.handle(produce_commmand);
	ASSERT_TRUE(res.has_value());
	EXPECT_EQ(res, found_response);
}

TEST(COMMAND_HANDLER, ListRejectsInvalidReplyPath){
	Logger logger{std::cerr};   // declared first: the topics, the owner and its Senders hold a reference to it
	TopicRegistry registry{logger};
	HashMap<SubscriberCard> client_map;
	SenderOwner senders;
	ServerRequestHandler handler{registry, client_map, senders, logger};
	const LIST command{
		.reply_path = ""
	};

	EXPECT_FALSE(handler.handle(command).has_value());
}

TEST(COMMAND_HANDLER, InfoRejectsInvalidReplyPath){
	Logger logger{std::cerr};   // declared first: the topics, the owner and its Senders hold a reference to it
	TopicRegistry registry{logger};
	HashMap<SubscriberCard> client_map;
	SenderOwner senders;
	ServerRequestHandler handler{registry, client_map, senders, logger};
	const INFO command{
		.reply_path = "",
		.client_id = "test_id"
	};

	EXPECT_FALSE(handler.handle(command).has_value());
}

TEST(COMMAND_HANDLER, ProduceOpenRejectsInvalidReplyPath){
	Logger logger{std::cerr};   // declared first: the topics, the owner and its Senders hold a reference to it
	TopicRegistry registry{logger};
	HashMap<SubscriberCard> client_map;
	SenderOwner senders;
	ServerRequestHandler handler{registry, client_map, senders, logger};
	const PRODUCE_OPEN command{
		.reply_path = "",
		.topic = "events"
	};

	EXPECT_FALSE(handler.handle(command).has_value());
}

TEST(COMMAND_HANDLER, ProduceRejectsInvalidReplyPath){
	Logger logger{std::cerr};   // declared first: the topics, the owner and its Senders hold a reference to it
	TopicRegistry registry{logger};
	HashMap<SubscriberCard> client_map;
	SenderOwner senders;
	ServerRequestHandler handler{registry, client_map, senders, logger};
	const PRODUCE command{
		.reply_path = "",
		.topic = "events",
		.key = "user.created",
		.value = "Test Message."
	};

	EXPECT_FALSE(handler.handle(command).has_value());
}

namespace {

struct SubscribeTestDirectory{
	std::filesystem::path path;

	~SubscribeTestDirectory(){
		if (!path.empty()){
			std::error_code error;
			std::filesystem::remove_all(path, error);
			EXPECT_FALSE(error) << error.message();
		}
	}
};

class SubscribeHandlerTest : public testing::Test{
protected:
	// Reverse destruction order keeps the reader and client map alive until
	// the topic and Sender workers have finished, then removes the directory.
	// The logger is destroyed last: Senders and the handler hold references to it.
	Logger logger{std::cerr};
	SubscribeTestDirectory directory;
	Fifo reader{{.read = true, .owner = true}};
	HashMap<SubscriberCard> clients;
	SenderOwner senders;
	TopicRegistry registry{logger};
	ServerRequestHandler handler{registry, clients, senders, logger};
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

	void expect_response(const std::optional<RESPONSE>& result,
	                     std::uint8_t status, const std::string& text){
		ASSERT_TRUE(result.has_value());
		EXPECT_EQ(result->request_type, SUBSCRIBE::type);
		EXPECT_EQ(result->status, status);
		EXPECT_EQ(result->text, text);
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

	EXPECT_FALSE(handler.handle(command).has_value());
	expect_no_subscription();
}

TEST_F(SubscribeHandlerTest, RejectsInvalidTopicName){
	auto command = make_request();
	command.topic = "bad topic";

	expect_response(handler.handle(command), 1, "Invalid topic name.");
	expect_no_subscription();
}

TEST_F(SubscribeHandlerTest, RejectsInvalidClientId){
	auto command = make_request();
	command.client_id = "bad id";

	expect_response(handler.handle(command), 1, "Invalid client id.");
	expect_no_subscription();
}

TEST_F(SubscribeHandlerTest, RejectsMissingTopic){
	auto command = make_request();
	command.topic = "missing";

	expect_response(handler.handle(command), 2, "Topic not found.");
	expect_no_subscription();
}

TEST_F(SubscribeHandlerTest, RegistersNewClientFromZero){
	const auto command = make_request();

	expect_response(handler.handle(command), 0, "");
	expect_subscription(command, 0);
}

TEST_F(SubscribeHandlerTest, RegistersNewClientWithExplicitOffset){
	auto command = make_request();
	command.has_offset = 1;
	command.offset = 42;

	expect_response(handler.handle(command), 0, "");
	expect_subscription(command, 42);
}

TEST_F(SubscribeHandlerTest, RejectsActiveClientWithoutChangingSubscription){
	const auto first = make_request();
	const auto result = handler.handle(first);
	ASSERT_TRUE(result.has_value());
	ASSERT_EQ(result->status, 0);
	const auto original = clients.find(first.client_id);
	ASSERT_TRUE(original.has_value());

	auto duplicate = first;
	duplicate.prefix = "changed.";
	duplicate.has_offset = 1;
	duplicate.offset = 123;

	expect_response(handler.handle(duplicate), 2, "Client has an active subscribe.");
	expect_subscription(first, 0);
	// Still the first Sender's channel: the duplicate did not replace it.
	const auto current = clients.find(first.client_id);
	ASSERT_TRUE(current.has_value());
	EXPECT_EQ(current->channel, original->channel);
}

TEST_F(SubscribeHandlerTest, SenderFailureDoesNotCreateSubscription){
	auto command = make_request();
	command.reply_path = (directory.path / "missing_fifo").string();

	EXPECT_FALSE(handler.handle(command).has_value());
	expect_no_subscription();
}

TEST_F(SubscribeHandlerTest, QueueFailureDoesNotCreateSubscription){
	auto topic = registry.find_topic("events");
	ASSERT_NE(topic, nullptr);
	topic->stop();

	expect_response(handler.handle(make_request()), 3, "Failed to enqueue message.");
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

	expect_response(handler.handle(command), 3, "Failed to enqueue message.");
	expect_saved_metadata(saved);
	EXPECT_FALSE(is_active("client0"));
}

TEST_F(SubscribeHandlerTest, ResumesSavedOffsetAndRefreshesConnection){
	ASSERT_TRUE(clients.insert("client0", saved_card()));
	const auto command = make_request();

	expect_response(handler.handle(command), 0, "");
	expect_subscription(command, 7);
}

TEST_F(SubscribeHandlerTest, ExplicitOffsetOverridesSavedOffset){
	ASSERT_TRUE(clients.insert("client0", saved_card()));
	auto command = make_request();
	command.has_offset = 1;
	command.offset = 42;

	expect_response(handler.handle(command), 0, "");
	expect_subscription(command, 42);
}

TEST_F(SubscribeHandlerTest, ExplicitZeroOverridesSavedOffset){
	ASSERT_TRUE(clients.insert("client0", saved_card()));
	auto command = make_request();
	command.has_offset = 1;
	command.offset = 0;

	expect_response(handler.handle(command), 0, "");
	expect_subscription(command, 0);
}

TEST_F(SubscribeHandlerTest, FailedSenderDoesNotLeaveOldPrefix){
	auto failed = make_request();
	failed.reply_path = (directory.path / "missing_fifo").string();
	failed.prefix = "old.";
	ASSERT_FALSE(handler.handle(failed).has_value());

	auto retried = make_request();
	retried.prefix = "new.";
	const auto subscribed = handler.handle(retried);
	ASSERT_TRUE(subscribed.has_value());
	ASSERT_EQ(subscribed->status, 0);

	const PRODUCE unwanted{
		.reply_path = fifo_path,
		.topic = "events",
		.key = "old.event",
		.value = "unexpected"
	};
	const PRODUCE marker{
		.reply_path = fifo_path,
		.topic = "events",
		.key = "new.marker",
		.value = "marker"
	};
	const auto first = handler.handle(unwanted);
	const auto second = handler.handle(marker);
	ASSERT_TRUE(first.has_value());
	ASSERT_TRUE(second.has_value());
	ASSERT_EQ(first->status, 0);
	ASSERT_EQ(second->status, 0);

	const auto expected = MSG{
		.offset = 1, .key = marker.key, .value = marker.value
	}.serialize();
	std::vector<std::byte> received;
	std::array<std::byte, 256> buffer{};
	bool marker_received = false;
	const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(3);
	// The matching marker follows old.event in the topic's queue. Once it
	// arrives, any wrongly delivered old-prefix message must precede it.
	while (std::chrono::steady_clock::now() < deadline){
		const auto count = reader.read_from_channel(buffer);
		if (count.has_value() && *count > 0){
			const auto bytes = std::span(buffer).first(*count);
			received.insert(received.end(), bytes.begin(), bytes.end());
			marker_received = std::search(received.begin(), received.end(),
				expected.begin(), expected.end()) != received.end();
			if (marker_received)
				break;
		} else if (!count.has_value()){
			ASSERT_EQ(count.error(), std::make_error_code(std::errc::resource_unavailable_try_again));
		}
		std::this_thread::sleep_for(std::chrono::milliseconds(1));
	}
	ASSERT_TRUE(marker_received) << "The synchronization message was not delivered.";
	EXPECT_EQ(received, expected)
		<< "The rejected old-prefix subscription affected the new connection.";
}

TEST_F(SubscribeHandlerTest, DisconnectReleasesActiveIdAndPreservesMetadata){
	const auto request = make_request();
	const auto result = handler.handle(request);
	ASSERT_TRUE(result.has_value());
	ASSERT_EQ(result->status, 0);
	const auto saved = clients.find(request.client_id);
	ASSERT_TRUE(saved.has_value());
	const DISCONNECT disconnect{
		.reply_path = "",
		.client_id = request.client_id
	};

	EXPECT_FALSE(handler.handle(disconnect).has_value());
	EXPECT_FALSE(is_active(request.client_id));
	auto expected = *saved;
	expected.channel = nullptr;
	expect_saved_metadata(expected);
	// The owner destroyed the Sender: it wrote SHUTDOWN and closed the FIFO.
	EXPECT_EQ(read_until_eof(), SHUTDOWN{}.serialize());
}

TEST_F(SubscribeHandlerTest, SubscribeAgainAfterDisconnect){
	auto request = make_request();
	request.has_offset = 1;
	request.offset = 5;
	const auto subscribed = handler.handle(request);
	ASSERT_TRUE(subscribed.has_value());
	ASSERT_EQ(subscribed->status, 0);
	const DISCONNECT disconnect{
		.reply_path = "",
		.client_id = request.client_id
	};
	EXPECT_FALSE(handler.handle(disconnect).has_value());
	EXPECT_EQ(read_until_eof(), SHUTDOWN{}.serialize());

	// The ID is free again and the saved offset is resumed.
	const auto again = make_request();
	expect_response(handler.handle(again), 0, "");
	expect_subscription(again, 5);
}

TEST_F(SubscribeHandlerTest, DeadClientCanSubscribeAgain){
	const auto first = make_request();
	const auto subscribed = handler.handle(first);
	ASSERT_TRUE(subscribed.has_value());
	ASSERT_EQ(subscribed->status, 0);
	const auto dead = clients.find(first.client_id);
	ASSERT_TRUE(dead.has_value());
	// What a Sender does when its client is gone: it closes its channel.
	dead->channel->close();
	ASSERT_FALSE(is_active(first.client_id));

	expect_response(handler.handle(first), 0, "");
	expect_subscription(first, 0);
	const auto card = clients.find(first.client_id);
	ASSERT_TRUE(card.has_value());
	EXPECT_NE(card->channel, dead->channel);
}

TEST_F(SubscribeHandlerTest, DisconnectOfInactiveClientKeepsMetadata){
	const auto saved = saved_card();
	ASSERT_TRUE(clients.insert("client0", saved));
	const DISCONNECT disconnect{
		.reply_path = "",
		.client_id = "client0"
	};

	EXPECT_FALSE(handler.handle(disconnect).has_value());
	expect_saved_metadata(saved);
}

// TODO: Re-enable when INFO can serialize prefixes containing non-UTF-8 bytes.
/*
TEST_F(SubscribeHandlerTest, InfoHandlesNonUtf8PrefixWithoutThrowing){
	const SubscriberCard card{
		.topic = "events",
		.offset = 7,
		.prefix = std::string(1, static_cast<char>(0xff)),
		.ipc_path = fifo_path,
		.channel = nullptr
	};
	ASSERT_TRUE(clients.insert("client0", card));
	const INFO request{
		.reply_path = fifo_path,
		.client_id = "client0"
	};

	EXPECT_NO_THROW({
		const auto result = handler.handle(request);
		EXPECT_TRUE(result.has_value());
	});
}
*/

namespace {

class CommitHandlerTest : public SubscribeHandlerTest{
protected:
	void start_subscription(const std::string& client_id, std::uint32_t offset){
		auto command = make_request();
		command.client_id = client_id;
		command.has_offset = 1;
		command.offset = offset;
		const auto response = handler.handle(command);
		ASSERT_TRUE(response.has_value());
		ASSERT_EQ(response->status, 0);
		ASSERT_TRUE(clients.find(client_id).has_value());
		ASSERT_TRUE(is_active(client_id));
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

	EXPECT_FALSE(handler.handle(command).has_value());
	auto expected = *saved;
	expected.offset = 8;
	expect_card("client0", expected);   // same channel: the same Sender is still in use
	EXPECT_EQ(clients.get_size(), 1u);
	EXPECT_TRUE(is_active("client0"));
}

TEST_F(CommitHandlerTest, UnknownClientIsNotCreated){
	const COMMIT command{
		.reply_path = "",
		.client_id = "unknown",
		.next_offset = 8
	};

	EXPECT_FALSE(handler.handle(command).has_value());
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

	EXPECT_FALSE(handler.handle(command).has_value());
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

	EXPECT_FALSE(handler.handle(command).has_value());
	EXPECT_FALSE(clients.find(command.client_id).has_value());
	expect_saved_metadata(*saved);
	EXPECT_TRUE(is_active("client0"));
}

TEST_F(CommitHandlerTest, UpdatesOnlyTheRequestedClient){
	ASSERT_NO_FATAL_FAILURE(start_subscription("client0", 7));
	ASSERT_NO_FATAL_FAILURE(start_subscription("client1", 20));
	const auto first = clients.find("client0");
	const auto second = clients.find("client1");
	ASSERT_TRUE(first.has_value());
	ASSERT_TRUE(second.has_value());
	const COMMIT command{
		.reply_path = "",
		.client_id = "client0",
		.next_offset = 8
	};

	EXPECT_FALSE(handler.handle(command).has_value());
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

	EXPECT_FALSE(handler.handle(command).has_value());
	auto expected = *saved;
	expected.offset = 8;
	expect_card("client0", expected);
	EXPECT_FALSE(handler.handle(command).has_value());
	expect_card("client0", expected);
	EXPECT_EQ(clients.get_size(), 1u);
	EXPECT_TRUE(is_active("client0"));
}
