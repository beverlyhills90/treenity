#include <gtest/gtest.h>
#include <cerrno>
#include <fcntl.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>
import std;
import reply_fifo;

// TODO 1.3: the client's receive FIFO (module reply_fifo, src/client/reply_fifo.ixx).
// PROTOCOL.md:322-335:
//   - the client creates its receive FIFO (0600) and opens the read side
//     without waiting for a server writer, then sends the request;
//   - an empty read before the server has opened the FIFO is not a disconnect;
//   - once the exchange started, EOF in the middle of a frame is an IPC error;
//   - the client unlinks only its own FIFO.
// Frames: [type:u8][len:u32 little-endian][payload:len]; reads have no frame
// boundaries (PROTOCOL.md:339-344), and a frame can be larger than PIPE_BUF.
//
// API under test:
//   class ReplyFifo {                                    // not copyable
//       std::expected<void, std::error_code> open(const std::string& path);
//       const std::string& path() const;                 // empty until open() succeeded
//       std::expected<std::vector<std::byte>, std::error_code>
//           read_frame(std::chrono::milliseconds timeout);   // one whole frame
//       ~ReplyFifo();                                    // closes, removes only its own FIFO
//   };
// Errors: existing path -> file_exists (left alone), missing directory ->
// no_such_file_or_directory, nothing before the deadline -> timed_out,
// writer closed mid-frame -> connection_reset.

using namespace std::chrono_literals;

namespace {

std::error_code errno_code(){
	return {errno, std::generic_category()};
}

std::vector<std::byte> frame(std::uint8_t type, std::string_view payload){
	std::vector<std::byte> out;
	out.push_back(std::byte{type});
	const auto len = static_cast<std::uint32_t>(payload.size());
	for (int i = 0; i < 4; ++i)
		out.push_back(std::byte{static_cast<std::uint8_t>(len >> (8 * i))});
	for (const char c : payload)
		out.push_back(static_cast<std::byte>(c));
	return out;
}

std::vector<std::byte> concat(std::vector<std::byte> a, const std::vector<std::byte>& b){
	a.insert(a.end(), b.begin(), b.end());
	return a;
}

// Writes `bytes` to the FIFO with blocking writes, retrying short writes.
void write_all(int fd, std::span<const std::byte> bytes){
	std::size_t done = 0;
	while (done < bytes.size()){
		const auto n = ::write(fd, bytes.data() + done, bytes.size() - done);
		if (n == -1){
			if (errno == EINTR) continue;
			ADD_FAILURE() << "write: " << errno_code().message();
			return;
		}
		done += static_cast<std::size_t>(n);
	}
}

int open_writer(const std::string& path){
	const int fd = ::open(path.c_str(), O_WRONLY);
	EXPECT_NE(fd, -1) << "open for writing: " << errno_code().message();
	return fd;
}

class ReplyFifoTest : public testing::Test{
protected:
	std::filesystem::path directory;
	std::string path;

	void SetUp() override{
		std::error_code error;
		const auto root = std::filesystem::temp_directory_path(error);
		ASSERT_FALSE(error) << error.message();
		std::string pattern = (root / "treenity-reply-fifo-XXXXXX").string();
		const auto created = mkdtemp(pattern.data());
		ASSERT_NE(created, nullptr) << errno_code().message();
		directory = created;
		path = (directory / "server.reply.1").string();
	}

	void TearDown() override{
		std::error_code error;
		std::filesystem::remove_all(directory, error);
		EXPECT_FALSE(error) << error.message();
	}

	static std::string read_file(const std::string& p){
		std::ifstream in{p};
		return {std::istreambuf_iterator<char>{in}, std::istreambuf_iterator<char>{}};
	}
};

}

// --- creating and removing ---

TEST_F(ReplyFifoTest, PathIsEmptyBeforeOpen){
	ReplyFifo reply;
	EXPECT_TRUE(reply.path().empty());
}

