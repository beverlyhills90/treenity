#include <cerrno>
#include <stdlib.h>
#include <gtest/gtest.h>

import std;
import fifo;
import sigint_handler;

static_assert(!std::is_copy_constructible_v<Fifo>);
static_assert(!std::is_copy_assignable_v<Fifo>);

class FIFO : public testing::Test {
protected:
	std::filesystem::path directory;
	std::string path;

	void SetUp() override {
		if (sigint_stop_requested()) {
			GTEST_SKIP() << "Got Stop Request";
		}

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

TEST_F(FIFO, CreateAndUnlinkChangesFilesystem) {
	Fifo channel{{.read = true, .owner = true}};
	const auto created = channel.create_channel(path);
	ASSERT_TRUE(created.has_value()) << created.error().message();
	EXPECT_TRUE(std::filesystem::is_fifo(path));

	const auto removed = channel.unlink_channel();
	ASSERT_TRUE(removed.has_value()) << removed.error().message();
	EXPECT_FALSE(std::filesystem::exists(path));
}

TEST_F(FIFO, DuplicateCreateReturnsFileExists) {
	Fifo channel{{.read = true, .owner = true}};
	const auto created = channel.create_channel(path);
	ASSERT_TRUE(created.has_value()) << created.error().message();

	{
		Fifo another_channel{{.read = true, .owner = true}};
		const auto duplicate = another_channel.create_channel(path);
		ASSERT_FALSE(duplicate.has_value());
		EXPECT_EQ(duplicate.error(), std::make_error_code(std::errc::file_exists));
	}
	EXPECT_TRUE(std::filesystem::is_fifo(path));
}

TEST_F(FIFO, SameObjectCannotCreateAnotherChannel) {
	Fifo channel{{.read = true, .owner = true}};
	const auto created = channel.create_channel(path);
	ASSERT_TRUE(created.has_value()) << created.error().message();

	const auto another_path = directory / "another_channel";
	const auto another = channel.create_channel(another_path.string());
	ASSERT_FALSE(another.has_value());
	EXPECT_EQ(another.error(), std::make_error_code(std::errc::operation_not_permitted));
	EXPECT_TRUE(std::filesystem::is_fifo(path));
	EXPECT_FALSE(std::filesystem::exists(another_path));

	const auto removed = channel.unlink_channel();
	ASSERT_TRUE(removed.has_value()) << removed.error().message();
	EXPECT_FALSE(std::filesystem::exists(path));
}

TEST_F(FIFO, OwnerDestructorRemovesChannel) {
	{
		Fifo channel{{.read = true, .owner = true}};
		const auto created = channel.create_channel(path);
		ASSERT_TRUE(created.has_value()) << created.error().message();
		EXPECT_TRUE(std::filesystem::is_fifo(path));
	}
	EXPECT_FALSE(std::filesystem::exists(path));
}

TEST_F(FIFO, CloseWithoutOpenReturnsBadFileDescriptor) {
	Fifo channel{{.read = true}};
	const auto closed = channel.close_channel();
	ASSERT_FALSE(closed.has_value());
	EXPECT_EQ(closed.error(), std::make_error_code(std::errc::bad_file_descriptor));
}

TEST_F(FIFO, UnlinkWithoutCreateReturnsNoSuchFile) {
	Fifo channel{{.read = true, .owner = true}};
	const auto removed = channel.unlink_channel();
	ASSERT_FALSE(removed.has_value());
	EXPECT_EQ(removed.error(), std::make_error_code(std::errc::no_such_file_or_directory));
}

TEST_F(FIFO, OpenMissingPathReturnsNoSuchFile) {
	Fifo channel{{.read = true}};
	ASSERT_FALSE(std::filesystem::exists(path));

	const auto opened = channel.open_channel(path);
	ASSERT_FALSE(opened.has_value());
	EXPECT_EQ(opened.error(), std::make_error_code(std::errc::no_such_file_or_directory));
}

TEST_F(FIFO, CreateWithMissingParentReturnsNoSuchFile) {
	Fifo channel{{.read = true, .owner = true}};
	const auto missing_parent = directory / "missing";
	ASSERT_FALSE(std::filesystem::exists(missing_parent));

	const auto created = channel.create_channel((missing_parent / "channel").string());
	ASSERT_FALSE(created.has_value());
	EXPECT_EQ(created.error(), std::make_error_code(std::errc::no_such_file_or_directory));
	EXPECT_FALSE(std::filesystem::exists(missing_parent / "channel"));
}

TEST_F(FIFO, NonOwnerCannotUnlinkChannel) {
	Fifo owner{{.read = true, .owner = true}};
	const auto created = owner.create_channel(path);
	ASSERT_TRUE(created.has_value()) << created.error().message();

	{
		Fifo non_owner{{.read = true}};
		const auto removed = non_owner.unlink_channel();
		ASSERT_FALSE(removed.has_value());
		EXPECT_EQ(removed.error(), std::make_error_code(std::errc::operation_not_permitted));
		EXPECT_TRUE(std::filesystem::is_fifo(path));
	}
	EXPECT_TRUE(std::filesystem::is_fifo(path));
}

TEST_F(FIFO, SecondUnlinkReturnsNoSuchFile) {
	Fifo channel{{.read = true, .owner = true}};
	const auto created = channel.create_channel(path);
	ASSERT_TRUE(created.has_value()) << created.error().message();
	const auto removed = channel.unlink_channel();
	ASSERT_TRUE(removed.has_value()) << removed.error().message();
	ASSERT_FALSE(std::filesystem::exists(path));

	const auto removed_again = channel.unlink_channel();
	ASSERT_FALSE(removed_again.has_value());
	EXPECT_EQ(removed_again.error(), std::make_error_code(std::errc::no_such_file_or_directory));
}

TEST_F(FIFO, ReaderAndWriterCanOpenChannel) {
	Fifo reader_channel{{.read = true, .owner = true}};
	Fifo writer_channel{{.write = true}};
	const auto created = reader_channel.create_channel(path);
	ASSERT_TRUE(created.has_value()) << created.error().message();
	ASSERT_TRUE(std::filesystem::is_fifo(path));

	std::thread reader([&] {
		const auto opened = reader_channel.open_channel(path);
		ASSERT_TRUE(opened.has_value()) << opened.error().message();
		EXPECT_GE(*opened, 0);
	});
	std::thread writer([&] {
		const auto opened = writer_channel.open_channel(path);
		ASSERT_TRUE(opened.has_value()) << opened.error().message();
		EXPECT_GE(*opened, 0);
	});
	reader.join();
	writer.join();
}

TEST_F(FIFO, SecondCloseReturnsBadFileDescriptor) {
	Fifo reader_channel{{.read = true, .owner = true}};
	Fifo writer_channel{{.write = true}};
	const auto created = reader_channel.create_channel(path);
	ASSERT_TRUE(created.has_value()) << created.error().message();

	std::thread reader([&] {
		const auto opened = reader_channel.open_channel(path);
		ASSERT_TRUE(opened.has_value()) << opened.error().message();
		const auto closed = reader_channel.close_channel();
		ASSERT_TRUE(closed.has_value()) << closed.error().message();

		const auto closed_again = reader_channel.close_channel();
		ASSERT_FALSE(closed_again.has_value());
		EXPECT_EQ(closed_again.error(), std::make_error_code(std::errc::bad_file_descriptor));
	});
	std::thread writer([&] {
		const auto opened = writer_channel.open_channel(path);
		ASSERT_TRUE(opened.has_value()) << opened.error().message();
	});
	reader.join();
	writer.join();
}

TEST_F(FIFO, ReaderCanReopenAfterClose) {
	Fifo reader{{.read = true, .owner = true}};
	Fifo writer{{.write = true}};
	ASSERT_NO_FATAL_FAILURE(OpenNonblockingPair(reader, writer));

	const auto closed = reader.close_channel();
	ASSERT_TRUE(closed.has_value()) << closed.error().message();
	const auto reopened = reader.open_channel(path, true);
	ASSERT_TRUE(reopened.has_value()) << reopened.error().message();
	EXPECT_GE(*reopened, 0);
}

TEST_F(FIFO, NonblockingWriterWithoutReaderReturnsNoSuchDeviceOrAddress) {
	Fifo owner{{.read = true, .owner = true}};
	Fifo writer{{.write = true}};
	const auto created = owner.create_channel(path);
	ASSERT_TRUE(created.has_value()) << created.error().message();

	const auto opened = writer.open_channel(path, true);
	ASSERT_FALSE(opened.has_value());
	EXPECT_EQ(opened.error(), std::make_error_code(std::errc::no_such_device_or_address));
}

TEST_F(FIFO, EmptyNonblockingReadReturnsResourceUnavailable) {
	Fifo reader{{.read = true, .owner = true}};
	Fifo writer{{.write = true}};
	ASSERT_NO_FATAL_FAILURE(OpenNonblockingPair(reader, writer));

	std::array<std::byte, 64> buffer;
	const auto received = reader.read_from_channel(buffer);
	ASSERT_FALSE(received.has_value());
	EXPECT_EQ(received.error(), std::make_error_code(std::errc::resource_unavailable_try_again));
}

TEST_F(FIFO, ReadWithoutPermissionReturnsOperationNotPermitted) {
	Fifo channel{{.write = true}};
	std::array<std::byte, 64> buffer;
	const auto received = channel.read_from_channel(buffer);
	ASSERT_FALSE(received.has_value());
	EXPECT_EQ(received.error(), std::make_error_code(std::errc::operation_not_permitted));
}

TEST_F(FIFO, ReadBeforeOpenReturnsBadFileDescriptor) {
	Fifo channel{{.read = true}};
	std::array<std::byte, 64> buffer;
	const auto received = channel.read_from_channel(buffer);
	ASSERT_FALSE(received.has_value());
	EXPECT_EQ(received.error(), std::make_error_code(std::errc::bad_file_descriptor));
}

TEST_F(FIFO, WriteWithoutPermissionReportsZeroProgress) {
	Fifo channel{{.read = true}};
	const auto written = channel.write_to_channel("hello");
	ASSERT_FALSE(written.has_value());
	EXPECT_EQ(written.error().code, std::make_error_code(std::errc::operation_not_permitted));
	EXPECT_EQ(written.error().bytes_written, 0u);
}

TEST_F(FIFO, WriteBeforeOpenReportsBadFileDescriptorAndZeroProgress) {
	Fifo channel{{.write = true}};
	const auto written = channel.write_to_channel("hello");
	ASSERT_FALSE(written.has_value());
	EXPECT_EQ(written.error().code, std::make_error_code(std::errc::bad_file_descriptor));
	EXPECT_EQ(written.error().bytes_written, 0u);
}

TEST_F(FIFO, WriteAndReadPreserveBytes) {
	Fifo reader{{.read = true, .owner = true}};
	Fifo writer{{.write = true}};
	ASSERT_NO_FATAL_FAILURE(OpenNonblockingPair(reader, writer));
	const std::string input = "hello";
	const auto written = writer.write_to_channel(input);
	ASSERT_TRUE(written.has_value()) << written.error().code.message();

	std::array<std::byte, 64> buffer;
	const auto received = reader.read_from_channel(buffer);
	ASSERT_TRUE(received.has_value()) << received.error().message();
	ASSERT_LE(*received, buffer.size());
	EXPECT_EQ(*received, input.size());
	EXPECT_EQ(std::string(reinterpret_cast<const char*>(buffer.data()), *received), input);
}

TEST_F(FIFO, BinaryDataCanBeReadInSeveralChunks) {
	Fifo reader{{.read = true, .owner = true}};
	Fifo writer{{.write = true}};
	ASSERT_NO_FATAL_FAILURE(OpenNonblockingPair(reader, writer));
	std::string input(257, 'x');
	input.front() = '\0';
	input[50] = ':';
	input[100] = '\n';
	input.back() = '\0';
	const auto written = writer.write_to_channel(input);
	ASSERT_TRUE(written.has_value()) << written.error().code.message();

	std::string output;
	std::array<std::byte, 64> buffer;
	while (output.size() < input.size()) {
		const auto received = reader.read_from_channel(buffer);
		ASSERT_TRUE(received.has_value()) << received.error().message();
		ASSERT_GT(*received, 0u);
		ASSERT_LE(*received, buffer.size());
		output.append(reinterpret_cast<const char*>(buffer.data()), *received);
	}
	EXPECT_EQ(output, input);
}

TEST_F(FIFO, ReadDrainsDataBeforeReportingEndOfStream) {
	Fifo reader{{.read = true, .owner = true}};
	Fifo writer{{.write = true}};
	ASSERT_NO_FATAL_FAILURE(OpenNonblockingPair(reader, writer));
	const std::string input = "hello";
	const auto written = writer.write_to_channel(input);
	ASSERT_TRUE(written.has_value()) << written.error().code.message();
	const auto closed = writer.close_channel();
	ASSERT_TRUE(closed.has_value()) << closed.error().message();

	std::string output;
	std::array<std::byte, 3> buffer;
	while (true) {
		const auto received = reader.read_from_channel(buffer);
		ASSERT_TRUE(received.has_value()) << received.error().message();
		ASSERT_LE(*received, buffer.size());
		if (*received == 0) {
			break;
		}
		output.append(reinterpret_cast<const char*>(buffer.data()), *received);
	}
	EXPECT_EQ(output, input);
}

TEST_F(FIFO, FullNonblockingChannelReportsResourceUnavailableAndZeroProgress) {
	Fifo reader{{.read = true, .owner = true}};
	Fifo writer{{.write = true}};
	ASSERT_NO_FATAL_FAILURE(OpenNonblockingPair(reader, writer));
	// 512 bytes does not exceed the POSIX minimum PIPE_BUF.
	const std::string block(512, 'x');
	while (true) {
		const auto written = writer.write_to_channel(block);
		if (!written) {
			EXPECT_EQ(written.error().code, std::make_error_code(std::errc::resource_unavailable_try_again));
			EXPECT_EQ(written.error().bytes_written, 0u);
			break;
		}
	}
}

TEST_F(FIFO, PartialWriteErrorReportsTransferredBytes) {
	Fifo reader{{.read = true, .owner = true}};
	Fifo writer{{.write = true}};
	ASSERT_NO_FATAL_FAILURE(OpenNonblockingPair(reader, writer));
	const std::string input(1024 * 1024, 'x');
	const auto written = writer.write_to_channel(input);
	if (written) {
		GTEST_SKIP() << "This FIFO accepted the entire payload; no partial-write error occurred";
	}

	std::size_t received_bytes = 0;
	std::array<std::byte, 4096> buffer;
	while (true) {
		const auto received = reader.read_from_channel(buffer);
		if (!received) {
			ASSERT_EQ(received.error(), std::make_error_code(std::errc::resource_unavailable_try_again));
			break;
		}
		ASSERT_GT(*received, 0u);
		ASSERT_LE(*received, buffer.size());
		received_bytes += *received;
	}
	ASSERT_GT(received_bytes, 0u);
	EXPECT_EQ(written.error().code, std::make_error_code(std::errc::resource_unavailable_try_again));
	EXPECT_EQ(written.error().bytes_written, received_bytes);
}

TEST_F(FIFO, SetBlockingBeforeOpenReturnsBadFileDescriptor){
    Fifo writer{{.write = true}};
    auto result = writer.set_blocking();
    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error(), std::make_error_code(std::errc::bad_file_descriptor));
}

TEST_F(FIFO, WriteAfterReaderClosedReturnsBrokenPipe){
    ASSERT_TRUE(ignore_sigpipe());
    Fifo reader{{.read = true, .owner = true}};
    Fifo writer{{.write = true}};
    ASSERT_NO_FATAL_FAILURE(OpenNonblockingPair(reader, writer));
    ASSERT_TRUE(reader.close_channel().has_value());
    const auto written = writer.write_to_channel("x");
    ASSERT_FALSE(written.has_value());
    EXPECT_EQ(written.error().code, std::make_error_code(std::errc::broken_pipe));
    EXPECT_EQ(written.error().bytes_written, 0u);
}

int main(int argc, char* argv[]) {
	testing::InitGoogleTest(&argc, argv);
	if (!define_sigint_behavior()) {
		return 1;
	}
	if (!ignore_sigpipe())
	    return 1;
	return RUN_ALL_TESTS();
}
