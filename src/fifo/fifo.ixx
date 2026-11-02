module;
#include <cerrno>
#include <cstddef>
#include <expected>
#include <sys/stat.h>
#include <system_error>
#include <unistd.h>
#include <fcntl.h>
import std;

export module fifo;


export struct Permissons{
	bool write = false;
	bool read = false;
	bool owner = false;
};

export class Fifo{
private:
	int fd;
	std::string id;
	Permissons perms;




public:
	Fifo(Permissons permissions):
		fd(-1),
		perms(permissions)
	{

	}

	~Fifo() {
		if (fd != -1){
			close_channel();
		}
		if(perms.owner){
			unlink_channel();
		}
	}

	std::expected<int, std::error_code> create_channel(const std::string& channel_name){
		int result = mkfifo(channel_name.c_str(), 0600);
		if (result == -1){
			return std::unexpected(std::error_code(errno, std::generic_category()));
		}
		id = channel_name;
		return result;
	}

	std::expected<int, std::error_code> open_channel(const std::string& channel_name){
		if (fd != -1)
			return std::unexpected(std::make_error_code(std::errc::operation_not_permitted));

		if (perms.write){
			fd = open(channel_name.c_str(), O_WRONLY);
		}
		else if (perms.read){
			fd = open(channel_name.c_str(), O_RDONLY);
		}
		if (fd != -1){
			return std::unexpected(std::error_code{errno, std::generic_category()});
		}
		return fd;
	}

	std:: expected<void, std::error_code> close_channel(){
		int const& res = close(fd);
		if (res == -1){
			return std::unexpected(std::error_code{errno, std::generic_category()});
		}
		return {};
	}

	std::expected<void, std::error_code> unlink_channel(){
		if (!perms.owner){
			return std::unexpected(std::make_error_code(std::errc::operation_not_permitted));
		}
		int const& result = unlink(id.c_str());
		if (result == -1){
			return std::unexpected(std::error_code{errno, std::generic_category()});
		}
		return {};
	}

	std::expected<void, std::error_code> write_to_channel(std::string_view input){
		if (!perms.write){
			return std::unexpected(std::make_error_code(std::errc::operation_not_permitted));
		}
		auto const& res = write(fd, input.data(), input.size());
		if (res == -1){
			return std::unexpected(std::error_code{errno, std::generic_category()});
		}
		return {};
	}

	std::expected<int, std::error_code> read_from_channel(){
		if (!perms.read){
			return std::unexpected(std::make_error_code(std::errc::operation_not_permitted));
		}
		char buffer[100];
		auto const& res = read(fd, buffer, sizeof(buffer));
		if (res == -1){
			return std::unexpected(std::error_code{errno, std::generic_category()});
		}
		if (res > 0){
			std::cout << buffer << "\n";
		}
		if (res == 0){
			std::cout << res << "\n";
			return -1;
		}
		return 1;
	}
};
