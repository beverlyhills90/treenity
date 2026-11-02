#include <gtest/gtest.h>
import std;
import fifo;
import sigint_handler;

TEST(FIFO, BasicCreatingAndDeletingChannels){
	Fifo test_channel{{.read=true, .owner=true}};
	auto res = test_channel.create_channel("tmp/testing_channel");
	EXPECT_TRUE(res.has_value());
	auto new_res = test_channel.unlink_channel();
	EXPECT_TRUE(new_res.has_value());
}

TEST(FIFO, AdvancedCreatingDeleting){
	{
	Fifo test_channel{{.read=true,.owner=true}};
	auto res = test_channel.create_channel("tmp/testing_channel");
	EXPECT_TRUE(res.has_value());
	res = test_channel.create_channel("tmp/testing_channel");
	EXPECT_FALSE(res.has_value());
	}
	Fifo owner_channel{{.read=true,.owner=true}};
	auto res = owner_channel.unlink_channel();
	EXPECT_FALSE(res.has_value());
	auto new_res = owner_channel.create_channel("tmp/testing_channel");
	EXPECT_TRUE(new_res.has_value());
	new_res = owner_channel.create_channel("tmp/testing_channel");
	EXPECT_FALSE(new_res.has_value());
	res = owner_channel.close_channel();
	EXPECT_FALSE(res.has_value());
	res = owner_channel.unlink_channel();
	EXPECT_TRUE(res.has_value());
}

TEST(FIFO, OpenANCreatingNonExistingPath){
	{
	Fifo test_channel{{.read=true,.owner=true}};
	auto res = test_channel.create_channel("tmp/testing_channel");
	EXPECT_TRUE(res.has_value());
	res = test_channel.open_channel("random");
	EXPECT_FALSE(res.has_value());
	}
	Fifo test_channel{{.read=true,.owner=true}};
	auto res = test_channel.create_channel("random/");
	EXPECT_FALSE(res.has_value());
}

TEST(FIFO, FalseUnlink){
	Fifo owner_channel({.read=true, .owner=true});
	Fifo test_channel{{.read=true}};

	auto res = owner_channel.create_channel("tmp/testing_channel");
	ASSERT_TRUE(res.has_value());
	auto new_res = test_channel.unlink_channel();
	EXPECT_FALSE(new_res.has_value());
	new_res = owner_channel.unlink_channel();
	EXPECT_TRUE(new_res.has_value());
	new_res = owner_channel.unlink_channel();
	EXPECT_FALSE(new_res.has_value());
}



/*TEST (FIFO, OpeningChannel){
	Fifo owner_channel{{.read=true, .owner=true}};
	auto res = owner_channel.create_channel("tmp/testing_channel");
	ASSERT_TRUE(res.has_value());
	res = owner_channel.open_channel("tmp/testing_channel");
	ASSERT_TRUE(res.has_value());
	res = owner_channel.open_channel("tmp/testing_channel");
	ASSERT_FALSE(res.has_value());
}

TEST(FIFO, TwoChannelHolders){
	Fifo owner_channel{{.read=true, .owner=true}};
	Fifo test_channel{{.write=true}};
	auto owner_res = owner_channel.create_channel("tmp/testing_channel");
	auto test_res = test_channel.create_channel("tmp/testing_channel");
	ASSERT_TRUE(owner_res.has_value());
	ASSERT_FALSE(test_res.has_value());
	owner_res = owner_channel.open_channel("tmp/testing_channel");
	test_res = test_channel.open_channel("tmp/testing_channel");
	ASSERT_TRUE(owner_res.has_value());
	ASSERT_TRUE(test_res.has_value());
}*/

int main(int argc, char* argv[]) {
    testing::InitGoogleTest(&argc, argv);

    SIGINTHandler handler;

    if (!handler.define_handler()) {
        return 1;
    }

    return RUN_ALL_TESTS();
}
