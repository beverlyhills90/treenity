module;
#include <cerrno>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

export module lock_file;
import std;

export std::string lock_path_for(std::string_view main_fifo){	
	return std::format("{}.lock",main_fifo);
}

export class LockFile{
	std::string created_path;
public:
    LockFile() = default;
    LockFile (const LockFile&) = delete;
    LockFile (LockFile&&) = delete;
    LockFile& operator=(const LockFile&)=delete;
	std::expected<void, std::error_code> create(const std::string& main_fifo){
		if(!created_path.empty())
		    return std::unexpected(std::make_error_code(std::errc::operation_not_permitted));
		auto path = lock_path_for(main_fifo);
		int fd = open(path.c_str(), O_CREAT | O_EXCL | O_WRONLY, 0600);
		if (fd == -1)
		    return std::unexpected(std::error_code{errno, std::generic_category()});
		fchmod(fd, 0600);
		close(fd);
		created_path = path;
		return  {};
		
	}

	const std::string& path() const{
		return created_path;
	}
	~LockFile(){
	    if (!created_path.empty())
	        unlink(created_path.c_str());
	}
};
