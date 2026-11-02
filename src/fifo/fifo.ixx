module;
#include <cstddef>
#include <print>
#include <sys/stat.h>
#include <unistd.h>
#include <fcntl.h>
import std;

export module fifo;


export struct Permissons{
	bool write = false;
	bool read = false;
	bool owner = false;
};

export class Fifo{
private:
	int fd;
	std::string id;
	Permissons perms;




public:
	Fifo(Permissons permissions):
		perms(permissions)
	{

	}

	int create_channel(const std::string& channel_name){
		int result = mkfifo(channel_name.c_str(), 0600);
		if (result == -1){
			return -1;
		}
		id = channel_name;
		std::println("Succesfully created channel: ", channel_name);
		return result;
	}

	int open_channel(const std::string& channel_name){
		if (perms.write){
			fd = open(channel_name.c_str(), O_WRONLY);
		}
		else if (perms.read){
			fd = open(channel_name.c_str(), O_RDONLY);
		}
		if (fd != -1){
			std::println("Succesfully opened channel:", channel_name);
		}
		return fd;
	}

	void close_channel(){
		if (!perms.owner){
			close(fd);
		}

	}

	void unlink_channel(){
		if (perms.owner){
			unlink(id.c_str());
		}
	}

	int write_to_channel(std::string_view input){
		if (!perms.write){
			return -1;
		}
		write(fd, input.data(), input.size());
		return 1;
	}

	int read_from_channel(){
		if (!perms.read){
			return -1;
		}
		char buffer[100];
		auto const& size = read(fd, buffer, sizeof(buffer));
		if (size > 0){
			std::cout << buffer << "\n";
		}
		if (size == 0){
			std::cout << size << "\n";
			return -1;
		}
		return 1;
	}
};