TEST_F(ReplyFifoTest, OpenCreatesFifoWithOwnerOnlyPermissions){
	const auto old_mask = umask(0);
	ReplyFifo reply;
	const auto opened = reply.open(path);
	umask(old_mask);
	ASSERT_TRUE(opened.has_value()) << opened.error().message();
	EXPECT_EQ(reply.path(), path);

	struct stat st{};
	ASSERT_EQ(lstat(path.c_str(), &st), 0) << errno_code().message();
	EXPECT_TRUE(S_ISFIFO(st.st_mode));
	EXPECT_EQ(st.st_mode & 0777, 0600u);
}

TEST_F(ReplyFifoTest, OpenDoesNotWaitForAWriter){
	// nobody opens the FIFO for writing: a blocking open(O_RDONLY) would hang here
	ReplyFifo reply;
	const auto start = std::chrono::steady_clock::now();
	const auto opened = reply.open(path);
	ASSERT_TRUE(opened.has_value()) << opened.error().message();
	EXPECT_LT(std::chrono::steady_clock::now() - start, 1s);
}

TEST_F(ReplyFifoTest, ReadSideIsOpenAfterOpen){
	// the server opens its writer with O_NONBLOCK; that only works when a reader exists
	ReplyFifo reply;
	ASSERT_TRUE(reply.open(path).has_value());
	const int fd = ::open(path.c_str(), O_WRONLY | O_NONBLOCK);
	EXPECT_NE(fd, -1) << "no reader: " << errno_code().message();
	if (fd != -1) ::close(fd);
}

TEST_F(ReplyFifoTest, RemovedOnDestruction){
	{
		ReplyFifo reply;
		ASSERT_TRUE(reply.open(path).has_value());
		ASSERT_TRUE(std::filesystem::exists(path));
	}
	EXPECT_FALSE(std::filesystem::exists(path));
}

TEST_F(ReplyFifoTest, ExistingFileIsAnErrorAndIsKept){
	std::ofstream{path} << "not ours";
	{
		ReplyFifo reply;
		const auto opened = reply.open(path);
		ASSERT_FALSE(opened.has_value());
		EXPECT_EQ(opened.error(), std::make_error_code(std::errc::file_exists));
		EXPECT_TRUE(reply.path().empty());
	}
	ASSERT_TRUE(std::filesystem::exists(path));
	EXPECT_EQ(read_file(path), "not ours");
}

TEST_F(ReplyFifoTest, ExistingFifoIsAnErrorAndIsKept){
	// e.g. another client's FIFO with the same name
	ASSERT_EQ(mkfifo(path.c_str(), 0600), 0) << errno_code().message();
	{
		ReplyFifo reply;
		const auto opened = reply.open(path);
		ASSERT_FALSE(opened.has_value());
		EXPECT_EQ(opened.error(), std::make_error_code(std::errc::file_exists));
	}
	EXPECT_TRUE(std::filesystem::is_fifo(path));
}

TEST_F(ReplyFifoTest, MissingDirectoryIsAnError){
	ReplyFifo reply;
	const auto opened = reply.open((directory / "missing" / "reply").string());
	ASSERT_FALSE(opened.has_value());
	EXPECT_EQ(opened.error(), std::make_error_code(std::errc::no_such_file_or_directory));
	EXPECT_TRUE(reply.path().empty());
}

TEST_F(ReplyFifoTest, NothingIsRemovedWithoutOpen){
	std::ofstream{path} << "keep";
	{
		ReplyFifo reply;
	}
	EXPECT_TRUE(std::filesystem::exists(path));
}

TEST_F(ReplyFifoTest, SecondOpenIsAnErrorAndKeepsTheFirstFifo){
	const auto other = (directory / "other").string();
	{
		ReplyFifo reply;
		ASSERT_TRUE(reply.open(path).has_value());
		EXPECT_FALSE(reply.open(other).has_value());
		EXPECT_FALSE(std::filesystem::exists(other));
		EXPECT_EQ(reply.path(), path);
		EXPECT_TRUE(std::filesystem::is_fifo(path));
	}
	EXPECT_FALSE(std::filesystem::exists(path));
}

