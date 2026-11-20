module;
#include <cerrno>
#include <cstddef>
#include <expected>
#include <sys/stat.h>
#include <system_error>
#include <unistd.h>
#include <fcntl.h>
#include <poll.h>
import std;

export module fifo;

constexpr std::chrono::milliseconds poll_slice{50};

export struct Permissons{
	bool write = false;
	bool read = false;
	bool owner = false;
};

export struct WriteError{
	std::error_code code;
	std::size_t bytes_written;
};

export class Fifo{
private:
	int fd;
	bool linked_channel;
	std::string id;
	Permissons perms;




public:
	Fifo(Permissons permissions):
		fd(-1),
		linked_channel(false),
		perms(permissions)
	{

	}

	Fifo(const Fifo&) = delete;
	Fifo &operator=(const Fifo&) = delete;

	~Fifo() {
		if (fd != -1){
			close_channel();
		}
		if(perms.owner){
			unlink_channel();
		}
	}

	std::expected<int, std::error_code> create_channel(const std::string& channel_name){
		if (linked_channel)
			return std::unexpected(std::make_error_code(std::errc::operation_not_permitted));
		int result = mkfifo(channel_name.c_str(), 0600);
		if (result == -1){
			return std::unexpected(std::error_code(errno, std::generic_category()));
		}
		id = channel_name;
		linked_channel = true;
		return result;
	}

	std::expected<int, std::error_code> open_channel(const std::string& channel_name, const bool nonblocking = false){
		if (fd != -1)
			return std::unexpected(std::make_error_code(std::errc::operation_not_permitted));
		int flags;
		if (perms.write)
			flags = O_WRONLY;
		else if (perms.read)
			flags = O_RDONLY;
		else
			return std::unexpected(std::make_error_code(std::errc::invalid_argument));
		if (nonblocking)
			flags |= O_NONBLOCK;

		fd = open(channel_name.c_str(), flags);

		if (fd == -1){
			return std::unexpected(std::error_code{errno, std::generic_category()});
		}
		return fd;
	}

	std:: expected<void, std::error_code> close_channel(){
		int const& res = close(fd);
		if (res == -1){
			return std::unexpected(std::error_code{errno, std::generic_category()});
		}
		fd = -1;
		return {};
	}

	std::expected<void, std::error_code> unlink_channel(){
		if (!perms.owner)
			return std::unexpected(std::make_error_code(std::errc::operation_not_permitted));
		if (!linked_channel)
			return std::unexpected(std::make_error_code(std::errc::no_such_file_or_directory));
		int const& result = unlink(id.c_str());
		if (result == -1){
			return std::unexpected(std::error_code{errno, std::generic_category()});
		}
		linked_channel = false;
		return {};
	}

	std::expected<void, WriteError> write_to_channel(std::string_view input){
		if (!perms.write){
			return std::unexpected(WriteError{
				.code = (std::make_error_code(std::errc::operation_not_permitted)),
				.bytes_written = 0
			});
		}
		ssize_t total_read = 0;
		ssize_t input_lenght = static_cast<ssize_t>(input.size());
		while(total_read != input_lenght){
			auto const& res = write(fd, input.data() + total_read, input.size() - static_cast<size_t>(total_read));
			if (res == -1)
				return std::unexpected(WriteError{
				.code = (std::error_code(errno, std::generic_category())),
				.bytes_written = static_cast<size_t>(total_read)
			});
			total_read += res;
			if (total_read >= input_lenght)
				return {};
		}
		return {};
	}

	std::expected<std::size_t, std::error_code> read_from_channel(std::span<std::byte> buffer){
		if (!perms.read){
			return std::unexpected(std::make_error_code(std::errc::operation_not_permitted));
		}
		auto const& res = read(fd, buffer.data(), buffer.size());
		if (res == -1){
			return std::unexpected(std::error_code{errno, std::generic_category()});
		}
		return res;
	}

	auto set_blocking() -> std::expected<void,std::error_code>{
	    if (fd == -1)
			return std::unexpected(std::make_error_code(std::errc::bad_file_descriptor));
		int flags = fcntl(fd, F_GETFL);
		if (flags == -1)
		    return std::unexpected(std::error_code{errno, std::generic_category()});
		flags &= ~O_NONBLOCK;
		if (fcntl(fd, F_SETFL, flags) == -1) {return std::unexpected(std::error_code{errno, std::generic_category()});}
		return {};
	}

	auto write_with_timeout(std::string_view input, std::chrono::milliseconds timeout) -> std::expected<void, WriteError>{
	    auto deadline = std::chrono::steady_clock::now() + timeout;
		if (!perms.write){
			return std::unexpected(WriteError{
				.code = (std::make_error_code(std::errc::operation_not_permitted)),
				.bytes_written = 0
			});
		}
		if (fd == -1){
          return std::unexpected(WriteError{
              .code = (std::make_error_code(std::errc::bad_file_descriptor)),
              .bytes_written = 0
            });
		}
		struct pollfd fds{
            .fd = fd,
            .events = POLLOUT,
            .revents = 0,
        };
		
		ssize_t total_write = 0;
		ssize_t input_lenght = static_cast<ssize_t>(input.size());
		if (input_lenght == 0)
		    return {};
		while(total_write != input_lenght){
			auto const& res = write(fd, input.data() + total_write, input.size() - static_cast<size_t>(total_write));
			if (res == -1){
			    auto err = errno;
				if (err == EINTR)
				    continue;
				else if (err == EAGAIN){
				    auto time_left = deadline - std::chrono::steady_clock::now();
					if (time_left.count() <= 0){
                	    return std::unexpected(WriteError{
                            .code = std::make_error_code(std::errc::timed_out),
                            .bytes_written = static_cast<size_t>(total_write)
                        });
					}
					else{
					    const auto time_left_ms = std::chrono::ceil<std::chrono::milliseconds>(time_left);
					    const auto time2wait = std::min(time_left_ms, poll_slice);
					    if (poll(&fds, 1, static_cast<int>(time2wait.count())) == -1 && errno != EINTR)
							return std::unexpected(WriteError{
                			    .code = (std::error_code(errno, std::generic_category())),
                    			.bytes_written = static_cast<size_t>(total_write)
                			});
						continue;
					}
				}
    			return std::unexpected(WriteError{
    			.code = (std::error_code(err, std::generic_category())),
    			.bytes_written = static_cast<size_t>(total_write)
    			});
			}
			total_write += res;
			if (total_write >= input_lenght)
				return {};
		}
		return {};
	}
};
