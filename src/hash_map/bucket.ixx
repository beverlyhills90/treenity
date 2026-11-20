export module bucket;
import std;


export struct ClientMetadata {
	std::string topic;
	std::uint32_t offset = 0;
	std::string prefix;
	std::string ipc_path;
};

export template <typename V> struct Entry {
	std::optional<std::string> key = std::nullopt;
	V value;
};

export template<typename V> class Bucket {
private:
std::uint32_t size;
std::uint32_t capacity;
std::unique_ptr<Entry<V>[]> entries;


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
		std::unique_ptr<Entry<V> []> new_entries = std::make_unique<Entry<V>[]>(capacity);
		move_entries(new_entries);
		entries = std::move(new_entries);
	}



public:
	Bucket()
		:size(0),
		capacity(4),
		entries(std::make_unique<Entry<V>[]>(capacity))
		{

		}

	bool insert_entry(const std::string& key, const V& data)	{
		for (std::uint32_t i = 0; i < capacity; i++){
			if (entries[i].key == std::nullopt){
				entries[i].key = key;
				entries[i].value = data;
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

	Entry<V>* find_entry(const std::string& key) {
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

	auto remove_entry(const std::string& key) -> bool{
		for (std::uint32_t i = 0; i < size; i++){
			if (entries[i].key == key){
				const std::uint32_t last = size - 1;
				if (i != last)
					entries[i] = std::move(entries[last]);
				entries[last] = Entry<V>{};
				size--;
				return true;
			}
		}
		return false;
	}

	const std::uint32_t& get_size(){
		return size;
	}

	const std::unique_ptr<Entry<V>[]>& get_entries(){
		return entries;
	}
	
};