TEST_F(ReplyFifoTest, AlreadyRemovedFifoIsNotAnErrorOnDestruction){
	{
		ReplyFifo reply;
		ASSERT_TRUE(reply.open(path).has_value());
		ASSERT_EQ(unlink(path.c_str()), 0);
	}
	EXPECT_FALSE(std::filesystem::exists(path));
}

TEST_F(ReplyFifoTest, DoesNotLeakDescriptors){
	const int before = ::open("/dev/null", O_RDONLY);
	ASSERT_NE(before, -1);
	::close(before);
	for (int i = 0; i < 50; ++i){
		ReplyFifo reply;
		ASSERT_TRUE(reply.open(path).has_value());
	}
	const int after = ::open("/dev/null", O_RDONLY);
	EXPECT_EQ(after, before);
	::close(after);
}

// --- reading a frame ---

TEST_F(ReplyFifoTest, ReadBeforeOpenIsAnError){
	ReplyFifo reply;
	EXPECT_FALSE(reply.read_frame(100ms).has_value());
}

TEST_F(ReplyFifoTest, ReadsOneFrame){
	ReplyFifo reply;
	ASSERT_TRUE(reply.open(path).has_value());
	const auto sent = frame(32, std::string{"\x10\x00", 2} + std::string{"\x00\x00\x00\x00", 4});

	std::jthread server{[&]{
		const int fd = open_writer(path);
		write_all(fd, sent);
		::close(fd);
	}};
	const auto got = reply.read_frame(2s);
	ASSERT_TRUE(got.has_value()) << got.error().message();
	EXPECT_EQ(*got, sent);
}

TEST_F(ReplyFifoTest, FrameWithEmptyPayload){
	ReplyFifo reply;
	ASSERT_TRUE(reply.open(path).has_value());
	const auto sent = frame(8, "");

	std::jthread server{[&]{
		const int fd = open_writer(path);
		write_all(fd, sent);
		::close(fd);
	}};
	const auto got = reply.read_frame(2s);
	ASSERT_TRUE(got.has_value()) << got.error().message();
	EXPECT_EQ(*got, sent);
}

TEST_F(ReplyFifoTest, WaitsForAWriterThatComesLater){
	// the server opens the FIFO only after it has read the request:
	// the empty reads before that are not a disconnect
	ReplyFifo reply;
	ASSERT_TRUE(reply.open(path).has_value());
	const auto sent = frame(32, "late");

	std::jthread server{[&]{
		std::this_thread::sleep_for(300ms);
		const int fd = open_writer(path);
		write_all(fd, sent);
		::close(fd);
	}};
	const auto got = reply.read_frame(3s);
	ASSERT_TRUE(got.has_value()) << got.error().message();
	EXPECT_EQ(*got, sent);
}

TEST_F(ReplyFifoTest, FrameArrivingInPieces){
	ReplyFifo reply;
	ASSERT_TRUE(reply.open(path).has_value());
	const auto sent = frame(32, "pieces of a frame");

	std::jthread server{[&]{
		const int fd = open_writer(path);
		const std::span<const std::byte> all{sent};
		write_all(fd, all.first(2));               // inside the header
		std::this_thread::sleep_for(100ms);
		write_all(fd, all.subspan(2, 5));          // rest of the header + 2 payload bytes
		std::this_thread::sleep_for(100ms);
		write_all(fd, all.subspan(7));
		::close(fd);
	}};
	const auto got = reply.read_frame(3s);
	ASSERT_TRUE(got.has_value()) << got.error().message();
	EXPECT_EQ(*got, sent);
}

