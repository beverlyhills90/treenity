#include <cstddef>
#include <cstdint>
#include <gtest/gtest.h>
#include <string>
import hash_map;
import bucket;

TEST(HashMapTest, Search){
	HashMap hash_map{};
	auto* res_0 = hash_map.find("");
	EXPECT_EQ(res_0, nullptr);
	ClientMetadata  metadata{};
	hash_map.insert("a", metadata);
	auto*  res_1= hash_map.find("");
	EXPECT_EQ(res_1, nullptr);
};

TEST(HashMapTest, InsertClient){
	HashMap hash_map{};
	ClientMetadata  metadata{};
	auto res = hash_map.insert("a", metadata);
	EXPECT_TRUE(res);
	auto *search = hash_map.find("a");
	EXPECT_EQ(search->key, "a");
};

TEST(HashMapTest, MetadataTest){
	HashMap hash_map{};
	ClientMetadata  metadata{
    	.topic = "orders",
    	.offset = 42,
    	.prefix = "order.",
    	.ipc_path = "/tmp/example.client0"
	};
	hash_map.insert("a", metadata);
	auto* res = hash_map.find("a");
	ASSERT_NE(res, nullptr);

	EXPECT_EQ(res->value.topic, metadata.topic);
	EXPECT_EQ(res->value.offset, metadata.offset);
	EXPECT_EQ(res->value.prefix, metadata.prefix);
	EXPECT_EQ(res->value.ipc_path, metadata.ipc_path);
};

TEST(HashMapTest, MultipleClientsKeepTheirMetadata){
	HashMap hash_map{};
	struct TestClient {
		const char* id;
		ClientMetadata metadata;
	};
	const TestClient clients[] = {
		{
			"client0",
			{
				.topic = "orders",
				.offset = 42,
				.prefix = "order.",
				.ipc_path = "/tmp/example.client0"
			}
		},
		{
			"client1",
			{
				.topic = "users",
				.offset = 17,
				.prefix = "user.create",
				.ipc_path = "/tmp/example.client1"
			}
		},
		{
			"client2",
			{
				.topic = "events",
				.offset = 103,
				.prefix = "",
				.ipc_path = "/tmp/example.client2"
			}
		}
	};

	for (const auto& client : clients){
		ASSERT_TRUE(hash_map.insert(client.id, client.metadata)) << client.id;
	}

	for (const auto& client : clients){
		SCOPED_TRACE(client.id);
		auto* res = hash_map.find(client.id);
		ASSERT_NE(res, nullptr);
		EXPECT_EQ(res->key, client.id);
		EXPECT_EQ(res->value.topic, client.metadata.topic);
		EXPECT_EQ(res->value.offset, client.metadata.offset);
		EXPECT_EQ(res->value.prefix, client.metadata.prefix);
		EXPECT_EQ(res->value.ipc_path, client.metadata.ipc_path);
	}
};

TEST(BucketTest, ExpandBucketTest){
	Bucket bucket{};
	struct TestClient {
		std::string id;
		ClientMetadata metadata;
	};
	// The initial bucket capacity is 4; 9 entries require repeated growth.
	constexpr std::size_t client_count = 9;
	TestClient clients[client_count]{};

	for (std::size_t i = 0; i < client_count; ++i){
		auto suffix = std::to_string(i);
		clients[i] = {
			.id = "client" + suffix,
			.metadata = {
				.topic = "topic" + suffix,
				.offset = static_cast<std::uint32_t>(42 + i),
				.prefix = "prefix" + suffix,
				.ipc_path = "/tmp/example.client" + suffix
			}
		};
	}

	for (std::size_t inserted = 0; inserted < client_count; ++inserted){
		SCOPED_TRACE("Inserting " + clients[inserted].id);
		ASSERT_TRUE(bucket.insert_entry(clients[inserted].id,
			clients[inserted].metadata));

		// Look up entries again: growth can invalidate earlier pointers.
		for (std::size_t i = 0; i <= inserted; ++i){
			const auto& client = clients[i];
			SCOPED_TRACE("Checking " + client.id);
			auto* res = bucket.find_entry(client.id);
			ASSERT_NE(res, nullptr);
			EXPECT_EQ(res->key, client.id);
			EXPECT_EQ(res->value.topic, client.metadata.topic);
			EXPECT_EQ(res->value.offset, client.metadata.offset);
			EXPECT_EQ(res->value.prefix, client.metadata.prefix);
			EXPECT_EQ(res->value.ipc_path, client.metadata.ipc_path);
		}
	}
}

TEST(BucketTest, ExpandMapTest){
	HashMap map{};
	struct TestClient {
		std::string id;
		ClientMetadata metadata;
	};
	constexpr std::size_t client_count = 32;
	TestClient clients[client_count]{};
	for (std::uint32_t i = 0; i < client_count; i++){
		auto suffix = std::to_string(i);
		clients[i] = {
			.id = "client" + suffix,
			.metadata = {
				.topic = "topic" + suffix,
				.offset = static_cast<std::uint32_t>(42 + i),
				.prefix = "prefix" + suffix,
				.ipc_path = "/tmp/example.client" + suffix
			}
		};
	}

	for (std::uint32_t inserted = 0; inserted < client_count; inserted++){
		SCOPED_TRACE("Inserting " + clients[inserted].id);
		ASSERT_TRUE(map.insert(clients[inserted].id, clients[inserted].metadata));
		for (std::uint32_t i = 0; i <= inserted; i++){
			const auto& client = clients[i];
			SCOPED_TRACE("Checking " + client.id);
			auto *res = map.find(client.id);
			ASSERT_NE(res, nullptr);
			EXPECT_EQ(res->key, client.id);
			EXPECT_EQ(res->value.topic, client.metadata.topic);
			EXPECT_EQ(res->value.offset, client.metadata.offset);
			EXPECT_EQ(res->value.prefix, client.metadata.prefix);
			EXPECT_EQ(res->value.ipc_path, client.metadata.ipc_path);
		}

	}

}
