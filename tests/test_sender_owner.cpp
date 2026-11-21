#include <gtest/gtest.h>
#include <cerrno>
#include <stdlib.h>

import std;
import fifo;
import sigint_handler;
import channel;
import protocol;
import subscriber_sender;
import sender_owner;
import logger;

using FrameChannel = chan::Channel<std::vector<std::byte>>;

struct Client {
        Fifo reader{{.read = true, .owner = true}};
        std::unique_ptr<Sender> sender;
        std::shared_ptr<FrameChannel> ch;
};

static std::vector<std::byte> concat(std::initializer_list<std::vector<std::byte>> frames) {
        std::vector<std::byte> out;
        for (const auto& f : frames)
                out.insert(out.end(), f.begin(), f.end());
        return out;
}

static std::vector<std::byte> msg(std::uint32_t offset, std::string key, std::string value) {
        return MSG{.offset = offset, .key = std::move(key), .value = std::move(value)}.serialize();
}

static std::vector<std::byte> shutdown_frame() {
        return SHUTDOWN{}.serialize();
}

class SenderOwnerTest : public testing::Test {
protected:
        // Outlives every Sender: clients and owners are locals of the test body.
        Logger logger{std::cerr};
        std::filesystem::path directory;

        void SetUp() override {
                ASSERT_TRUE(ignore_sigpipe());

                std::error_code error;
                const auto temporary_root = std::filesystem::temp_directory_path(error);
                ASSERT_FALSE(error) << error.message();

                std::string pattern = (temporary_root / "treenity-sender-owner-tests-XXXXXX").string();
                const char* created_directory = mkdtemp(pattern.data());
                ASSERT_NE(created_directory, nullptr)
                        << std::error_code(errno, std::generic_category()).message();

                directory = created_directory;
        }

        void TearDown() override {
                if (!directory.empty()) {
                        std::error_code error;
                        std::filesystem::remove_all(directory, error);
                        EXPECT_FALSE(error) << error.message();
                }
        }

        // Creates the FIFO, opens its read end, then the Sender (a reader must exist first, or ENXIO).
        void Connect(Client& client, const std::string& name, SenderKind kind = SenderKind::Subscriber) {
                const auto path = (directory / name).string();
                const auto created = client.reader.create_channel(path);
                ASSERT_TRUE(created.has_value()) << created.error().message();
                const auto opened = client.reader.open_channel(path, true);
                ASSERT_TRUE(opened.has_value()) << opened.error().message();

                auto sender = Sender::create(path, logger, kind);
                ASSERT_TRUE(sender.has_value()) << sender.error().message();
                client.sender = std::move(*sender);
                client.ch = client.sender->channel();
        }
};

// Reads until EOF, i.e. until the Sender is destroyed and its write end is closed.
// Hangs (and hits the ctest TIMEOUT) if the owner never destroys the Sender.
static std::vector<std::byte> read_all(Fifo& reader) {
        std::vector<std::byte> out;
        const auto blocking = reader.set_blocking();
        EXPECT_TRUE(blocking.has_value()) << blocking.error().message();
        if (!blocking)
                return out;

        std::array<std::byte, 4096> buf;
        for (;;) {
                const auto n = reader.read_from_channel(buf);
                if (!n) {
                        ADD_FAILURE() << n.error().message();
                        break;
                }
                if (*n == 0)
                        break;
                const auto chunk = std::span(buf).first(*n);
                out.insert(out.end(), chunk.begin(), chunk.end());
        }
        return out;
}

// --- Add ---

TEST_F(SenderOwnerTest, AddDelivers) {
        Client a;
        ASSERT_NO_FATAL_FAILURE(Connect(a, "a", SenderKind::PendingSubscriber));

        SenderOwner owner;
        ASSERT_TRUE(owner.add("a", std::move(a.sender)));
        ASSERT_TRUE(a.ch->send(msg(1, "k", "v")));
        owner.stop();

        EXPECT_EQ(read_all(a.reader), concat({msg(1, "k", "v"), shutdown_frame()}));
}

