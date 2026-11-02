#include <gtest/gtest.h>
import std;
import fifo;

TEST(FIFO, CreatingAndDeletingChannels){
	Fifo test_channel{{.owner=true}};
	auto res = test_channel.create_channel("tmp/testing_channel");
	EXPECT_TRUE(res.has_value());
	auto new_res = test_channel.unlink_channel();
	EXPECT_TRUE(new_res.has_value());
}
