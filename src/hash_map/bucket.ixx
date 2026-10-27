module;
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <utility>
export module bucket;


export struct ClientMetadata {
	std::string topic;
	std::uint32_t offset = 0;
	std::string prefix;
	std::string ipc_path;
};

export struct Entry {
	std::optional<std::string> key = std::nullopt;
	ClientMetadata value;
};

export class Bucket {
private:
std::uint32_t size;
std::uint32_t capacity;
std::unique_ptr<Entry[]> entries;


	void move_entries(auto& new_entries){
		for (std::uint32_t i = 0; i < size; i++){
			if(entries[i].key != std::nullopt){
				new_entries[i].key = entries[i].key;
				new_entries[i].value = entries[i].value;
			}
			if(entries[i].key == std::nullopt){
				return;
			}
		}
	}

	void expand_bucket(){
		capacity *= 2;
		std::unique_ptr<Entry []> new_entries = std::make_unique<Entry[]>(capacity);
		move_entries(new_entries);
		entries = std::move(new_entries);
	}



public:
	Bucket()
		:size(0),
		capacity(4),
		entries(std::make_unique<Entry[]>(capacity))
		{

		}

	bool insert_entry(const std::string& key, const ClientMetadata& metadata)	{
		for (std::uint32_t i = 0; i < capacity; i++){
			if (entries[i].key == std::nullopt){
				entries[i].key = key;
				entries[i].value = metadata;
				size++;
				if (size == capacity) {
					expand_bucket();
				}
				return true;
			}
			if (entries[i].key == key){
				return false;
			}
		}
		return false;
	}

	Entry* find_entry(const std::string& key) {
		for (std::uint32_t i = 0; i < capacity; i++){
			if (entries[i].key == key){
				return &entries[i];
			}
			if (entries[i].key == std::nullopt){
				return nullptr;
			}
		}
		return nullptr;
	}

	const std::uint32_t& get_size(){
		return size;
	}

	const std::unique_ptr<Entry[]>& get_entries(){
		return entries;
	}
};


