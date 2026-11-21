#include <gtest/gtest.h>
#include <cerrno>
#include <stdlib.h>

import std;
import fifo;
import subscriber_sender;
import protocol;
import logger;


class FIFO : public testing::Test {
protected:
        std::filesystem::path directory;
        std::string path;

        void SetUp() override {
                std::error_code error;
                const auto temporary_root = std::filesystem::temp_directory_path(error);
                ASSERT_FALSE(error) << error.message();

                std::string pattern = (temporary_root / "treenity-fifo-tests-XXXXXX").string();
                const char* created_directory = mkdtemp(pattern.data());
                ASSERT_NE(created_directory, nullptr)
                        << std::error_code(errno, std::generic_category()).message();

                directory = created_directory;
                path = (directory / "channel").string();
        }

        void TearDown() override {
                if (!directory.empty()) {
                        std::error_code error;
                        std::filesystem::remove_all(directory, error);
                        EXPECT_FALSE(error) << error.message();
                }
        }

        void OpenNonblockingPair(Fifo& reader, Fifo& writer) {
                        const auto created = reader.create_channel(path);
                        ASSERT_TRUE(created.has_value()) << created.error().message();
                        const auto reader_opened = reader.open_channel(path, true);
                        ASSERT_TRUE(reader_opened.has_value()) << reader_opened.error().message();
                        const auto writer_opened = writer.open_channel(path, true);
                        ASSERT_TRUE(writer_opened.has_value()) << writer_opened.error().message();
        }
};

TEST_F(FIFO,SingleOne){
    Fifo reader{{.read = true, .owner = true}};
    ASSERT_TRUE(reader.create_channel(path));
    ASSERT_TRUE(reader.open_channel(path, true)) ;
    auto msg = MSG{.offset=1,.key="test",.value="value0"};
    Logger logger{std::cerr};   // must outlive the Sender, so it is declared first
    {
        auto sender = Sender::create(path, logger);
        ASSERT_TRUE(sender.has_value()) << sender.error().message();
        (*sender)->channel()->send(msg.serialize());
    }
    std::array<std::byte,64> buf;
    std::vector<std::byte> result;
    for(;;){
        auto n = reader.read_from_channel(buf);
        ASSERT_TRUE(n.has_value()) << n.error().message();
        if (*n == 0)
            break;
        auto sub = std::span(buf).first(*n);
        result.insert(result.end(), sub.begin(), sub.end());
    }
    auto  expected = msg.serialize();
    auto shd = SHUTDOWN{}.serialize();
    expected.insert(expected.end(),shd.begin(),shd.end());
    ASSERT_EQ(result, expected);
    
    
}


namespace {
	using namespace std::chrono_literals;

	// Bigger than PIPE_BUF (512 on macOS), so frames can be written in parts.
	std::vector<std::byte> big_frame(std::uint32_t offset) {
		return MSG{.offset = offset, .key = std::format("k{}", offset), .value = std::string(1000, 'v')}.serialize();
	}

	// ~200 KB: more than any FIFO buffer (8 KB on macOS, 64 KB on Linux).
	constexpr std::uint32_t frames_to_fill = 200;

	// Destroys the Sender in another thread. If that takes longer than `bound`,
	// reports a failure and drains the reader so a blocking Sender finishes
	// instead of hanging the whole test binary. Returns how long it took.
	std::chrono::milliseconds destroy_within(std::unique_ptr<Sender>& sender, Fifo& reader, std::chrono::milliseconds bound) {
		const auto start = std::chrono::steady_clock::now();
		auto destroyed = std::async(std::launch::async, [&] { sender.reset(); });
		if (destroyed.wait_for(bound) != std::future_status::ready) {
			ADD_FAILURE() << "Sender was not destroyed within " << bound.count() << " ms";
			std::array<std::byte, 4096> buf;
			while (destroyed.wait_for(1ms) != std::future_status::ready)
				(void)reader.read_from_channel(buf);
		}
		destroyed.get();
		return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start);
	}

	std::vector<std::byte> drain(Fifo& reader) {
		std::vector<std::byte> out;
		std::array<std::byte, 4096> buf;
		for (;;) {
			const auto n = reader.read_from_channel(buf);
			if (!n || *n == 0)
				return out;
			const auto chunk = std::span(buf).first(*n);
			out.insert(out.end(), chunk.begin(), chunk.end());
		}
	}
}

