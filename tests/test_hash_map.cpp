#if !defined(__clang__)
// GCC requires standard-library headers to precede module imports.
#include <gtest/gtest.h>
#endif

import std;
import hash_map;
import bucket;

#if defined(__clang__)
// Import modules before GoogleTest to avoid Clang's std::jthread linker bug (LLVM #172241).
#include <gtest/gtest.h>
#endif

TEST(HashMapTest, Search){
	HashMap<ClientMetadata> hash_map{};
	auto res_0 = hash_map.find("");
	EXPECT_FALSE(res_0.has_value());
	ClientMetadata  metadata{};
	hash_map.insert("a", metadata);
	auto  res_1= hash_map.find("");
	EXPECT_FALSE(res_1.has_value());
};

TEST(HashMapTest, InsertClient){
	HashMap<ClientMetadata> hash_map{};
	ClientMetadata  metadata{};
	auto res = hash_map.insert("a", metadata);
	EXPECT_TRUE(res);
	auto search = hash_map.find("a");
	ASSERT_TRUE(search.has_value());
};

TEST(HashMapTest, MetadataTest){
	HashMap<ClientMetadata> hash_map{};
	ClientMetadata  metadata{
		.topic = "orders",
		.offset = 42,
		.prefix = "order.",
		.ipc_path = "/tmp/example.client0"
	};
	hash_map.insert("a", metadata);
	auto res = hash_map.find("a");
	ASSERT_TRUE(res.has_value());

	EXPECT_EQ(res->topic, metadata.topic);
	EXPECT_EQ(res->offset, metadata.offset);
	EXPECT_EQ(res->prefix, metadata.prefix);
	EXPECT_EQ(res->ipc_path, metadata.ipc_path);
};

TEST(HashMapTest, DuplicateInsertKeepsOriginalMetadata){
	const ClientMetadata original{
		.topic = "orders",
		.offset = 42,
		.prefix = "order.",
		.ipc_path = "/tmp/example.client0"
	};
	const ClientMetadata replacement{
		.topic = "users",
		.offset = 99,
		.prefix = "user.create",
		.ipc_path = "/tmp/replacement.client0"
	};
	// Check duplicate insertion both before and after the initial map expansion.
	const std::uint32_t additional_client_counts[] = {0, 16};
	for (std::uint32_t additional_clients : additional_client_counts){
		SCOPED_TRACE("Additional clients: " + std::to_string(additional_clients));
		HashMap<ClientMetadata> hash_map{};
		ASSERT_TRUE(hash_map.insert("client0", original));

		for (std::uint32_t i = 1; i <= additional_clients; ++i){
			auto id = "client" + std::to_string(i);
			ASSERT_TRUE(hash_map.insert(id, ClientMetadata{})) << id;
		}

		EXPECT_FALSE(hash_map.insert("client0", replacement));
		auto res = hash_map.find("client0");
		ASSERT_TRUE(res.has_value());
		EXPECT_EQ(res->topic, original.topic);
		EXPECT_EQ(res->offset, original.offset);
		EXPECT_EQ(res->prefix, original.prefix);
		EXPECT_EQ(res->ipc_path, original.ipc_path);
	}
}

TEST(HashMapTest, MultipleClientsKeepTheirMetadata){
	HashMap<ClientMetadata> hash_map{};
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
		auto res = hash_map.find(client.id);
		ASSERT_TRUE(res.has_value());
		EXPECT_EQ(res->topic, client.metadata.topic);
		EXPECT_EQ(res->offset, client.metadata.offset);
		EXPECT_EQ(res->prefix, client.metadata.prefix);
		EXPECT_EQ(res->ipc_path, client.metadata.ipc_path);
	}
};

TEST(BucketTest, ExpandBucketTest){
	Bucket<ClientMetadata> bucket{};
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
	HashMap<ClientMetadata> map{};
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
			auto res = map.find(client.id);
			ASSERT_TRUE(res.has_value());
			EXPECT_EQ(res->topic, client.metadata.topic);
			EXPECT_EQ(res->offset, client.metadata.offset);
			EXPECT_EQ(res->prefix, client.metadata.prefix);
			EXPECT_EQ(res->ipc_path, client.metadata.ipc_path);
		}

	}

}

