#include <gtest/gtest.h>
#include <cerrno>
#include <fcntl.h>
#include <stdlib.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>
import std;
import request_sender;


namespace {

using namespace std::chrono_literals;

std::vector<std::byte> make_frame(std::uint8_t type, std::size_t payload_size, std::uint8_t fill){
	std::vector<std::byte> frame;
	frame.push_back(std::byte{type});
	const auto len = static_cast<std::uint32_t>(payload_size);
	for (int i = 0; i < 4; ++i)
		frame.push_back(std::byte{static_cast<std::uint8_t>(len >> (8 * i))});
	frame.insert(frame.end(), payload_size, std::byte{fill});
	return frame;
}

std::error_code errno_code(){
	return {errno, std::generic_category()};
}

// A file descriptor that closes itself.
struct Fd{
	int fd = -1;
	Fd() = default;
	explicit Fd(int value) : fd(value) {}
	Fd(const Fd&) = delete;
	Fd& operator=(const Fd&) = delete;
	~Fd(){ if (fd != -1) close(fd); }
};

class RequestSenderTest : public testing::Test{
protected:
	std::filesystem::path directory;
	std::string main_fifo;
	std::string lock_file;

	void SetUp() override{
		std::error_code error;
		const auto root = std::filesystem::temp_directory_path(error);
		ASSERT_FALSE(error) << error.message();
		std::string pattern = (root / "treenity-request-sender-XXXXXX").string();
		const auto created = mkdtemp(pattern.data());
		ASSERT_NE(created, nullptr) << errno_code().message();
		directory = created;
		main_fifo = (directory / "server").string();
		lock_file = main_fifo + ".lock";
		ASSERT_EQ(mkfifo(main_fifo.c_str(), 0600), 0) << errno_code().message();
	}

	void TearDown() override{
		std::error_code error;
		std::filesystem::remove_all(directory, error);
		EXPECT_FALSE(error) << error.message();
	}

	// What the server does at start (the server half of TODO 1).
	void create_lock_file(){
		const int fd = open(lock_file.c_str(), O_CREAT | O_WRONLY, 0600);
		ASSERT_NE(fd, -1) << errno_code().message();
		close(fd);
	}

	// The server end of the main FIFO.
	int open_server_reader(){
		const int fd = open(main_fifo.c_str(), O_RDONLY | O_NONBLOCK);
		EXPECT_NE(fd, -1) << errno_code().message();
		return fd;
	}

	// Reads until `expected` bytes arrived or the deadline passed.
	static std::vector<std::byte> read_bytes(int fd, std::size_t expected,
	                                         std::chrono::milliseconds limit = 3000ms){
		std::vector<std::byte> out;
		std::array<std::byte, 4096> buffer{};
		const auto deadline = std::chrono::steady_clock::now() + limit;
		while (out.size() < expected && std::chrono::steady_clock::now() < deadline){
			const auto n = read(fd, buffer.data(), buffer.size());
			if (n > 0){
				out.insert(out.end(), buffer.begin(), buffer.begin() + n);
				continue;
			}
			std::this_thread::sleep_for(1ms);
		}
		return out;
	}

	// Bytes waiting in the FIFO right now (nonblocking reader required).
	static std::size_t drain(int fd){
		std::size_t total = 0;
		std::array<std::byte, 4096> buffer{};
		while (true){
			const auto n = read(fd, buffer.data(), buffer.size());
			if (n <= 0)
				return total;
			total += static_cast<std::size_t>(n);
		}
	}

	// True if nobody holds the lock: we can take it without waiting.
	bool lock_is_free(){
		Fd fd{open(lock_file.c_str(), O_RDWR)};
		EXPECT_NE(fd.fd, -1) << errno_code().message();
		if (flock(fd.fd, LOCK_EX | LOCK_NB) == 0){
			flock(fd.fd, LOCK_UN);
			return true;
		}
		return false;
	}
};

}

TEST(RequestSender, LockPathIsMainFifoPlusLock){
	EXPECT_EQ(lock_path_for("/tmp/treenity.server.42"), "/tmp/treenity.server.42.lock");
}

