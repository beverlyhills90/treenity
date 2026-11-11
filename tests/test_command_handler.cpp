#include <gtest/gtest.h>
import std;
import topic;
import command_handler;
import protocol;
import topic_registry;
import hash_map;

using namespace std::string_literals;

const CREATE create_request{
	.reply_path = "/tmp/create_reply",
	.topic = "events"
};

TEST(COMMAND_HANDLER, CreateTest){
	TopicRegistry registry;
	HashMap client_map;
	ServerRequestHandler handler{registry, client_map};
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
	HashMap client_map;
	ServerRequestHandler handler{registry, client_map};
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
	HashMap client_map;
	ServerRequestHandler handler{registry, client_map};
	LIST command{
		.reply_path = "test_path"
	};
	auto res = handler.handle(list);
	ASSERT_TRUE(res.has_value());
	RESPONCE response{
		.request_type = LIST::type,
		.status = 0,
		.text = ""
	};
	EXPECT_EQ(res.value(), response);
}
