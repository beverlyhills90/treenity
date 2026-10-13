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
LLVM    ?= /opt/homebrew/opt/llvm

ifeq ($(shell uname -s),Darwin)
    COMPILER_FLAGS = -DCMAKE_CXX_COMPILER=$(LLVM)/bin/clang++ \
        -DCMAKE_CXX_STDLIB_MODULES_JSON=$(LLVM)/lib/c++/libc++.modules.json
else
    COMPILER_FLAGS = -DCMAKE_CXX_COMPILER=$(GCC_CXX)
endif

all: build/build.ninja
	cmake --build build
	mv build/server .
	mv build/client .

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
	cmake --build build --target testserv
	ctest --test-dir build --output-on-failure --no-tests=error

build-tsan/build.ninja: CMakeLists.txt Makefile
	cmake -S . -B build-tsan -G Ninja \
	    -DCMAKE_BUILD_TYPE=$(BUILD_TYPE) \
	    -DCMAKE_CXX_FLAGS="$(TSAN_FLAGS)" \
	    $(COMPILER_FLAGS)

tsan: build-tsan/build.ninja
	cmake --build build-tsan --target testserv
	ctest --test-dir build-tsan --output-on-failure --no-tests=error

# old names, kept so `make mac` / `make re-mac` still work
mac: all
re-mac: re

.PHONY: all mac clean fclean re re-mac test tsan
