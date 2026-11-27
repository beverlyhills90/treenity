*This project has been created as part of the 42 curriculum by ypopovyc, oldanyli.*

# treenity

## Description

treenity is a Kafka-inspired local message queue written in C++23. Producers publish
`key:value` messages to named topics. Subscribers receive messages that match a key prefix.
The server keeps topic history in memory until shutdown. Subscribers can start at an explicit
offset, resume from their last committed offset for the same topic, or start at zero.

## Instructions

Use Make, Ninja 1.11 or newer, and CMake 4.4.3 or 4.4.4 for `import std`. On Linux, use
GCC 16 as in CI. On macOS, install the Xcode Command Line Tools and Homebrew LLVM
(`brew install llvm`). The first build downloads GoogleTest 1.17.0 and nlohmann/json 3.12.0.
From the repository root, build both executables and start the server.

```sh
make
./server
```

In a second terminal, paste this block and enter the FIFO path printed by the server.

```sh
(
    printf 'Paste the server FIFO path and press Enter: '
    IFS= read -r fifo &&
        ./client "$fifo" create events &&
        printf '%s\n' 'user.created:Ada' 'order.placed:42' | ./client "$fifo" produce events &&
        ./client "$fifo" subscribe events demo --prefix user. --offset 0
)
```

The subscriber replays `user.created:Ada` and waits for new matches. Press Ctrl+C in each
terminal to stop the subscriber, then the server. Use `list` for topic names and
`info <client-id>` for subscriber metadata.

## Architecture

The main thread polls the request FIFO, decodes frames, and dispatches commands. One worker
per topic serializes publishes, subscription changes, and replay while other topics can
progress independently. The worker owns its trie and appends to its journal. It queues the
subscription response and matching history before live messages. The handler waits for
subscription changes through a promise and future.

Command and delivery queues use `std::mutex` and `std::condition_variable`. The client map
and journals use `std::shared_mutex` for concurrent reads and exclusive writes. Dedicated
`Sender` threads handle timed FIFO writes so topic workers can continue during a slow write.

## IPC Choice

Named pipes work on Linux and macOS. Clients find the server by its filesystem path,
and the server waits for input with `poll`. Each FIFO is a one-way byte stream. A type byte
and a four-byte little-endian payload length mark each frame.

Clients send requests to `/tmp/treenity.server.<pid>`. An exclusive `flock` on its companion
file prevents writes from interleaving above `PIPE_BUF`. Each client creates a reply FIFO
and includes its path in requests that expect a reply. The server sends `RESPONSE` and `MSG` there.
During shutdown, a `SHUTDOWN` frame wakes subscribers. `COMMIT` and `DISCONNECT` travel
through the request FIFO.

## Data Structures

The custom `HashMap<SubscriberCard>` indexes clients' topics, offsets, prefixes, and reply
channels by ID. It hashes IDs with 64-bit FNV-1a modulo the bucket count. Collisions use
separate chaining in array buckets that start with four slots and double when full.
Removal fills the vacant slot with the last entry. The table starts with 16 buckets and
doubles and rehashes at a load factor of one to keep average lookups fast.

A trie lets subscribers share prefix paths. The worker follows the message key and collects
subscriber IDs at every visited node. The root holds empty-prefix subscribers, who match
every key. Lookup follows one path and stops at the first missing edge.

## Testing

Run `make test` for the full suite, as in Linux CI. With Homebrew LLVM 22.1.8 on Intel macOS,
the default Debug build can fail to link `test_ipc_paths` and `test_request_sender`.
Adding `-O1` fixed linking locally.

For the prefix-matching tests, build `testserv` and filter its CTest cases. GoogleTest
covers exact and partial matches, non-matches, nested and empty prefixes, empty tries,
removal, and randomized comparisons against `starts_with`. [tests/test_trie.cpp](tests/test_trie.cpp)

```sh
make build/build.ninja
cmake --build build --target testserv
ctest --test-dir build -R '^TrieTest[.]' --output-on-failure --no-tests=error
```

## Resources

- FIFO behavior and atomic writes. [fifo(7)](https://man7.org/linux/man-pages/man7/fifo.7.html), [pipe(7)](https://man7.org/linux/man-pages/man7/pipe.7.html)
- Kafka topics and offsets, C++ module builds, and unit testing. [Apache Kafka](https://kafka.apache.org/documentation/), [CMake](https://cmake.org/cmake/help/v4.4/manual/cmake-cxxmodules.7.html), [GoogleTest](https://google.github.io/googletest/)
- Wire format and protocol proposal, plus contribution history. [PROTOCOL.md](PROTOCOL.md), [DEFENSE.md](DEFENSE.md)

The team designed and implemented the server and client. Claude Code drafted most unit
tests from team specifications. The team reviewed them and used them to find bugs. Claude
Code flagged bugs and races, explained FIFO semantics, C++ modules, and protocol and
shutdown trade-offs, and applied a few small fixes at the team's request. The team wrote
most fixes. Claude Code also helped with Make and CMake setup, sanitizer targets,
end-to-end checks with the provided test binaries, and the first README draft. The team
checked that draft against the code. Codex revised this README against the subject,
contribution notes, and implementation, and checked the commands.