TEST_F(SenderOwnerTest, AddSameIdReplacesOld) {
        Client old_client, new_client;
        ASSERT_NO_FATAL_FAILURE(Connect(old_client, "old"));
        ASSERT_NO_FATAL_FAILURE(Connect(new_client, "new"));

        SenderOwner owner;
        ASSERT_TRUE(owner.add("a", std::move(old_client.sender)));
        ASSERT_TRUE(owner.add("a", std::move(new_client.sender)));

        // The old Sender is destroyed while the owner is still running.
        EXPECT_EQ(read_all(old_client.reader), shutdown_frame());
        EXPECT_TRUE(old_client.ch->is_close());

        // The new one keeps working.
        EXPECT_FALSE(new_client.ch->is_close());
        ASSERT_TRUE(new_client.ch->send(msg(7, "k", "after replace")));
        owner.stop();

        EXPECT_EQ(read_all(new_client.reader), concat({msg(7, "k", "after replace"), shutdown_frame()}));
}

TEST_F(SenderOwnerTest, AddDifferentIdsIndependent) {
        Client a, b;
        ASSERT_NO_FATAL_FAILURE(Connect(a, "a"));
        ASSERT_NO_FATAL_FAILURE(Connect(b, "b"));

        SenderOwner owner;
        ASSERT_TRUE(owner.add("a", std::move(a.sender)));
        ASSERT_TRUE(owner.add("b", std::move(b.sender)));

        ASSERT_TRUE(a.ch->send(msg(0, "a", "a0")));
        ASSERT_TRUE(b.ch->send(msg(0, "b", "b0")));
        ASSERT_TRUE(a.ch->send(msg(1, "a", "a1")));
        ASSERT_TRUE(b.ch->send(msg(1, "b", "b1")));
        ASSERT_TRUE(b.ch->send(msg(2, "b", "b2")));
        owner.stop();

        EXPECT_EQ(read_all(a.reader), concat({msg(0, "a", "a0"), msg(1, "a", "a1"), shutdown_frame()}));
        EXPECT_EQ(read_all(b.reader),
                  concat({msg(0, "b", "b0"), msg(1, "b", "b1"), msg(2, "b", "b2"), shutdown_frame()}));
}

// --- Remove ---

TEST_F(SenderOwnerTest, RemoveSendsShutdown) {
        Client a;
        ASSERT_NO_FATAL_FAILURE(Connect(a, "a"));

        SenderOwner owner;
        ASSERT_TRUE(owner.add("a", std::move(a.sender)));
        ASSERT_TRUE(owner.remove("a"));

        // EOF while the owner is still running.
        EXPECT_EQ(read_all(a.reader), shutdown_frame());
        EXPECT_TRUE(a.ch->is_close());
}

TEST_F(SenderOwnerTest, RemoveUnknownIdIsNoop) {
        SenderOwner owner;
        EXPECT_TRUE(owner.remove("42"));

        Client a;
        ASSERT_NO_FATAL_FAILURE(Connect(a, "a"));
        ASSERT_TRUE(owner.add("a", std::move(a.sender)));
        ASSERT_TRUE(a.ch->send(msg(1, "k", "v")));
        owner.stop();

        EXPECT_EQ(read_all(a.reader), concat({msg(1, "k", "v"), shutdown_frame()}));
}

TEST_F(SenderOwnerTest, RemoveKeepsOthers) {
        Client a, b;
        ASSERT_NO_FATAL_FAILURE(Connect(a, "a"));
        ASSERT_NO_FATAL_FAILURE(Connect(b, "b"));

        SenderOwner owner;
        ASSERT_TRUE(owner.add("a", std::move(a.sender)));
        ASSERT_TRUE(owner.add("b", std::move(b.sender)));
        ASSERT_TRUE(owner.remove("a"));

        EXPECT_EQ(read_all(a.reader), shutdown_frame());

        EXPECT_FALSE(b.ch->is_close());
        ASSERT_TRUE(b.ch->send(msg(3, "b", "still here")));
        owner.stop();

        EXPECT_EQ(read_all(b.reader), concat({msg(3, "b", "still here"), shutdown_frame()}));
}