TEST_F(ReplyFifoTest, FrameLargerThanPipeBuffer){
	// more than PIPE_BUF and more than the pipe's capacity: the writer blocks
	// until the reader drains it
	ReplyFifo reply;
	ASSERT_TRUE(reply.open(path).has_value());
	std::string payload(200 * 1024, '\0');
	for (std::size_t i = 0; i < payload.size(); ++i)
		payload[i] = static_cast<char>(i * 31 % 251);
	const auto sent = frame(32, payload);

	std::jthread server{[&]{
		const int fd = open_writer(path);
		write_all(fd, sent);
		::close(fd);
	}};
	const auto got = reply.read_frame(5s);
	ASSERT_TRUE(got.has_value()) << got.error().message();
	ASSERT_EQ(got->size(), sent.size());
	EXPECT_TRUE(*got == sent);
}

TEST_F(ReplyFifoTest, TwoFramesInOneWriteAreReturnedOneByOne){
	// a subscriber gets RESPONSE and the first MSG back to back
	ReplyFifo reply;
	ASSERT_TRUE(reply.open(path).has_value());
	const auto first = frame(32, "response");
	const auto second = frame(1, "message");

	std::jthread server{[&]{
		const int fd = open_writer(path);
		write_all(fd, concat(first, second));
		std::this_thread::sleep_for(200ms);   // keep the writer until both are read
		::close(fd);
	}};
	const auto a = reply.read_frame(2s);
	ASSERT_TRUE(a.has_value()) << a.error().message();
	EXPECT_EQ(*a, first);
	const auto b = reply.read_frame(2s);
	ASSERT_TRUE(b.has_value()) << b.error().message();
	EXPECT_EQ(*b, second);
}

TEST_F(ReplyFifoTest, SecondFrameIsReadFromLeftoverAfterWriterClosed){
	// both frames were already received: the writer having closed since
	// does not matter for the bytes that are buffered
	ReplyFifo reply;
	ASSERT_TRUE(reply.open(path).has_value());
	const auto first = frame(32, "response");
	const auto second = frame(8, "");
	{
		std::jthread server{[&]{
			const int fd = open_writer(path);
			write_all(fd, concat(first, second));
			::close(fd);
		}};
	}
	const auto a = reply.read_frame(2s);
	ASSERT_TRUE(a.has_value()) << a.error().message();
	EXPECT_EQ(*a, first);
	const auto b = reply.read_frame(2s);
	ASSERT_TRUE(b.has_value()) << b.error().message();
	EXPECT_EQ(*b, second);
}

TEST_F(ReplyFifoTest, FramesFromTwoWritesAreReturnedOneByOne){
	ReplyFifo reply;
	ASSERT_TRUE(reply.open(path).has_value());
	const auto first = frame(32, "response");
	const auto second = frame(1, "message");

	std::jthread server{[&]{
		const int fd = open_writer(path);
		write_all(fd, first);
		std::this_thread::sleep_for(150ms);
		write_all(fd, second);
		std::this_thread::sleep_for(150ms);
		::close(fd);
	}};
	const auto a = reply.read_frame(2s);
	ASSERT_TRUE(a.has_value()) << a.error().message();
	EXPECT_EQ(*a, first);
	const auto b = reply.read_frame(2s);
	ASSERT_TRUE(b.has_value()) << b.error().message();
	EXPECT_EQ(*b, second);
}

// --- timeouts and broken exchanges ---

TEST_F(ReplyFifoTest, NoWriterTimesOut){
	ReplyFifo reply;
	ASSERT_TRUE(reply.open(path).has_value());
	const auto start = std::chrono::steady_clock::now();
	const auto got = reply.read_frame(200ms);
	const auto took = std::chrono::steady_clock::now() - start;
	ASSERT_FALSE(got.has_value());
	EXPECT_EQ(got.error(), std::make_error_code(std::errc::timed_out));
	EXPECT_GE(took, 180ms) << "gave up before the deadline";
	EXPECT_LT(took, 2s) << "the deadline is not respected";
}

