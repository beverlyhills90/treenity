module;
#include <cerrno>
#include <sys/stat.h>
#include <sys/file.h>
#include <unistd.h>
#include <fcntl.h>
#include <poll.h>

export module request_sender;
import std;
import fifo;

struct FdGuard {
    int fd = -1;
    ~FdGuard() { if (fd != -1) close(fd); }
};

export std::string lock_path_for(std::string_view main_fifo){
	return std::format("{}.lock",main_fifo);
}

export std::expected<void, std::error_code>
send_request(const std::string& main_fifo, std::span<const std::byte> frame, std::chrono::milliseconds timeout){
	auto path = lock_path_for(main_fifo);
	auto deadline = std::chrono::steady_clock::now() + timeout;
	FdGuard guard{};
	guard.fd = open(path.c_str(), O_RDWR);
	if(guard.fd == -1){
		return std::unexpected(std::error_code{errno, std::generic_category()});
	}
	
    while (flock(guard.fd, LOCK_EX | LOCK_NB) == -1) {
        if (errno != EWOULDBLOCK && errno != EINTR)
            return std::unexpected(std::error_code{errno, std::generic_category()});
        if (std::chrono::steady_clock::now() >= deadline)
            return std::unexpected(std::make_error_code(std::errc::timed_out));
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }

	Fifo fifo{{.write = true}};
	if (const auto opened = fifo.open_channel(main_fifo, true); !opened) return std::unexpected(opened.error());
	std::chrono::milliseconds time_left = std::chrono::ceil<std::chrono::milliseconds>(deadline - std::chrono::steady_clock::now());
	if (time_left <= std::chrono::milliseconds{0}) return std::unexpected(std::make_error_code(std::errc::timed_out));
	std::string_view sv{reinterpret_cast<const char*>(frame.data()), frame.size()};
	if (const auto written = fifo.write_with_timeout(sv, time_left); !written) return std::unexpected(written.error().code);
	return {};
}
