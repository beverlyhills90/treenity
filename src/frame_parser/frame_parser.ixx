module;
#include <expected>
#include <span>
#include <vector>
import std;
import fifo;

export module frame_parser;

struct ParsingError{
	bool error;
	std::error_code code;
	std::size_t bytes_written;

};

export class FrameParser{
private:
	std::vector<std::byte> pending;
	std::vector<std::byte> commands;
	std::size_t pos = 0;
	bool got_frame = false;

	std::uint8_t u8(){
        std::uint8_t v = 0;
        v |= std::uint8_t(pending[pos++]);
        return v;
    }
    std::uint32_t u32(){
        std::uint32_t v = 0;
        for (std::size_t i = 0; i < 4; ++i){
            v |= std::uint32_t(pending[pos + i]) << (8 * i);
        }
        pos += 4;
        return v;
    }

	void check_frame(){
		pos = 0;
		if (pending.size() < 5)
			return;
		u8();
		auto const payload_size = u32();
		std::uint32_t total_size = payload_size + 5;
		if (pending.size() >= 5 + payload_size){
			commands.insert(commands.end(), pending.begin(), pending.begin() + total_size);
			pending.erase(pending.begin(), pending.begin() + total_size);
			got_frame = true;
			check_frame();
		}
		return;
	}

	void clear(){
		commands.clear();
		got_frame = false;
	}
public:
	std::expected<std::span<std::byte>, int> read_bytes(std::span<const std::byte> buffer){
		clear();
		pending.insert(pending.end(), buffer.begin(), buffer.end());
		check_frame();
		if (got_frame)
			return commands;
		return std::unexpected(-1);
	}
};