TEST(SenderWriteTimeout, FitsIntoServerShutdown) {
	// The whole server has 5 s to shut down, and the owner destroys Senders one by one.
	EXPECT_GT(Sender::write_timeout, 0ms);
	EXPECT_LE(Sender::write_timeout, 1000ms);
}

TEST_F(FIFO, StuckReaderClosesSenderChannel) {
	Fifo reader{{.read = true, .owner = true}};
	ASSERT_TRUE(reader.create_channel(path));
	ASSERT_TRUE(reader.open_channel(path, true));
	Logger logger{std::cerr};   // must outlive the Sender

	auto created = Sender::create(path, logger);
	ASSERT_TRUE(created.has_value()) << created.error().message();
	auto sender = std::move(*created);
	auto ch = sender->channel();

	for (std::uint32_t i = 0; i < frames_to_fill; ++i)
		ASSERT_TRUE(ch->send(big_frame(i)));

	// Nobody reads: the Sender must give up on its own and close the channel,
	// so the topic stops sending to this subscriber.
	const auto give_up = std::chrono::steady_clock::now() + Sender::write_timeout + 2s;
	while (!ch->is_close() && std::chrono::steady_clock::now() < give_up)
		std::this_thread::sleep_for(10ms);
	EXPECT_TRUE(ch->is_close()) << "Sender is still waiting on a reader that does not read";

	destroy_within(sender, reader, Sender::write_timeout + 1s);
}

TEST_F(FIFO, DestroyingSenderWithStuckReaderIsBounded) {
	Fifo reader{{.read = true, .owner = true}};
	ASSERT_TRUE(reader.create_channel(path));
	ASSERT_TRUE(reader.open_channel(path, true));
	Logger logger{std::cerr};

	auto created = Sender::create(path, logger);
	ASSERT_TRUE(created.has_value()) << created.error().message();
	auto sender = std::move(*created);
	auto ch = sender->channel();
	for (std::uint32_t i = 0; i < frames_to_fill; ++i)
		ASSERT_TRUE(ch->send(big_frame(i)));

	const auto took = destroy_within(sender, reader, Sender::write_timeout + 1s);
	EXPECT_LT(took, Sender::write_timeout + 1s);

	// After a failed write the stream may end in a partial frame; a SHUTDOWN
	// written after it would be parsed as garbage, so none must be written.
	const auto got = drain(reader);
	const auto shd = SHUTDOWN{}.serialize();
	ASSERT_GE(got.size(), shd.size());
	EXPECT_FALSE(std::equal(shd.rbegin(), shd.rend(), got.rbegin()))
		<< "SHUTDOWN was written after a write that timed out";
}

TEST_F(FIFO, SlowReaderGetsEveryFrameThenShutdown) {
	Fifo reader{{.read = true, .owner = true}};
	ASSERT_TRUE(reader.create_channel(path));
	ASSERT_TRUE(reader.open_channel(path, true));
	Logger logger{std::cerr};

	auto created = Sender::create(path, logger);
	ASSERT_TRUE(created.has_value()) << created.error().message();
	auto sender = std::move(*created);
	auto ch = sender->channel();

	constexpr std::uint32_t frames = 300;
	std::vector<std::byte> expected;
	for (std::uint32_t i = 0; i < frames; ++i) {
		auto frame = big_frame(i);
		expected.insert(expected.end(), frame.begin(), frame.end());
		ASSERT_TRUE(ch->send(std::move(frame)));
	}
	const auto shd = SHUTDOWN{}.serialize();
	expected.insert(expected.end(), shd.begin(), shd.end());

	// Reads in small pieces with pauses, so the Sender hits a full FIFO many
	// times; each frame still gets through well within write_timeout.
	std::vector<std::byte> got;              // only the reader thread touches it until join()
	std::atomic<std::size_t> received{0};
	std::thread slow_reader([&] {
		std::array<std::byte, 4096> buf;
		std::size_t reads = 0;
		const auto give_up = std::chrono::steady_clock::now() + 8s;
		while (std::chrono::steady_clock::now() < give_up) {
			const auto n = reader.read_from_channel(buf);
			if (n && *n == 0)
				return;   // EOF: the Sender is destroyed
			if (!n) {
				std::this_thread::sleep_for(1ms);
				continue;
			}
			const auto chunk = std::span(buf).first(*n);
			got.insert(got.end(), chunk.begin(), chunk.end());
			received = got.size();
			if (++reads % 4 == 0)
				std::this_thread::sleep_for(1ms);
		}
	});

	// Give the Sender time to send everything through the slow reader, then destroy it.
	const auto give_up = std::chrono::steady_clock::now() + 6s;
	while (!ch->is_close() && std::chrono::steady_clock::now() < give_up) {
		std::this_thread::sleep_for(10ms);
		if (received.load() >= expected.size() - shd.size())
			break;
	}
	EXPECT_FALSE(ch->is_close()) << "Sender gave up on a reader that does read";
	sender.reset();
	slow_reader.join();

	ASSERT_EQ(got.size(), expected.size());
	EXPECT_TRUE(got == expected) << "frames changed, reordered, or SHUTDOWN missing";
}

