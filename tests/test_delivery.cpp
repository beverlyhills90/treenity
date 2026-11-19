#include <gtest/gtest.h>

import std;
import topic;
import hash_map;
import channel;
import protocol;
import logger;

namespace {

using Bytes = std::vector<std::byte>;
using ByteChannel = chan::Channel<Bytes>;

auto make_card(std::string prefix, std::shared_ptr<ByteChannel> channel) -> SubscriberCard{
	return SubscriberCard{
		.topic = "events",
		.offset = 0,
		.prefix = std::move(prefix),
		.ipc_path = "",
		.channel = std::move(channel)
	};
}

auto msg_bytes(std::uint32_t offset, std::string key, std::string value) -> Bytes{
	return MSG{.offset = offset, .key = std::move(key), .value = std::move(value)}.serialize();
}

}

TEST(TopicDelivery, DeliversOnlyToMatchingPrefix){
	Logger logger{std::cerr};   // outlives the topic
	HashMap<SubscriberCard> clients{};
	auto users = std::make_shared<ByteChannel>();
	auto orders = std::make_shared<ByteChannel>();
	ASSERT_TRUE(clients.insert("client0", make_card("user.", users)));
	ASSERT_TRUE(clients.insert("client1", make_card("order.", orders)));

	Topic topic{"events", clients, logger};
	ASSERT_TRUE(topic.send_command(Subscribe{.client_id = "client0", .prefix = "user."}));
	ASSERT_TRUE(topic.send_command(Subscribe{.client_id = "client1", .prefix = "order."}));

	ASSERT_TRUE(topic.send_command(Produce{.key = "user.created", .value = "hello"}));
	ASSERT_TRUE(topic.send_command(Produce{.key = "order.marker", .value = "marker"}));

	const auto to_users = users->receive();
	ASSERT_TRUE(to_users.has_value());
	EXPECT_EQ(*to_users, msg_bytes(0, "user.created", "hello"));

	const auto to_orders = orders->receive();
	ASSERT_TRUE(to_orders.has_value());
	EXPECT_EQ(*to_orders, msg_bytes(1, "order.marker", "marker"));
}

TEST(TopicDelivery, EveryMatchingSubscriberGetsTheFrame){
	Logger logger{std::cerr};   // outlives the topic
	HashMap<SubscriberCard> clients{};
	auto narrow = std::make_shared<ByteChannel>();
	auto wide = std::make_shared<ByteChannel>();
	ASSERT_TRUE(clients.insert("narrow", make_card("user.created", narrow)));
	ASSERT_TRUE(clients.insert("wide", make_card("", wide)));

	Topic topic{"events", clients, logger};
	ASSERT_TRUE(topic.send_command(Subscribe{.client_id = "narrow", .prefix = "user.created"}));
	ASSERT_TRUE(topic.send_command(Subscribe{.client_id = "wide", .prefix = ""}));
	ASSERT_TRUE(topic.send_command(Produce{.key = "user.created", .value = "v"}));

	const auto expected = msg_bytes(0, "user.created", "v");
	const auto a = narrow->receive();
	const auto b = wide->receive();
	ASSERT_TRUE(a.has_value());
	ASSERT_TRUE(b.has_value());
	EXPECT_EQ(*a, expected);
	EXPECT_EQ(*b, expected);
}

TEST(TopicDelivery, OffsetsFollowTheJournal){
	Logger logger{std::cerr};   // outlives the topic
	HashMap<SubscriberCard> clients{};
	auto channel = std::make_shared<ByteChannel>();
	ASSERT_TRUE(clients.insert("client0", make_card("", channel)));

	Topic topic{"events", clients, logger};
	ASSERT_TRUE(topic.send_command(Subscribe{.client_id = "client0", .prefix = ""}));
	for (std::uint32_t i = 0; i < 3; i++){
		ASSERT_TRUE(topic.send_command(Produce{.key = "k" + std::to_string(i), .value = "v"}));
	}
	for (std::uint32_t i = 0; i < 3; i++){
		const auto frame = channel->receive();
		ASSERT_TRUE(frame.has_value()) << "frame " << i;
		EXPECT_EQ(*frame, msg_bytes(i, "k" + std::to_string(i), "v"));
	}
}

TEST(TopicDelivery, ClosedSubscriberDoesNotStopOthers){
	Logger logger{std::cerr};   // outlives the topic
	HashMap<SubscriberCard> clients{};
	auto alive = std::make_shared<ByteChannel>();
	auto dead = std::make_shared<ByteChannel>();
	ASSERT_TRUE(clients.insert("alive", make_card("user.", alive)));
	ASSERT_TRUE(clients.insert("dead", make_card("user.", dead)));

	Topic topic{"events", clients, logger};
	ASSERT_TRUE(topic.send_command(Subscribe{.client_id = "alive", .prefix = "user."}));
	ASSERT_TRUE(topic.send_command(Subscribe{.client_id = "dead", .prefix = "user."}));

	dead->close();   // what a Sender does when its client is gone

	ASSERT_TRUE(topic.send_command(Produce{.key = "user.a", .value = "1"}));
	ASSERT_TRUE(topic.send_command(Produce{.key = "user.b", .value = "2"}));

	const auto first = alive->receive();
	const auto second = alive->receive();
	ASSERT_TRUE(first.has_value());
	ASSERT_TRUE(second.has_value());
	EXPECT_EQ(*first, msg_bytes(0, "user.a", "1"));
	EXPECT_EQ(*second, msg_bytes(1, "user.b", "2"));
}

TEST(TopicDelivery, SubscriberWithoutCardIsSkipped){
	Logger logger{std::cerr};   // outlives the topic
	HashMap<SubscriberCard> clients{};
	auto channel = std::make_shared<ByteChannel>();
	ASSERT_TRUE(clients.insert("known", make_card("", channel)));

	Topic topic{"events", clients, logger};
	// "ghost" is in the topic's trie but B has no card for it (already removed)
	ASSERT_TRUE(topic.send_command(Subscribe{.client_id = "ghost", .prefix = ""}));
	ASSERT_TRUE(topic.send_command(Subscribe{.client_id = "known", .prefix = ""}));
	ASSERT_TRUE(topic.send_command(Produce{.key = "k", .value = "v"}));

	const auto frame = channel->receive();
	ASSERT_TRUE(frame.has_value());
	EXPECT_EQ(*frame, msg_bytes(0, "k", "v"));
}
