#include <gtest/gtest.h>
#include <cerrno>
#include <fcntl.h>
#include <stdlib.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>
import std;
import lock_file;

// TODO 1.2 (PROTOCOL.md:319-321, 333-335): the server creates the regular file
// "<main_fifo>.lock" (0600) next to its main FIFO and removes it on exit.
// Clients flock it to take turns writing frames (module request_sender).
//
// API under test (module lock_file, src/fifo/lock_file.ixx, part of fifo_core,
// shared by the server and the client):
//   std::string lock_path_for(std::string_view main_fifo);   // main_fifo + ".lock"
//   class LockFile {                     // not copyable, not movable
//       std::expected<void, std::error_code> create(const std::string& main_fifo);
//                                        // new empty file, mode exactly 0600;
//                                        // an existing file is an error (EEXIST)
//                                        // and is left alone; a second create()
//                                        // on the same object is an error
//       const std::string& path() const; // empty until create() succeeded
//       ~LockFile();                     // removes only the file this object created
//   };

namespace {

std::error_code errno_code(){
	return {errno, std::generic_category()};
}

class LockFileTest : public testing::Test{
protected:
	std::filesystem::path directory;
	std::string main_fifo;
	std::string lock_path;

	void SetUp() override{
		std::error_code error;
		const auto root = std::filesystem::temp_directory_path(error);
		ASSERT_FALSE(error) << error.message();
		std::string pattern = (root / "treenity-lock-file-XXXXXX").string();
		const auto created = mkdtemp(pattern.data());
		ASSERT_NE(created, nullptr) << errno_code().message();
		directory = created;
		main_fifo = (directory / "server").string();
		lock_path = main_fifo + ".lock";
	}

	void TearDown() override{
		std::error_code error;
		std::filesystem::remove_all(directory, error);
		EXPECT_FALSE(error) << error.message();
	}

	static std::string read_file(const std::string& path){
		std::ifstream in{path};
		return {std::istreambuf_iterator<char>{in}, std::istreambuf_iterator<char>{}};
	}
};

}

TEST(LockFile, LockPathIsMainFifoPlusLock){
	EXPECT_EQ(lock_path_for("/tmp/treenity.server.42"), "/tmp/treenity.server.42.lock");
}

TEST_F(LockFileTest, PathIsEmptyBeforeCreate){
	LockFile lock;
	EXPECT_TRUE(lock.path().empty());
}

TEST_F(LockFileTest, CreatesEmptyRegularFileNextToMainFifo){
	LockFile lock;
	const auto created = lock.create(main_fifo);
	ASSERT_TRUE(created.has_value()) << created.error().message();
	EXPECT_EQ(lock.path(), lock_path);
	EXPECT_TRUE(std::filesystem::is_regular_file(lock_path));
	EXPECT_EQ(std::filesystem::file_size(lock_path), 0u);
}

TEST_F(LockFileTest, OwnerOnlyPermissions){
	// With umask 0 the mode is exactly what create() asked for.
	const auto old_mask = umask(0);
	LockFile lock;
	const auto created = lock.create(main_fifo);
	umask(old_mask);
	ASSERT_TRUE(created.has_value()) << created.error().message();

	struct stat st{};
	ASSERT_EQ(stat(lock_path.c_str(), &st), 0) << errno_code().message();
	EXPECT_EQ(st.st_mode & 0777, 0600u);
}

TEST_F(LockFileTest, RemovedOnDestruction){
	{
		LockFile lock;
		ASSERT_TRUE(lock.create(main_fifo).has_value());
		ASSERT_TRUE(std::filesystem::exists(lock_path));
	}
	EXPECT_FALSE(std::filesystem::exists(lock_path));
}

TEST_F(LockFileTest, ExistingFileIsAnErrorAndIsKept){
	std::ofstream{lock_path} << "another server";
	{
		LockFile lock;
		const auto created = lock.create(main_fifo);
		ASSERT_FALSE(created.has_value());
		EXPECT_EQ(created.error(), std::make_error_code(std::errc::file_exists));
		EXPECT_TRUE(lock.path().empty());
	}
	// Not ours: neither truncated nor removed.
	ASSERT_TRUE(std::filesystem::exists(lock_path));
	EXPECT_EQ(read_file(lock_path), "another server");
}

TEST_F(LockFileTest, MissingDirectoryIsAnError){
	LockFile lock;
	const auto created = lock.create((directory / "missing" / "server").string());
	ASSERT_FALSE(created.has_value());
	EXPECT_EQ(created.error(), std::make_error_code(std::errc::no_such_file_or_directory));
}

TEST_F(LockFileTest, NothingIsRemovedWithoutCreate){
	std::ofstream{lock_path} << "keep";
	{
		LockFile lock;   // never created anything
	}
	EXPECT_TRUE(std::filesystem::exists(lock_path));
}

TEST_F(LockFileTest, SecondCreateIsAnErrorAndKeepsTheFirstFile){
	{
		LockFile lock;
		ASSERT_TRUE(lock.create(main_fifo).has_value());
		const auto other = (directory / "other").string();
		EXPECT_FALSE(lock.create(other).has_value());
		EXPECT_FALSE(std::filesystem::exists(other + ".lock"));
		EXPECT_EQ(lock.path(), lock_path);
		EXPECT_TRUE(std::filesystem::exists(lock_path));
	}
	EXPECT_FALSE(std::filesystem::exists(lock_path));
}

TEST_F(LockFileTest, ClientCanOpenAndLockIt){
	LockFile lock;
	ASSERT_TRUE(lock.create(main_fifo).has_value());

	const int fd = open(lock_path.c_str(), O_RDWR);
	ASSERT_NE(fd, -1) << errno_code().message();
	EXPECT_EQ(flock(fd, LOCK_EX | LOCK_NB), 0) << errno_code().message();
	close(fd);
}

TEST_F(LockFileTest, RemovedEvenWhileAClientHoldsTheLock){
	int fd = -1;
	{
		LockFile lock;
		ASSERT_TRUE(lock.create(main_fifo).has_value());
		fd = open(lock_path.c_str(), O_RDWR);
		ASSERT_NE(fd, -1) << errno_code().message();
		ASSERT_EQ(flock(fd, LOCK_EX), 0);
	}
	EXPECT_FALSE(std::filesystem::exists(lock_path));
	close(fd);
}

TEST_F(LockFileTest, AlreadyRemovedFileIsNotAnErrorOnDestruction){
	{
		LockFile lock;
		ASSERT_TRUE(lock.create(main_fifo).has_value());
		ASSERT_EQ(unlink(lock_path.c_str()), 0);
	}   // must not throw or crash
	EXPECT_FALSE(std::filesystem::exists(lock_path));
}

TEST_F(LockFileTest, DoesNotLeakDescriptors){
	const int before = open("/dev/null", O_RDONLY);
	ASSERT_NE(before, -1);
	close(before);
	for (int i = 0; i < 50; ++i){
		LockFile lock;
		ASSERT_TRUE(lock.create(main_fifo).has_value());
	}
	const int after = open("/dev/null", O_RDONLY);
	EXPECT_EQ(after, before);
	close(after);
}