namespace {
	// How many bytes a FIFO holds before a non-blocking write stops (8 KB on
	// macOS, 64 KB on Linux): one big write fills it to the brim and reports progress.
	std::size_t fifo_capacity(const std::filesystem::path& directory) {
		const auto probe = (directory / "probe").string();
		Fifo reader{{.read = true, .owner = true}};
		Fifo writer{{.write = true}};
		EXPECT_TRUE(reader.create_channel(probe));
		EXPECT_TRUE(reader.open_channel(probe, true));
		EXPECT_TRUE(writer.open_channel(probe, true));
		const auto written = writer.write_to_channel(std::string(4 * 1024 * 1024, 'x'));
		EXPECT_FALSE(written.has_value()) << "FIFO took 4 MB without stopping";
		return written ? 0 : written.error().bytes_written;
	}
}

// SHUTDOWN must wait for space like any frame. The reader stops exactly when
// the FIFO is full with the last frames, so SHUTDOWN meets a full FIFO;
// it starts reading again well before write_timeout.
TEST_F(FIFO, ShutdownWaitsForSpaceInFullFifo) {
	const auto capacity = fifo_capacity(directory);
	ASSERT_GT(capacity, 0u);

	Fifo reader{{.read = true, .owner = true}};
	ASSERT_TRUE(reader.create_channel(path));
	ASSERT_TRUE(reader.open_channel(path, true));
	Logger logger{std::cerr};

	auto created = Sender::create(path, logger);
	ASSERT_TRUE(created.has_value()) << created.error().message();
	auto sender = std::move(*created);
	auto ch = sender->channel();

	// Frames bigger than PIPE_BUF on every platform (4096 on Linux), so they
	// are written in parts and fill the FIFO to the last byte.
	std::vector<std::byte> expected;
	std::size_t frames_bytes = 0;
	for (std::uint32_t i = 0; frames_bytes < 3 * capacity; ++i) {
		auto frame = MSG{.offset = i, .key = "k", .value = std::string(5000, 'v')}.serialize();
		frames_bytes += frame.size();
		expected.insert(expected.end(), frame.begin(), frame.end());
		ASSERT_TRUE(ch->send(std::move(frame)));
	}
	const auto shd = SHUTDOWN{}.serialize();
	expected.insert(expected.end(), shd.begin(), shd.end());

	std::vector<std::byte> got;
	std::thread paused_reader([&] {
		std::array<std::byte, 4096> buf;
		const auto give_up = std::chrono::steady_clock::now() + 8s;
		// 1. Read everything except the last `capacity` bytes of frames.
		const auto stop_at = frames_bytes - capacity;
		while (got.size() < stop_at && std::chrono::steady_clock::now() < give_up) {
			const auto want = std::min(buf.size(), stop_at - got.size());
			const auto n = reader.read_from_channel(std::span(buf).first(want));
			if (!n || *n == 0) {
				std::this_thread::sleep_for(1ms);
				continue;
			}
			got.insert(got.end(), buf.begin(), buf.begin() + static_cast<std::ptrdiff_t>(*n));
		}
		// 2. The Sender now fills the FIFO with the last frame bytes and tries SHUTDOWN.
		std::this_thread::sleep_for(Sender::write_timeout / 2);
		// 3. Read the rest until EOF.
		while (std::chrono::steady_clock::now() < give_up) {
			const auto n = reader.read_from_channel(buf);
			if (n && *n == 0)
				return;
			if (!n) {
				std::this_thread::sleep_for(1ms);
				continue;
			}
			got.insert(got.end(), buf.begin(), buf.begin() + static_cast<std::ptrdiff_t>(*n));
		}
	});

	sender.reset();   // closes the channel: the Sender writes the queue, then SHUTDOWN
	paused_reader.join();

	ASSERT_EQ(got.size(), expected.size()) << "SHUTDOWN lost (or frames lost)";
	EXPECT_TRUE(got == expected);
}