// --- Dead senders ---

TEST_F(SenderOwnerTest, DeadSenderCollectedOnNextCommand) {
        Client a;
        ASSERT_NO_FATAL_FAILURE(Connect(a, "a"));

        SenderOwner owner;
        ASSERT_TRUE(owner.add("a", std::move(a.sender)));

        
        a.ch->close();
        ASSERT_TRUE(owner.remove("unrelated"));

        EXPECT_EQ(read_all(a.reader), shutdown_frame());
}

TEST_F(SenderOwnerTest, DeadSenderDoesNotAffectOthers) {
        Client a, b;
        ASSERT_NO_FATAL_FAILURE(Connect(a, "a"));
        ASSERT_NO_FATAL_FAILURE(Connect(b, "b"));

        SenderOwner owner;
        ASSERT_TRUE(owner.add("a", std::move(a.sender)));
        ASSERT_TRUE(owner.add("b", std::move(b.sender)));

        a.ch->close();
        ASSERT_TRUE(owner.remove("unrelated"));
        EXPECT_EQ(read_all(a.reader), shutdown_frame());

        EXPECT_FALSE(b.ch->is_close());
        ASSERT_TRUE(b.ch->send(msg(5, "b", "alive")));
        owner.stop();

        EXPECT_EQ(read_all(b.reader), concat({msg(5, "b", "alive"), shutdown_frame()}));
}

// --- Stop ---

TEST_F(SenderOwnerTest, StopShutsDownAll) {
        std::array<Client, 3> clients;
        SenderOwner owner;
        for (std::size_t i = 0; i < clients.size(); ++i) {
                const auto id = std::format("c{}", i);
                ASSERT_NO_FATAL_FAILURE(Connect(clients[i], id));
                ASSERT_TRUE(owner.add(id, std::move(clients[i].sender)));
        }

        owner.stop();

        for (auto& c : clients) {
                EXPECT_EQ(read_all(c.reader), shutdown_frame());
                EXPECT_TRUE(c.ch->is_close());
        }
}

// Reads what is already in the FIFO without waiting. EAGAIN means a writer is still open,
// i.e. some Sender is still alive.
static std::expected<std::vector<std::byte>, std::error_code> read_now(Fifo& reader) {
        std::vector<std::byte> out;
        std::array<std::byte, 4096> buf;
        for (;;) {
                const auto n = reader.read_from_channel(buf);
                if (!n)
                        return std::unexpected(n.error());
                if (*n == 0)
                        return out;
                const auto chunk = std::span(buf).first(*n);
                out.insert(out.end(), chunk.begin(), chunk.end());
        }
}

TEST_F(SenderOwnerTest, StopReturnsAfterSendersDestroyed) {
        constexpr std::uint32_t pending = 100;
        std::array<Client, 3> clients;
        std::array<std::vector<std::byte>, 3> expected;

        SenderOwner owner;
        for (std::size_t i = 0; i < clients.size(); ++i) {
                const auto id = std::format("c{}", i);
                ASSERT_NO_FATAL_FAILURE(Connect(clients[i], id));
                ASSERT_TRUE(owner.add(id, std::move(clients[i].sender)));
                // Queued frames keep each Sender busy for a while after stop() is called.
                for (std::uint32_t m = 0; m < pending; ++m) {
                        auto frame = msg(m, id, "pending");
                        expected[i].insert(expected[i].end(), frame.begin(), frame.end());
                        ASSERT_TRUE(clients[i].ch->send(std::move(frame)));
                }
                const auto shd = shutdown_frame();
                expected[i].insert(expected[i].end(), shd.begin(), shd.end());
        }

        owner.stop();

        // No waiting from here on: stop() must return only after every Sender is destroyed.
        for (std::size_t i = 0; i < clients.size(); ++i) {
                EXPECT_TRUE(clients[i].ch->is_close()) << "client " << i;
                const auto got = read_now(clients[i].reader);
                ASSERT_TRUE(got.has_value())
                        << "client " << i << ": Sender still alive after stop(): " << got.error().message();
                EXPECT_EQ(*got, expected[i]) << "client " << i;
        }
}