TEST(BucketTest, FindNonExistentEntryReturnsNullptr){
	Bucket<ClientMetadata> bucket{};
	ClientMetadata metadata{};
	struct TestClient{
		std::string id;
		ClientMetadata metadata;
	};
	bucket.insert_entry("existing_key", metadata);
	auto* res = bucket.find_entry("non_existent_key");
	EXPECT_EQ(res, nullptr);
	constexpr std::uint32_t clients_num = 6;
	TestClient clients[clients_num]{};
	for (std::uint32_t i = 0; i < clients_num; i++){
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
	for (std::uint32_t i = 0; i < clients_num; i++){
		auto &client = clients[i];
		bucket.insert_entry(client.id, client.metadata);
	}
	auto *new_res = bucket.find_entry("fake_key");
	EXPECT_EQ(new_res, nullptr);
}

TEST(HashMap, CollisionCheck){
	HashMap<ClientMetadata> hash_map{};
	constexpr std::uint32_t clients_num = 5;
	std::vector<std::string> client_names = {"a", "q", "A", "Q", "1"};
	struct TestClient {
		std::string id;
		ClientMetadata metadata;
	};
	TestClient clients[clients_num]{};
	for (std::uint32_t i = 0; i < clients_num; i++){
		auto suffix= std::to_string(i);
		clients[i] = {
			.id =  client_names[i],
			.metadata = {
								.topic = "topic" + suffix,
				.offset = static_cast<std::uint32_t>(42 + i),
				.prefix = "prefix" + suffix,
				.ipc_path = "/tmp/example.client" + suffix
			}
		};
		auto res = hash_map.insert(clients[i].id, clients[i].metadata);
		ASSERT_TRUE(res);
	}
	for (std::uint32_t i = 0; i < clients_num; i++){
		auto &client = clients[i];
		auto res = hash_map.find(client.id);
		ASSERT_TRUE(res.has_value());
		EXPECT_EQ(res->topic, client.metadata.topic);
		EXPECT_EQ(res->offset, client.metadata.offset);
		EXPECT_EQ(res->prefix, client.metadata.prefix);
		EXPECT_EQ(res->ipc_path, client.metadata.ipc_path);
	}
}

TEST(HashMap, UpdateEntry){
	const std::uint32_t client_nums[] = {1,32};
	ClientMetadata test_metadata = {
		.topic = "orders",
		.offset = 42,
		.prefix = "order.",
		.ipc_path = "/tmp/example.client0"
	};
	for (auto &nums : client_nums){
		HashMap<ClientMetadata> hash_map{};
		for (std::uint32_t i = 0; i < nums; i++){
			auto prefix = std::to_string(i);
			hash_map.insert("client" + prefix, test_metadata);
		}
		for (std::uint32_t i = 0; i < nums; i++){
			auto prefix = std::to_string(i);
			ClientMetadata new_metadata = {
				.topic = "orders",
				.offset = static_cast<std::uint32_t>(42 + i),
				.prefix = "order.",
				.ipc_path = "/tmp/example.client0"
			};
			auto res = hash_map.find("client"+ prefix);
			ASSERT_TRUE(res.has_value());
			ASSERT_TRUE(hash_map.update("client"+ prefix, new_metadata));
			res = hash_map.find("client"+ prefix);
			ASSERT_TRUE(res.has_value());
			EXPECT_EQ(res->topic, new_metadata.topic);
			EXPECT_EQ(res->offset, new_metadata.offset);
			EXPECT_EQ(res->prefix, new_metadata.prefix);
			EXPECT_EQ(res->ipc_path, new_metadata.ipc_path);
		}
	}
}


TEST(HashMap, UpdateNonExist){
	HashMap<ClientMetadata> hash_map{};
	ClientMetadata test_metadata = {
		.topic = "orders",
		.offset = 42,
		.prefix = "order.",
		.ipc_path = "/tmp/example.client0"
	};
	ASSERT_FALSE(hash_map.update("client",test_metadata ));
	ASSERT_FALSE(hash_map.find("client").has_value());
}


TEST(HashMapTest, ConcurrentFindDuringInsert){
	constexpr int reader_count = 4;
	constexpr int reads_per_reader = 10000;
	constexpr std::uint32_t inserted_count = 1000;

	HashMap<ClientMetadata> hash_map{};
	const ClientMetadata stable{
		.topic = "orders",
		.offset = 7,
		.prefix = "order.",
		.ipc_path = "/tmp/example.stable"
	};
	ASSERT_TRUE(hash_map.insert("stable", stable));

	std::atomic<int> failed_reads{0};
	{
		std::vector<std::jthread> readers;
		for (int r = 0; r < reader_count; r++){
			readers.emplace_back([&]{
				for (int i = 0; i < reads_per_reader; i++){
					const auto res = hash_map.find("stable");
					if (!res.has_value() || res->offset != stable.offset)
						failed_reads++;
				}
			});
		}

		std::jthread writer([&]{
			for (std::uint32_t i = 0; i < inserted_count; i++){
				hash_map.insert("client" + std::to_string(i), ClientMetadata{
					.topic = "orders",
					.offset = i,
					.prefix = "",
					.ipc_path = ""
				});
			}
		});
	}

	EXPECT_EQ(failed_reads.load(), 0);
	EXPECT_EQ(hash_map.get_size(), inserted_count + 1);
	for (std::uint32_t i = 0; i < inserted_count; i++){
		const auto res = hash_map.find("client" + std::to_string(i));
		ASSERT_TRUE(res.has_value()) << "client" << i;
		EXPECT_EQ(res->offset, i);
	}
}

static ClientMetadata with_offset(std::uint32_t offset){
	ClientMetadata metadata{};
	metadata.offset = offset;
	return metadata;
}

TEST(BucketTest, RemoveExistingEntry){
	Bucket<ClientMetadata> bucket{};
	bucket.insert_entry("a", with_offset(1));
	EXPECT_TRUE(bucket.remove_entry("a"));
	EXPECT_EQ(bucket.find_entry("a"), nullptr);
	EXPECT_EQ(bucket.get_size(), 0u);
}

TEST(BucketTest, RemoveMissingEntryReturnsFalse){
	Bucket<ClientMetadata> bucket{};
	EXPECT_FALSE(bucket.remove_entry("a"));
	bucket.insert_entry("a", ClientMetadata{});
	EXPECT_FALSE(bucket.remove_entry("b"));
	EXPECT_EQ(bucket.get_size(), 1u);
	EXPECT_NE(bucket.find_entry("a"), nullptr);
}

// Removing from the middle must not leave a hole: find stops at the first empty entry.
TEST(BucketTest, RemoveFromMiddleKeepsOtherEntriesFindable){
	Bucket<ClientMetadata> bucket{};
	constexpr std::uint32_t clients_num = 6;
	for (std::uint32_t i = 0; i < clients_num; i++)
		bucket.insert_entry("client" + std::to_string(i), with_offset(i));

	EXPECT_TRUE(bucket.remove_entry("client2"));
	EXPECT_EQ(bucket.get_size(), clients_num - 1);
	EXPECT_EQ(bucket.find_entry("client2"), nullptr);
	for (std::uint32_t i = 0; i < clients_num; i++){
		if (i == 2)
			continue;
		auto* res = bucket.find_entry("client" + std::to_string(i));
		ASSERT_NE(res, nullptr) << "client" << i;
		EXPECT_EQ(res->value.offset, i);
	}
}

TEST(BucketTest, RemoveThenInsertSameKeyDoesNotDuplicate){
	Bucket<ClientMetadata> bucket{};
	bucket.insert_entry("a", with_offset(1));
	bucket.insert_entry("b", with_offset(2));
	bucket.insert_entry("c", with_offset(3));
	EXPECT_TRUE(bucket.remove_entry("b"));

	EXPECT_FALSE(bucket.insert_entry("c", with_offset(30)));
	EXPECT_TRUE(bucket.insert_entry("b", with_offset(20)));
	EXPECT_EQ(bucket.get_size(), 3u);
	EXPECT_EQ(bucket.find_entry("b")->value.offset, 20u);
	EXPECT_EQ(bucket.find_entry("c")->value.offset, 3u);
}

TEST(HashMap, RemoveExistingKey){
	HashMap<ClientMetadata> hash_map{};
	hash_map.insert("a", ClientMetadata{});
	hash_map.insert("b", ClientMetadata{});
	EXPECT_TRUE(hash_map.remove("a"));
	EXPECT_FALSE(hash_map.find("a").has_value());
	EXPECT_TRUE(hash_map.find("b").has_value());
	EXPECT_EQ(hash_map.get_size(), 1u);
}

TEST(HashMap, RemoveMissingKeyReturnsFalse){
	HashMap<ClientMetadata> hash_map{};
	EXPECT_FALSE(hash_map.remove("a"));
	hash_map.insert("a", ClientMetadata{});
	EXPECT_FALSE(hash_map.remove("b"));
	EXPECT_EQ(hash_map.get_size(), 1u);
	EXPECT_TRUE(hash_map.remove("a"));
	EXPECT_FALSE(hash_map.remove("a"));
	EXPECT_EQ(hash_map.get_size(), 0u);
}

TEST(HashMap, RemoveThenInsertSameKey){
	HashMap<ClientMetadata> hash_map{};
	hash_map.insert("a", with_offset(1));
	EXPECT_TRUE(hash_map.remove("a"));
	EXPECT_TRUE(hash_map.insert("a", with_offset(2)));
	auto res = hash_map.find("a");
	ASSERT_TRUE(res.has_value());
	EXPECT_EQ(res->offset, 2u);
	EXPECT_EQ(hash_map.get_size(), 1u);
}

// Enough keys for several entries per bucket; then grow the map past expand_map.
TEST(HashMap, RemoveManyKeepsTheRestAcrossExpand){
	HashMap<ClientMetadata> hash_map{};
	constexpr std::uint32_t first_batch = 40;
	for (std::uint32_t i = 0; i < first_batch; i++)
		ASSERT_TRUE(hash_map.insert("client" + std::to_string(i), with_offset(i)));

	for (std::uint32_t i = 0; i < first_batch; i += 3)
		EXPECT_TRUE(hash_map.remove("client" + std::to_string(i))) << "client" << i;

	constexpr std::uint32_t total = 200;
	for (std::uint32_t i = first_batch; i < total; i++)
		ASSERT_TRUE(hash_map.insert("client" + std::to_string(i), with_offset(i)));

	std::uint32_t expected_size = 0;
	for (std::uint32_t i = 0; i < total; i++){
		const auto res = hash_map.find("client" + std::to_string(i));
		if (i < first_batch && i % 3 == 0){
			EXPECT_FALSE(res.has_value()) << "client" << i;
			continue;
		}
		ASSERT_TRUE(res.has_value()) << "client" << i;
		EXPECT_EQ(res->offset, i);
		expected_size++;
	}
	EXPECT_EQ(hash_map.get_size(), expected_size);
}
