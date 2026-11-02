#include <cerrno>
#include <stdlib.h>
#include <gtest/gtest.h>

import std;
import fifo;
import sigint_handler;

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

	const auto duplicate = channel.create_channel(path);
	ASSERT_FALSE(duplicate.has_value());
	EXPECT_EQ(duplicate.error(), std::make_error_code(std::errc::file_exists));
	EXPECT_TRUE(std::filesystem::is_fifo(path));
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

int main(int argc, char* argv[]) {
	testing::InitGoogleTest(&argc, argv);
	if (!define_sigint_behavior()) {
		return 1;
	}
	return RUN_ALL_TESTS();
}