// A client that is alive but never reads (e.g. SIGSTOPped) fills its FIFO.
// stop() must still return in bounded time, and the other clients must still
// get everything plus SHUTDOWN (TODO: the owner used to wait forever here).
TEST_F(SenderOwnerTest, StopWithStuckClientIsBounded) {
        using namespace std::chrono_literals;
        Client stuck, healthy;
        ASSERT_NO_FATAL_FAILURE(Connect(stuck, "stuck"));
        ASSERT_NO_FATAL_FAILURE(Connect(healthy, "healthy"));

        SenderOwner owner;
        ASSERT_TRUE(owner.add("stuck", std::move(stuck.sender)));
        ASSERT_TRUE(owner.add("healthy", std::move(healthy.sender)));

        // ~200 KB, more than any FIFO buffer; frames bigger than PIPE_BUF.
        for (std::uint32_t m = 0; m < 200; ++m)
                ASSERT_TRUE(stuck.ch->send(msg(m, "k", std::string(1000, 'v'))));
        ASSERT_TRUE(healthy.ch->send(msg(1, "k", "v")));

        const auto bound = Sender::write_timeout + 1s;
        auto stopped = std::async(std::launch::async, [&] { owner.stop(); });
        if (stopped.wait_for(bound) != std::future_status::ready) {
                ADD_FAILURE() << "stop() did not return within " << bound.count() << " ms";
                // Unblock a blocking Sender so the test binary does not hang.
                std::array<std::byte, 4096> buf;
                while (stopped.wait_for(1ms) != std::future_status::ready)
                        (void)stuck.reader.read_from_channel(buf);
        }
        stopped.get();

        const auto got = read_now(healthy.reader);
        ASSERT_TRUE(got.has_value()) << "healthy Sender still alive after stop(): " << got.error().message();
        EXPECT_EQ(*got, concat({msg(1, "k", "v"), shutdown_frame()}));
}

// Fills the client's FIFO through a second writer until it would block, so the
// Sender itself has nothing queued and blocks only on its final SHUTDOWN.
static void fill_fifo(const std::filesystem::path& path) {
        Fifo filler{{.write = true}};
        const auto opened = filler.open_channel(path.string(), true);
        ASSERT_TRUE(opened.has_value()) << opened.error().message();
        const std::string chunk(512, 'x');
        for (;;) {
                const auto written = filler.write_to_channel(chunk);
                if (!written) {
                        ASSERT_EQ(written.error().code, std::make_error_code(std::errc::resource_unavailable_try_again))
                                << written.error().code.message();
                        return;
                }
        }
}

// The server has one 5 s deadline for the whole shutdown (PROTOCOL.md:400-402).
// Clients whose FIFO is full when stop() is called must be waited for at the same
// time, not one after another: 8 of them one by one take 8 * write_timeout = 4.8 s.
TEST_F(SenderOwnerTest, StopWaitsForStuckClientsInParallel) {
        using namespace std::chrono_literals;
        constexpr std::size_t stuck_count = 8;
        std::array<Client, stuck_count> stuck;
        Client healthy;

        SenderOwner owner;
        for (std::size_t i = 0; i < stuck.size(); ++i) {
                const auto id = std::format("stuck{}", i);
                ASSERT_NO_FATAL_FAILURE(Connect(stuck[i], id));
                ASSERT_NO_FATAL_FAILURE(fill_fifo(directory / id));
                ASSERT_TRUE(owner.add(id, std::move(stuck[i].sender)));
        }
        ASSERT_NO_FATAL_FAILURE(Connect(healthy, "healthy"));
        ASSERT_TRUE(owner.add("healthy", std::move(healthy.sender)));
        ASSERT_TRUE(healthy.ch->send(msg(1, "k", "v")));

        const auto bound = Sender::write_timeout + 1s;
        const auto started = std::chrono::steady_clock::now();
        auto stopped = std::async(std::launch::async, [&] { owner.stop(); });
        if (stopped.wait_for(bound) != std::future_status::ready) {
                ADD_FAILURE() << "stop() with " << stuck_count << " stuck clients did not return within "
                              << bound.count() << " ms";
                // Unblock blocking Senders so the test binary does not hang.
                std::array<std::byte, 4096> buf;
                while (stopped.wait_for(1ms) != std::future_status::ready)
                        for (auto& c : stuck)
                                (void)c.reader.read_from_channel(buf);
        }
        stopped.get();
        const auto took = std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now() - started);
        RecordProperty("stop_ms", static_cast<int>(took.count()));

        for (std::size_t i = 0; i < stuck.size(); ++i)
                EXPECT_TRUE(stuck[i].ch->is_close()) << "stuck client " << i;

        const auto got = read_now(healthy.reader);
        ASSERT_TRUE(got.has_value()) << "healthy Sender still alive after stop(): " << got.error().message();
        EXPECT_EQ(*got, concat({msg(1, "k", "v"), shutdown_frame()}));
}

