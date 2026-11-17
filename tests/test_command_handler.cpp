#include <gtest/gtest.h>
#include <nlohmann/json.hpp>
import std;
import topic;
import command_handler;
import protocol;
import topic_registry;
import hash_map;
import subscriber_sender;

using namespace std::string_literals;

const CREATE create_request{
	.reply_path = "/tmp/create_reply",
	.topic = "events"
};

TEST(COMMAND_HANDLER, CreateTest){
	TopicRegistry registry;
	HashMap<SubscriberCard> client_map;
	HashMap<std::shared_ptr<Sender>> sender_map;
	ServerRequestHandler handler{registry, client_map, sender_map};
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
	TopicRegistry registry;
	HashMap<SubscriberCard> client_map;
	HashMap<std::shared_ptr<Sender>> sender_map;
	ServerRequestHandler handler{registry, client_map, sender_map};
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
	TopicRegistry registry;
	HashMap<SubscriberCard> client_map;
	HashMap<std::shared_ptr<Sender>> sender_map;
	ServerRequestHandler handler{registry, client_map, sender_map};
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
	TopicRegistry registry;
	HashMap<SubscriberCard> client_map;
	HashMap<std::shared_ptr<Sender>> sender_map;
	ServerRequestHandler handler{registry, client_map, sender_map};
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
	TopicRegistry registry;
	HashMap<SubscriberCard> client_map;
	HashMap<std::shared_ptr<Sender>> sender_map;
	ServerRequestHandler handler{registry, client_map, sender_map};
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
	TopicRegistry registry;
	HashMap<SubscriberCard> client_map;
	HashMap<std::shared_ptr<Sender>> sender_map;
	ServerRequestHandler handler{registry, client_map, sender_map};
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
	TopicRegistry registry;
	HashMap<SubscriberCard> client_map;
	HashMap<std::shared_ptr<Sender>> sender_map;
	ServerRequestHandler handler{registry, client_map, sender_map};
	const LIST command{
		.reply_path = ""
	};

	EXPECT_FALSE(handler.handle(command).has_value());
}

TEST(COMMAND_HANDLER, InfoRejectsInvalidReplyPath){
	TopicRegistry registry;
	HashMap<SubscriberCard> client_map;
	HashMap<std::shared_ptr<Sender>> sender_map;
	ServerRequestHandler handler{registry, client_map, sender_map};
	const INFO command{
		.reply_path = "",
		.client_id = "test_id"
	};

	EXPECT_FALSE(handler.handle(command).has_value());
}

TEST(COMMAND_HANDLER, ProduceOpenRejectsInvalidReplyPath){
	TopicRegistry registry;
	HashMap<SubscriberCard> client_map;
	HashMap<std::shared_ptr<Sender>> sender_map;
	ServerRequestHandler handler{registry, client_map, sender_map};
	const PRODUCE_OPEN command{
		.reply_path = "",
		.topic = "events"
	};

	EXPECT_FALSE(handler.handle(command).has_value());
}

TEST(COMMAND_HANDLER, ProduceRejectsInvalidReplyPath){
	TopicRegistry registry;
	HashMap<SubscriberCard> client_map;
	HashMap<std::shared_ptr<Sender>> sender_map;
	ServerRequestHandler handler{registry, client_map, sender_map};
	const PRODUCE command{
		.reply_path = "",
		.topic = "events",
		.key = "user.created",
		.value = "Test Message."
	};

	EXPECT_FALSE(handler.handle(command).has_value());
}