TEST_F(ReplyFifoTest, SilentWriterTimesOut){
	ReplyFifo reply;
	ASSERT_TRUE(reply.open(path).has_value());
	std::atomic<bool> done{false};
	std::jthread server{[&]{
		const int fd = open_writer(path);
		while (!done.load()) std::this_thread::sleep_for(10ms);
		::close(fd);
	}};
	const auto start = std::chrono::steady_clock::now();
	const auto got = reply.read_frame(200ms);
	const auto took = std::chrono::steady_clock::now() - start;
	done.store(true);
	ASSERT_FALSE(got.has_value());
	EXPECT_EQ(got.error(), std::make_error_code(std::errc::timed_out));
	EXPECT_LT(took, 2s);
}

TEST_F(ReplyFifoTest, DeadlineCoversTheWholeFrame){
	// a writer dripping one byte every 50 ms must not extend the deadline
	ReplyFifo reply;
	ASSERT_TRUE(reply.open(path).has_value());
	const auto sent = frame(32, std::string(40, 'x'));
	std::atomic<bool> done{false};
	std::jthread server{[&]{
		const int fd = open_writer(path);
		for (std::size_t i = 0; i < sent.size() && !done.load(); ++i){
			write_all(fd, std::span{sent}.subspan(i, 1));
			std::this_thread::sleep_for(50ms);
		}
		::close(fd);
	}};
	const auto start = std::chrono::steady_clock::now();
	const auto got = reply.read_frame(300ms);
	const auto took = std::chrono::steady_clock::now() - start;
	done.store(true);
	ASSERT_FALSE(got.has_value());
	EXPECT_EQ(got.error(), std::make_error_code(std::errc::timed_out));
	EXPECT_LT(took, 1s);
}

TEST_F(ReplyFifoTest, WriterClosedInThePayloadIsConnectionReset){
	ReplyFifo reply;
	ASSERT_TRUE(reply.open(path).has_value());
	const auto sent = frame(32, "truncated response");
	std::jthread server{[&]{
		const int fd = open_writer(path);
		write_all(fd, std::span{sent}.first(9));
		::close(fd);
	}};
	const auto start = std::chrono::steady_clock::now();
	const auto got = reply.read_frame(3s);
	const auto took = std::chrono::steady_clock::now() - start;
	ASSERT_FALSE(got.has_value());
	EXPECT_EQ(got.error(), std::make_error_code(std::errc::connection_reset));
	EXPECT_LT(took, 2s) << "a closed writer must be noticed, not waited out";
}

TEST_F(ReplyFifoTest, WriterClosedInTheHeaderIsConnectionReset){
	ReplyFifo reply;
	ASSERT_TRUE(reply.open(path).has_value());
	const auto sent = frame(32, "x");
	std::jthread server{[&]{
		const int fd = open_writer(path);
		write_all(fd, std::span{sent}.first(3));
		::close(fd);
	}};
	const auto start = std::chrono::steady_clock::now();
	const auto got = reply.read_frame(3s);
	const auto took = std::chrono::steady_clock::now() - start;
	ASSERT_FALSE(got.has_value());
	EXPECT_EQ(got.error(), std::make_error_code(std::errc::connection_reset));
	EXPECT_LT(took, 2s);
}

TEST_F(ReplyFifoTest, WriterClosedAfterTheFirstFrameOfTwoIsConnectionReset){
	ReplyFifo reply;
	ASSERT_TRUE(reply.open(path).has_value());
	const auto first = frame(32, "response");
	const auto second = frame(1, "message cut short");
	std::jthread server{[&]{
		const int fd = open_writer(path);
		write_all(fd, concat(first, std::vector<std::byte>(second.begin(), second.begin() + 8)));
		::close(fd);
	}};
	const auto a = reply.read_frame(2s);
	ASSERT_TRUE(a.has_value()) << a.error().message();
	EXPECT_EQ(*a, first);
	const auto b = reply.read_frame(3s);
	ASSERT_FALSE(b.has_value());
	EXPECT_EQ(b.error(), std::make_error_code(std::errc::connection_reset));
}
