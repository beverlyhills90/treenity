module;
#include <csignal>
#include <cstddef>
#include <system_error>
import std;

export module sigint_handler;

volatile sig_atomic_t stop_requested = 0;

void handle_interrupt(int){
		stop_requested = 1;
	}

export int define_sigint_behavior(){
		struct sigaction action{};
		action.sa_handler = handle_interrupt;
		sigemptyset(&action.sa_mask);
		action.sa_flags = 0;

		if (sigaction(SIGINT, &action, nullptr) == -1){
			auto error = std::error_code{
				errno, std::generic_category()
			};

		std::println(std::cerr, "sigaction:{}", error.message());
		return 0;
		}
		return 1;
	}

