#include <gtest/gtest.h>
import std;
import topic;
import command_handler;
import protocol;
import topic_registry;

const CREATE create_request{
	.reply_path = "/tmp/create_reply",
	.topic = "events"
};

TEST(COMMAND_HANDLER, BasicTest){
	TopicRegistry registry;
	ServerRequestHandler handler{registry};
	const auto res = handler.handle(create_request);
	ASSERT_TRUE(res.has_value());
	EXPECT_EQ(res.value(), 1);
	const auto search_res = registry.find_topic("events");
	ASSERT_NE(search_res, nullptr);
}

