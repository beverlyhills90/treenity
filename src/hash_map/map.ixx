export module hash_map;
import std;

import bucket;


export template <typename V> class HashMap{
private:
	std::uint32_t capacity;
	std::uint32_t size;
	std::unique_ptr<Bucket<V>[]> buckets;
	mutable std::shared_mutex mx;

	std::uint64_t fnv1a64(std::string_view text) const{
		std::uint64_t h = 14695981039346656037ull;
		for (char character : text) {
			auto byte = static_cast<unsigned char>(character);
			h ^= byte;
			h *= 1099511628211ull;
		}
		return h;

	}

	void re_index_buckets(auto& new_buckets){
		std::uint32_t new_capacity = capacity * 2;
		for (std::uint32_t i = 0; i < capacity; i++){
			auto& bucket = buckets[i];
			const auto& b_size = bucket.get_size();
			if (b_size > 0){
				auto& entries = bucket.get_entries();
				for (std::uint32_t j = 0; j < b_size; j++){
					auto& entrie  = entries[j];
					const auto& id = entrie.key.value();
					const auto& metadata = entrie.value;

					auto index = fnv1a64(id);
					index %= new_capacity;
					new_buckets[index].insert_entry(id, metadata);
				}
			}

			else{
				continue;
			}
		}
	}

	void expand_map(){
		auto new_buckets = std::make_unique<Bucket<V>[]>(capacity * 2);
		re_index_buckets(new_buckets);
		capacity *= 2;
		buckets = std::move(new_buckets);
	}

public:

	HashMap()
		:capacity(16),
		size(0),
		buckets(std::make_unique<Bucket<V>[]>(capacity))
		{
		}
	HashMap(const HashMap&) = delete;
	HashMap &operator=(const HashMap&)= delete;
	HashMap(const HashMap&&) = delete;
	HashMap &operator=(const HashMap&&)= delete;


	
	bool insert(const std::string& member, const V& data){
	    std::unique_lock lock(mx);
		std::uint64_t index = fnv1a64(member);
		index %= capacity;
		if (buckets[index].insert_entry(member, data)){
			size++;
			if (size == capacity){
				expand_map();
			}
			return true;
		}
		return false;

	}

	std::optional<V> find(const std::string& member) const{
	    std::shared_lock lock(mx);
		std::uint64_t index = fnv1a64(member);
		index %= capacity;
		if (auto data = buckets[index].find_entry(member);!data){
		    return std::nullopt;
		}
		else {
		    return data->value;
		}
	}

	std::uint32_t get_size() const{
	    std::shared_lock lock(mx);
		return size;
	}

	bool update(const std::string& key, const V& data){
	    std::unique_lock lock(mx);
    	std::uint64_t index = fnv1a64(key);
    	index %= capacity;
    	auto entry = buckets[index].find_entry(key);
        if (!entry){
        	    return false;
        }
        entry->value = data;
        return true;
	}

	bool remove(const std::string& key){
	    std::unique_lock lock(mx);
		std::uint64_t index = fnv1a64(key);
		index %= capacity;
		if (!buckets[index].remove_entry(key))
			return false;
		size--;
		return true;
	}
};