// --- Sender kind: subscriber stream vs one-shot response ---
//
// Sender::create(path, logger, SenderKind kind = SenderKind::Subscriber).
// A subscriber stream ends with SHUTDOWN; a one-shot response (RESPONSE to a
// client's reply FIFO) is just the frame, the client does not expect SHUTDOWN.

namespace {
	std::vector<std::byte> response_frame() {
		return RESPONSE{.request_type = 20, .status = 0, .text = ""}.serialize();
	}
}

TEST_F(FIFO, SubscriberSenderEndsWithShutdown) {
	Fifo reader{{.read = true, .owner = true}};
	ASSERT_TRUE(reader.create_channel(path));
	ASSERT_TRUE(reader.open_channel(path, true));
	Logger logger{std::cerr};

	auto created = Sender::create(path, logger, SenderKind::Subscriber);
	ASSERT_TRUE(created.has_value()) << created.error().message();
	auto sender = std::move(*created);
	const auto frame = MSG{.offset = 1, .key = "k", .value = "v"}.serialize();
	ASSERT_TRUE(sender->channel()->send(frame));
	sender.reset();

	auto expected = frame;
	const auto shd = SHUTDOWN{}.serialize();
	expected.insert(expected.end(), shd.begin(), shd.end());
	EXPECT_EQ(drain(reader), expected);
}

TEST_F(FIFO, ResponseSenderWritesFrameWithoutShutdown) {
	Fifo reader{{.read = true, .owner = true}};
	ASSERT_TRUE(reader.create_channel(path));
	ASSERT_TRUE(reader.open_channel(path, true));
	Logger logger{std::cerr};

	auto created = Sender::create(path, logger, SenderKind::Response);
	ASSERT_TRUE(created.has_value()) << created.error().message();
	auto sender = std::move(*created);
	ASSERT_TRUE(sender->channel()->send(response_frame()));
	sender.reset();

	EXPECT_EQ(drain(reader), response_frame());
}

TEST_F(FIFO, ResponseSenderWithNothingToSendWritesNothing) {
	Fifo reader{{.read = true, .owner = true}};
	ASSERT_TRUE(reader.create_channel(path));
	ASSERT_TRUE(reader.open_channel(path, true));
	Logger logger{std::cerr};

	auto created = Sender::create(path, logger, SenderKind::Response);
	ASSERT_TRUE(created.has_value()) << created.error().message();
	created->reset();

	EXPECT_TRUE(drain(reader).empty());
}

// The kind only changes the ending: a response to a client that does not
// read is still bounded by write_timeout.
TEST_F(FIFO, ResponseSenderWithStuckReaderIsBounded) {
	Fifo reader{{.read = true, .owner = true}};
	ASSERT_TRUE(reader.create_channel(path));
	ASSERT_TRUE(reader.open_channel(path, true));
	Logger logger{std::cerr};

	auto created = Sender::create(path, logger, SenderKind::Response);
	ASSERT_TRUE(created.has_value()) << created.error().message();
	auto sender = std::move(*created);
	for (std::uint32_t i = 0; i < frames_to_fill; ++i)
		ASSERT_TRUE(sender->channel()->send(big_frame(i)));

	const auto took = destroy_within(sender, reader, Sender::write_timeout + 1s);
	EXPECT_LT(took, Sender::write_timeout + 1s);
}
