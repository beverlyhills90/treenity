#include <gtest/gtest.h>
#include <cerrno>
#include <stdlib.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
import std;
import ipc_paths;


namespace {

class IpcPathsTest : public testing::Test{
protected:
	std::filesystem::path directory;

	void SetUp() override{
		std::error_code error;
		const auto root = std::filesystem::temp_directory_path(error);
		ASSERT_FALSE(error) << error.message();
		std::string pattern = (root / "treenity-ipc-paths-XXXXXX").string();
		const auto created = mkdtemp(pattern.data());
		ASSERT_NE(created, nullptr) << std::error_code(errno, std::generic_category()).message();
		directory = created;
	}

	void TearDown() override{
		std::error_code error;
		std::filesystem::remove_all(directory, error);
		EXPECT_FALSE(error) << error.message();
	}

	std::string make_fifo(const std::string& name){
		const auto path = (directory / name).string();
		EXPECT_EQ(mkfifo(path.c_str(), 0600), 0) << std::error_code(errno, std::generic_category()).message();
		return path;
	}

	std::string make_regular_file(const std::string& name){
		const auto path = (directory / name).string();
		std::ofstream{path} << "data";
		EXPECT_TRUE(std::filesystem::is_regular_file(path));
		return path;
	}

	static bool exists(const std::string& path){
		std::error_code error;
		return std::filesystem::exists(std::filesystem::symlink_status(path, error));
	}
};

}

TEST_F(IpcPathsTest, StartsEmpty){
	IpcPaths paths;
	EXPECT_EQ(paths.size(), 0u);
	EXPECT_FALSE(paths.contains((directory / "reply").string()));
	EXPECT_EQ(paths.remove_all(), 0u);
}

TEST_F(IpcPathsTest, RemovesRememberedFifos){
	const auto first = make_fifo("first");
	const auto second = make_fifo("second");
	IpcPaths paths;
	paths.add(first);
	paths.add(second);
	EXPECT_EQ(paths.size(), 2u);
	EXPECT_TRUE(paths.contains(first));
	EXPECT_TRUE(paths.contains(second));

	EXPECT_EQ(paths.remove_all(), 2u);
	EXPECT_FALSE(exists(first));
	EXPECT_FALSE(exists(second));
}

TEST_F(IpcPathsTest, KeepsFifosThatWereNotAdded){
	const auto added = make_fifo("added");
	const auto other = make_fifo("other");
	IpcPaths paths;
	paths.add(added);

	EXPECT_EQ(paths.remove_all(), 1u);
	EXPECT_FALSE(exists(added));
	EXPECT_TRUE(exists(other));
}

TEST_F(IpcPathsTest, SamePathIsStoredOnce){
	const auto path = make_fifo("reply");
	IpcPaths paths;
	paths.add(path);
	paths.add(path);
	paths.add(path);
	EXPECT_EQ(paths.size(), 1u);
	EXPECT_EQ(paths.remove_all(), 1u);
}

TEST_F(IpcPathsTest, PathAlreadyRemovedByItsClientIsSkipped){
	const auto path = make_fifo("reply");
	IpcPaths paths;
	paths.add(path);
	ASSERT_EQ(unlink(path.c_str()), 0);

	EXPECT_EQ(paths.remove_all(), 0u);
}

TEST_F(IpcPathsTest, MissingPathDoesNotStopTheOthers){
	const auto gone = make_fifo("gone");
	const auto left = make_fifo("left");
	IpcPaths paths;
	paths.add(gone);
	paths.add(left);
	ASSERT_EQ(unlink(gone.c_str()), 0);

	EXPECT_EQ(paths.remove_all(), 1u);
	EXPECT_FALSE(exists(left));
}

TEST_F(IpcPathsTest, RegularFileIsNotRemoved){
	const auto file = make_regular_file("not_a_fifo");
	const auto fifo = make_fifo("reply");
	IpcPaths paths;
	paths.add(file);
	paths.add(fifo);

	EXPECT_EQ(paths.remove_all(), 1u);
	EXPECT_TRUE(exists(file));
	EXPECT_FALSE(exists(fifo));
}

TEST_F(IpcPathsTest, DirectoryIsNotRemoved){
	const auto dir = (directory / "subdir").string();
	ASSERT_TRUE(std::filesystem::create_directory(dir));
	IpcPaths paths;
	paths.add(dir);

	EXPECT_EQ(paths.remove_all(), 0u);
	EXPECT_TRUE(std::filesystem::is_directory(dir));
}

TEST_F(IpcPathsTest, SymlinkToFifoIsNotFollowedOrRemoved){
	const auto target = make_fifo("target");
	const auto link = (directory / "link").string();
	ASSERT_EQ(symlink(target.c_str(), link.c_str()), 0);
	IpcPaths paths;
	paths.add(link);

	EXPECT_EQ(paths.remove_all(), 0u);
	EXPECT_TRUE(exists(link));
	EXPECT_TRUE(exists(target));
}

TEST_F(IpcPathsTest, RemoveAllForgetsThePaths){
	const auto path = make_fifo("reply");
	IpcPaths paths;
	paths.add(path);
	ASSERT_EQ(paths.remove_all(), 1u);
	EXPECT_EQ(paths.size(), 0u);
	EXPECT_FALSE(paths.contains(path));

	make_fifo("reply");
	EXPECT_EQ(paths.remove_all(), 0u);
	EXPECT_TRUE(exists(path));
}

TEST_F(IpcPathsTest, DestructorRemovesRememberedFifos){
	const auto path = make_fifo("reply");
	{
		IpcPaths paths;
		paths.add(path);
	}
	EXPECT_FALSE(exists(path));
}

TEST_F(IpcPathsTest, FifoOpenByItsReaderIsStillRemoved){
	const auto path = make_fifo("reply");
	const int fd = open(path.c_str(), O_RDONLY | O_NONBLOCK);
	ASSERT_NE(fd, -1) << std::error_code(errno, std::generic_category()).message();
	IpcPaths paths;
	paths.add(path);

	EXPECT_EQ(paths.remove_all(), 1u);
	EXPECT_FALSE(exists(path));
	close(fd);
}

TEST_F(IpcPathsTest, ConcurrentAddsAreAllKept){
	constexpr int threads = 4;
	constexpr int per_thread = 500;
	IpcPaths paths;
	{
		std::vector<std::jthread> workers;
		for (int t = 0; t < threads; ++t){
			workers.emplace_back([&paths, t, this]{
				for (int i = 0; i < per_thread; ++i){
					paths.add((directory / std::format("t{}_{}", t, i)).string());
					paths.add((directory / "shared").string());
				}
			});
		}
	}
	EXPECT_EQ(paths.size(), static_cast<std::size_t>(threads * per_thread + 1));
	EXPECT_EQ(paths.remove_all(), 0u);
}