TEST_F(SenderOwnerTest, DestructorShutsDownAll) {
        Client a, b;
        ASSERT_NO_FATAL_FAILURE(Connect(a, "a"));
        ASSERT_NO_FATAL_FAILURE(Connect(b, "b"));
        {
                SenderOwner owner;
                ASSERT_TRUE(owner.add("a", std::move(a.sender)));
                ASSERT_TRUE(owner.add("b", std::move(b.sender)));
                ASSERT_TRUE(a.ch->send(msg(1, "a", "pending")));
        }

        EXPECT_EQ(read_all(a.reader), concat({msg(1, "a", "pending"), shutdown_frame()}));
        EXPECT_EQ(read_all(b.reader), shutdown_frame());
}

TEST_F(SenderOwnerTest, StopEmpty) {
        SenderOwner owner;
        owner.stop();
}

TEST_F(SenderOwnerTest, DoubleStop) {
        Client a;
        ASSERT_NO_FATAL_FAILURE(Connect(a, "a"));

        SenderOwner owner;
        ASSERT_TRUE(owner.add("a", std::move(a.sender)));
        owner.stop();
        owner.stop();

        EXPECT_EQ(read_all(a.reader), shutdown_frame());
}

TEST_F(SenderOwnerTest, CommandAfterStop) {
        Client a;
        ASSERT_NO_FATAL_FAILURE(Connect(a, "a"));

        SenderOwner owner;
        owner.stop();

        EXPECT_FALSE(owner.add("a", std::move(a.sender)));
        EXPECT_EQ(read_all(a.reader), shutdown_frame());
        EXPECT_FALSE(owner.remove("a"));
}

// --- Threads (run under `make tsan`) ---

TEST_F(SenderOwnerTest, ConcurrentCommands) {
        constexpr int threads = 4;
        constexpr std::uint32_t messages = 1000;

        SenderOwner owner;
        {
                std::vector<std::jthread> workers;
                for (int t = 0; t < threads; ++t) {
                        workers.emplace_back([this, &owner, t] {
                                const auto id = std::format("client{}", t);
                                Client c;
                                ASSERT_NO_FATAL_FAILURE(Connect(c, id));
                                ASSERT_TRUE(owner.add(id, std::move(c.sender)));

                                std::vector<std::byte> expected;
                                for (std::uint32_t i = 0; i < messages; ++i) {
                                        auto frame = msg(i, id, std::to_string(i));
                                        expected.insert(expected.end(), frame.begin(), frame.end());
                                        ASSERT_TRUE(c.ch->send(std::move(frame)));
                                }
                                ASSERT_TRUE(owner.remove(id));

                                const auto shd = shutdown_frame();
                                expected.insert(expected.end(), shd.begin(), shd.end());
                                EXPECT_EQ(read_all(c.reader), expected) << id;
                        });
                }
        }
        owner.stop();
}
