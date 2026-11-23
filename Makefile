CXXFLAGS   := -fsanitize=address,undefined
# ThreadSanitizer cannot be combined with ASan, so `make tsan` uses its own build dir.
# No UBSan here: with GCC its runtime makes TSan report a false data race,
# and `make test` already runs UBSan.
TSAN_FLAGS := -fsanitize=thread -O1
BUILD_TYPE := Debug

# The compiler is picked from the OS, so every rule uses the same one
# and the CMake cache in build/ never gets mixed:
#   macOS -> Homebrew LLVM clang (Apple clang has no `import std`)
#   Linux -> GCC
GCC_CXX ?= g++

ifeq ($(shell uname -s),Darwin)
    BREW_PREFIX := $(shell brew --prefix 2>/dev/null)
    # LLVM may live in a different Homebrew than the `brew` on PATH
    # (e.g. ~/.brew for tools, /opt/homebrew for llvm), so check them all.
    LLVM_PREFIXES := $(BREW_PREFIX) /opt/homebrew /usr/local
    LLVM ?= $(firstword $(wildcard $(foreach p,$(LLVM_PREFIXES),$(p)/opt/llvm/bin/clang++ $(p)/opt/llvm@22/bin/clang++ $(p)/opt/llvm@21/bin/clang++)))
    LLVM := $(patsubst %/bin/clang++,%,$(LLVM))
    ifeq ($(LLVM),)
        $(warning Homebrew LLVM not found: run `brew install llvm` or pass LLVM=/path/to/llvm)
    endif
    COMPILER_FLAGS = -DCMAKE_CXX_COMPILER=$(LLVM)/bin/clang++ \
        -DCMAKE_CXX_STDLIB_MODULES_JSON=$(LLVM)/lib/c++/libc++.modules.json \
        -DCMAKE_OSX_SYSROOT="$(shell xcrun --sdk macosx --show-sdk-path)" \
        -DCMAKE_EXE_LINKER_FLAGS="-L$(LLVM)/lib/c++ -Wl,-rpath,$(LLVM)/lib/c++"
else
    COMPILER_FLAGS = -DCMAKE_CXX_COMPILER=$(GCC_CXX)
endif

all: build/build.ninja
	cmake --build build
	mv build/server .
	mv build/client .

server: build/build.ninja
	cmake --build build --target server
	mv build/server .

validation: build/build.ninja
	cmake --build build --target validation_core

.PHONY: validation

build/build.ninja: CMakeLists.txt Makefile
	cmake -S . -B build -G Ninja \
	    -DCMAKE_BUILD_TYPE=$(BUILD_TYPE) \
	    -DCMAKE_CXX_FLAGS="$(CXXFLAGS)" \
	    $(COMPILER_FLAGS)

clean:
	rm -rf build build-tsan

fclean: clean
	rm -f server client

re:
	$(MAKE) fclean
	$(MAKE) all

test: build/build.ninja
	cmake --build build --target testserv testhashmap testfifo test_frame test_frame_dispatcher test_topic_registry test_subscriber_sender test_delivery test_logger test_command_handler test_sender_owner test_topic_unsubscribe test_ipc_paths test_request_sender test_lock_file test_client_args test_reply_fifo
	ctest --test-dir build --output-on-failure --no-tests=error

test-hashmap: build/build.ninja
	cmake --build build --target testhashmap
	./build/testhashmap

test-fifo: build/build.ninja
	cmake --build build --target testfifo
	ctest --test-dir build --output-on-failure --no-tests=error -R '^FIFO[.]'

test-frame-parser: build/build.ninja
	cmake --build build --target test_frame
	ctest --test-dir build --output-on-failure --no-tests=error -R '^FrameParser[.]'

test-frame-dispatcher: build/build.ninja
	cmake --build build --target test_frame_dispatcher
	ctest --test-dir build --output-on-failure --no-tests=error -R '^FrameDispatcher[.]'

test-topic-registry: build/build.ninja
	cmake --build build --target test_topic_registry
	ctest --test-dir build --output-on-failure --no-tests=error -R '^TopicRegistry[.]'

test-command-handler: build/build.ninja
	cmake --build build --target test_command_handler
	ctest --test-dir build --output-on-failure --no-tests=error -R '^CommandHandler[.]'

test-sender-owner: build/build.ninja
	cmake --build build --target test_sender_owner
	ctest --test-dir build --output-on-failure --no-tests=error -R '^SenderOwner[.]'

test-ipc-paths: build/build.ninja
	cmake --build build --target test_ipc_paths
	ctest --test-dir build --output-on-failure --no-tests=error -R '^IpcPaths[.]'

test-request-sender: build/build.ninja
	cmake --build build --target test_request_sender
	ctest --test-dir build --output-on-failure --no-tests=error -R '^RequestSender[.]'

test-lock-file: build/build.ninja
	cmake --build build --target test_lock_file

test-client-args: build/build.ninja
	cmake --build build --target test_client_args

test-reply-fifo: build/build.ninja
	cmake --build build --target test_reply_fifo
	ctest --test-dir build --output-on-failure --no-tests=error -R '^LockFile[.]'

test-topic-unsubscribe: build/build.ninja
	cmake --build build --target test_topic_unsubscribe
	ctest --test-dir build --output-on-failure --no-tests=error -R '^Unsubscribe[.]'

build-tsan/build.ninja: CMakeLists.txt Makefile
	cmake -S . -B build-tsan -G Ninja \
	    -DCMAKE_BUILD_TYPE=$(BUILD_TYPE) \
	    -DCMAKE_CXX_FLAGS="$(TSAN_FLAGS)" \
	    $(COMPILER_FLAGS)

tsan: build-tsan/build.ninja
	cmake --build build-tsan --target testserv testhashmap testfifo test_frame test_frame_dispatcher test_topic_registry test_subscriber_sender test_delivery test_logger test_command_handler test_sender_owner test_topic_unsubscribe test_ipc_paths test_request_sender test_lock_file test_client_args test_reply_fifo
	ctest --test-dir build-tsan --output-on-failure --no-tests=error

# old names, kept so `make mac` / `make re-mac` still work
mac: all
re-mac: re

.PHONY: all server mac clean fclean re re-mac test test-hashmap test-fifo test-frame-parser test-frame-dispatcher test-topic-registry test-command-handler test-sender-owner test-topic-unsubscribe test-ipc-paths test-request-sender test-lock-file test-client-args test-reply-fifo tsan