TEST_F(RequestSenderTest, SendsWholeFrame){
	create_lock_file();
	Fd reader{open_server_reader()};
	const auto frame = make_frame(16, 20, 'a');

	const auto sent = send_request(main_fifo, frame, 1000ms);
	ASSERT_TRUE(sent.has_value()) << sent.error().message();
	EXPECT_EQ(read_bytes(reader.fd, frame.size()), frame);
}

TEST_F(RequestSenderTest, SendsFrameLargerThanPipeBuf){
	create_lock_file();
	Fd reader{open_server_reader()};
	// Bigger than PIPE_BUF on both macOS (512) and Linux (4096), and than the
	// FIFO capacity: the frame only fits if the server reads while it is written.
	const auto frame = make_frame(19, 200'000, 'b');

	std::vector<std::byte> received;
	std::jthread server([&]{ received = read_bytes(reader.fd, frame.size()); });
	const auto sent = send_request(main_fifo, frame, 3000ms);
	server.join();
	ASSERT_TRUE(sent.has_value()) << sent.error().message();
	EXPECT_EQ(received, frame);
}

TEST_F(RequestSenderTest, ConcurrentSendersDoNotInterleave){
	create_lock_file();
	Fd reader{open_server_reader()};
	constexpr int senders = 8;
	constexpr int frames_each = 20;
	constexpr std::size_t payload = 9000;   // > PIPE_BUF everywhere: not atomic without the lock
	const std::size_t frame_size = 5 + payload;
	const std::size_t total = senders * frames_each * frame_size;

	std::vector<std::byte> received;
	std::jthread server([&]{ received = read_bytes(reader.fd, total, 10'000ms); });
	std::atomic<int> failures{0};
	{
		std::vector<std::jthread> clients;
		for (int s = 0; s < senders; ++s){
			clients.emplace_back([&, s]{
				const auto frame = make_frame(19, payload, static_cast<std::uint8_t>('A' + s));
				for (int i = 0; i < frames_each; ++i){
					if (!send_request(main_fifo, frame, 5000ms))
						++failures;
				}
			});
		}
	}
	server.join();
	ASSERT_EQ(failures.load(), 0);
	ASSERT_EQ(received.size(), total);

	// Every frame must be one sender's frame, byte for byte.
	std::map<std::uint8_t, int> per_sender;
	for (std::size_t pos = 0; pos < received.size(); pos += frame_size){
		const auto fill = static_cast<std::uint8_t>(received[pos + 5]);
		const auto expected = make_frame(19, payload, fill);
		ASSERT_TRUE(std::equal(expected.begin(), expected.end(), received.begin() + static_cast<std::ptrdiff_t>(pos)))
			<< "frame at byte " << pos << " is mixed with another sender's bytes";
		++per_sender[fill];
	}
	EXPECT_EQ(per_sender.size(), static_cast<std::size_t>(senders));
	for (const auto& [fill, count] : per_sender)
		EXPECT_EQ(count, frames_each) << "sender " << static_cast<char>(fill);
}

TEST_F(RequestSenderTest, WaitsWhileAnotherClientHoldsTheLock){
	create_lock_file();
	Fd reader{open_server_reader()};
	Fd other{open(lock_file.c_str(), O_RDWR)};
	ASSERT_NE(other.fd, -1);
	ASSERT_EQ(flock(other.fd, LOCK_EX), 0);   // another client is writing its frame

	const auto frame = make_frame(16, 20, 'c');
	auto sending = std::async(std::launch::async, [&]{ return send_request(main_fifo, frame, 3000ms); });
	EXPECT_EQ(sending.wait_for(150ms), std::future_status::timeout) << "sent without waiting for the lock";
	EXPECT_EQ(drain(reader.fd), 0u) << "wrote to the FIFO without the lock";

	ASSERT_EQ(flock(other.fd, LOCK_UN), 0);
	const auto sent = sending.get();
	ASSERT_TRUE(sent.has_value()) << sent.error().message();
	EXPECT_EQ(read_bytes(reader.fd, frame.size()), frame);
}

TEST_F(RequestSenderTest, TimesOutWhenTheLockIsNeverReleased){
	create_lock_file();
	Fd reader{open_server_reader()};
	Fd other{open(lock_file.c_str(), O_RDWR)};
	ASSERT_NE(other.fd, -1);
	ASSERT_EQ(flock(other.fd, LOCK_EX), 0);

	const auto started = std::chrono::steady_clock::now();
	const auto sent = send_request(main_fifo, make_frame(16, 20, 'd'), 200ms);
	const auto took = std::chrono::steady_clock::now() - started;
	ASSERT_FALSE(sent.has_value());
	EXPECT_EQ(sent.error(), std::make_error_code(std::errc::timed_out));
	EXPECT_GE(took, 150ms);
	EXPECT_LT(took, 1000ms);
	EXPECT_EQ(drain(reader.fd), 0u);
}

TEST_F(RequestSenderTest, MissingLockFileIsAnErrorAndIsNotCreated){
	Fd reader{open_server_reader()};

	const auto sent = send_request(main_fifo, make_frame(16, 20, 'e'), 500ms);
	ASSERT_FALSE(sent.has_value());
	EXPECT_EQ(sent.error(), std::make_error_code(std::errc::no_such_file_or_directory));
	EXPECT_FALSE(std::filesystem::exists(lock_file));
	EXPECT_EQ(drain(reader.fd), 0u);
}

TEST_F(RequestSenderTest, NoServerReadingIsAnErrorNotAHang){
	create_lock_file();   // the server died: its files are still there, nobody reads

	const auto started = std::chrono::steady_clock::now();
	const auto sent = send_request(main_fifo, make_frame(16, 20, 'f'), 2000ms);
	ASSERT_FALSE(sent.has_value());
	EXPECT_EQ(sent.error(), std::make_error_code(std::errc::no_such_device_or_address));
	EXPECT_LT(std::chrono::steady_clock::now() - started, 1000ms);
}

TEST_F(RequestSenderTest, MissingMainFifoIsAnError){
	create_lock_file();
	ASSERT_EQ(unlink(main_fifo.c_str()), 0);

	const auto sent = send_request(main_fifo, make_frame(16, 20, 'g'), 500ms);
	ASSERT_FALSE(sent.has_value());
	EXPECT_EQ(sent.error(), std::make_error_code(std::errc::no_such_file_or_directory));
}

TEST_F(RequestSenderTest, FullFifoTimesOut){
	create_lock_file();
	Fd reader{open_server_reader()};   // the server is stuck: open, never reads
	const auto frame = make_frame(19, 200'000, 'h');   // more than the FIFO holds

	const auto started = std::chrono::steady_clock::now();
	const auto sent = send_request(main_fifo, frame, 300ms);
	const auto took = std::chrono::steady_clock::now() - started;
	ASSERT_FALSE(sent.has_value());
	EXPECT_EQ(sent.error(), std::make_error_code(std::errc::timed_out));
	EXPECT_LT(took, 1500ms);
}

TEST_F(RequestSenderTest, ReleasesTheLockAfterSuccess){
	create_lock_file();
	Fd reader{open_server_reader()};
	ASSERT_TRUE(send_request(main_fifo, make_frame(16, 20, 'i'), 1000ms).has_value());
	EXPECT_TRUE(lock_is_free());
}

TEST_F(RequestSenderTest, ReleasesTheLockAfterNoReaderError){
	create_lock_file();
	ASSERT_FALSE(send_request(main_fifo, make_frame(16, 20, 'j'), 500ms).has_value());
	EXPECT_TRUE(lock_is_free());
}

TEST_F(RequestSenderTest, ReleasesTheLockAfterTimeout){
	create_lock_file();
	Fd reader{open_server_reader()};
	ASSERT_FALSE(send_request(main_fifo, make_frame(19, 200'000, 'k'), 200ms).has_value());
	EXPECT_TRUE(lock_is_free());
}

TEST_F(RequestSenderTest, DoesNotLeakDescriptors){
	create_lock_file();
	Fd reader{open_server_reader()};
	const auto frame = make_frame(16, 20, 'l');
	// The lowest free descriptor number must be the same before and after.
	Fd probe_before{open("/dev/null", O_RDONLY)};
	const int before = probe_before.fd;
	{ Fd release{probe_before.fd}; probe_before.fd = -1; }
	for (int i = 0; i < 50; ++i){
		ASSERT_TRUE(send_request(main_fifo, frame, 1000ms).has_value());
		drain(reader.fd);
	}
	ASSERT_FALSE(send_request(main_fifo + ".missing", frame, 200ms).has_value());
	Fd probe_after{open("/dev/null", O_RDONLY)};
	EXPECT_EQ(probe_after.fd, before);
}
