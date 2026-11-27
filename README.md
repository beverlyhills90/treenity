*This project has been created as part of the 42 curriculum by ypopovyc, oldanyli.*

# treenity

## Description

treenity is a small message queue in the spirit of Kafka, written in C++23.
One **server** process keeps named **topics**. A **producer** appends
`key:value` messages to a topic, and every **consumer** subscribed to that
topic receives the messages whose key starts with its prefix. Each topic keeps
its full history in memory until the server shuts down, so a consumer can
start from offset 0, resume from the last offset it committed, or ask for any
offset.

All processes talk through named pipes (FIFOs) using a small binary protocol
(see [PROTOCOL.md](PROTOCOL.md)). One `client` executable provides every
user command:

| Command | What it does |
|---------|--------------|
| `create <topic>` | creates a topic |
| `list` | prints all topic names, comma-separated |
| `produce <topic> [--raw]` | sends messages from stdin to the topic |
| `subscribe <topic> <name> [--prefix p] [--offset n] [--raw]` | receives matching messages until Ctrl+C or server shutdown |
| `info <name>` | prints a client's server-side metadata as JSON |

## Instructions

### Requirements

- Make, Ninja 1.11 or newer, and CMake 4.4 (CI uses 4.4.3).
  `CMakeLists.txt` declares 3.28 as the minimum, but the experimental
  `import std` switch it sets is tied to the CMake version and only matches
  CMake 4.4.
- A compiler with C++23 modules and `import std`:
  - Linux: GCC 16, as in CI (GCC 15 crashes building the std module with
    UBSan).
  - macOS: Xcode Command Line Tools and Homebrew LLVM (`brew install llvm`);
    Apple clang cannot `import std`.
- Internet access on the first configure: CMake downloads GoogleTest 1.17.0
  and nlohmann/json 3.12.0.

### Build

```sh
make            # builds ./server and ./client (Debug, ASan + UBSan)
make re         # full rebuild
make clean      # removes the build directories and the binaries
make BUILD_TYPE=Release SANITIZERS=   # optimised build without sanitizers
```

The Makefile picks the compiler from the OS, so the same commands work on
Linux and macOS.

### Run

```sh
./server
# /tmp/treenity.server.1337          <- IPC identifier, printed on stdout

./client /tmp/treenity.server.1337 create user_events
./client /tmp/treenity.server.1337 subscribe user_events client0 --prefix user.create &
printf 'user.create:{"user":"reach"}\nuser.delete:{"user":"froz"}\n' \
    | ./client /tmp/treenity.server.1337 produce user_events
./client /tmp/treenity.server.1337 info client0
```

The same demo without typing the path by hand: start `./server`, then paste
this block into a second terminal and enter the FIFO path the server printed.

```sh
(
    printf 'Paste the server FIFO path and press Enter: '
    IFS= read -r fifo &&
        ./client "$fifo" create events &&
        printf '%s\n' 'user.created:Ada' 'order.placed:42' | ./client "$fifo" produce events &&
        ./client "$fifo" subscribe events demo --prefix user. --offset 0
)
```

The subscriber replays `user.created:Ada` and waits for new matches. Press
Ctrl+C in each terminal to stop the subscriber, then the server.

- **Text mode** (default): the producer reads one `key:value` per line; the
  key ends at the first `:`. The consumer prints `key:value` lines.
- **Raw mode** (`--raw`): the producer reads records
  `[keysize u32][key][valuesize u32][value]`, and the consumer writes
  `[offset u32][keysize u32][key][valuesize u32][value]`. All integers are
  little-endian. A partial record at end of input is an error (exit code 1).
- Key plus value may be at most 1024 bytes.
- Results go to stdout; logs and errors go to stderr.

### Exit codes

| Code | Meaning |
|------|---------|
| 0 | success, including Ctrl+C on a consumer and server shutdown |
| 1 | bad arguments, bad IPC identifier, cannot reach the server |
| 2 | topic error: topic not found, topic already exists, client not found, client name already active |
| 3 | IPC error: the server disappeared or sent an invalid reply |

## Architecture

```
 client ──request──▶ server FIFO ──▶ main thread ──▶ command handler
                                                       │
                     reply FIFO ◀── Sender thread ◀────┤ (RESPONSE)
                                                       ▼
                                             topic thread (one per topic)
                                                       │ trie lookup
 subscriber ◀── subscriber FIFO ◀── Sender thread ◀────┘ (MSG frames)
```

### Threads

- **Main thread.** It polls the server FIFO, splits the bytes into frames
  (`frame_parser`) and runs each request in the command handler. Requests are
  handled one at a time, so the topic registry and request ordering need no
  extra lock.
- **One worker thread per topic** (`Topic`), so topics progress
  independently of each other. It owns its prefix trie and is the only writer
  of the topic's journal. Every change to a topic arrives as a
  command in the topic's queue: `Produce`, `Subscribe`, `Unsubscribe`. Because
  one thread handles them in order, a subscribe and a produce never interleave:
  history replay for a new subscriber runs inside the `Subscribe` command, so
  the subscriber gets `RESPONSE`, then the whole history, then live messages,
  with no gap and no duplicate.
- **One Sender thread per FIFO we write to** (`Sender`): one per active
  subscriber and one per pending reply. The topic thread only puts a ready
  frame into the Sender's queue; the Sender does the blocking `write` with a
  600 ms timeout. A slow or dead consumer therefore never blocks a topic or
  the main thread. When a write fails, the Sender closes its queue, and the
  topic removes that subscriber from the trie on its next send.
- **SenderOwner thread.** It owns every `Sender` and destroys the ones whose
  queue was closed, so no other thread joins a Sender thread.

### Synchronization

- **Queues between threads** (`chan::Channel`): a `std::queue` guarded by a
  `std::mutex` and a `std::condition_variable`. `close()` wakes every waiting
  reader, and `receive()` returns `nullopt` once the queue is closed and empty.
  This is how every worker thread is told to stop.
- **Client metadata** (`HashMap`) is shared by the main thread and the topic
  threads. It is guarded by a `std::shared_mutex`: lookups take a shared lock,
  insert, update and remove take an exclusive lock.
- **Topic journal** (`msg::Journal`): the topic thread appends under an
  exclusive lock; history reads use a shared lock.
- **Waiting for a topic.** The command handler hands `Subscribe` and
  `Unsubscribe` to the topic thread with a `std::promise` and waits on the
  future, so it never touches the trie itself.
- **Several clients writing to the server FIFO.** Each client takes an
  exclusive `flock` on `<server fifo>.lock` before writing a request, so
  request frames never interleave even when they are larger than `PIPE_BUF`.

### Shutdown

On SIGINT or SIGTERM the server stops accepting requests except `COMMIT`,
closes every topic queue and joins the topic threads, then closes every
Sender queue. A subscriber's Sender writes a final `SHUTDOWN` frame before it
exits, so a blocked consumer wakes up and exits with code 0. The server waits
at most 5 seconds for this, then removes its FIFOs and lock file and exits.

## IPC Choice

We use **named pipes (FIFOs)**.

- **Why FIFOs.** They are plain files in `/tmp`, so any process can find
  the server from the path printed on startup, and the same path is a natural
  IPC identifier. They work the same way on Linux and macOS; POSIX message
  queues are not available on macOS. They carry a byte stream of any length,
  while System V and POSIX queues limit the message size. Blocking reads
  together with `poll` give a simple event loop without busy waiting.
- **Limits.** A FIFO has no message boundaries, so we add our own framing:
  `[type u8][len u32 LE][payload]`. A write is atomic only up to `PIPE_BUF`
  bytes (512 on macOS), so several writers need the `flock` described above.
  A FIFO is one-way, and a reader sees EOF once the last writer closes.
- **Bidirectional communication.** It uses one FIFO per direction:
  - the server owns one request FIFO, `/tmp/treenity.server.<pid>`, which
    all clients write to. The server keeps its own write end open too, so it
    does not see EOF between clients;
  - each client creates its own reply FIFO, `<server fifo>.<client pid>`,
    and puts its path into every request. The server opens it for writing
    to send `RESPONSE` frames and, for a subscriber, the `MSG` stream and
    the final `SHUTDOWN`;
  - a subscriber sends `COMMIT` (after each message) and `DISCONNECT` (on
    Ctrl+C) through the request FIFO, like any other request.

## Data Structures

### Client metadata: hand-written hash map

`src/hash_map` stores one card per client name (topic, committed offset,
prefix, reply FIFO path, Sender queue).

- **Hash:** FNV-1a 64-bit over the client name; the index is
  `hash % capacity`.
- **Collisions are resolved by separate chaining.** Each slot is a `Bucket`, a
  small growable array of entries (initial size 4, doubled when full). A
  bucket keeps its entries packed at the front, so lookups stop at the first
  empty entry, and removal moves the last entry into the freed slot.
- **Growth:** the table starts with 16 buckets and doubles when the number of
  clients reaches the number of buckets (load factor 1); every entry is then
  rehashed. Lookup and insert stay O(1) on average.
- **Thread safety:** a `std::shared_mutex`, as described in Architecture.

Why: client names are short strings, FNV-1a is simple and spreads them well,
and chaining keeps removal simple: no tombstones, unlike open addressing.

### Prefix matching: trie

Each topic has its own trie (`src/server/trie.ixx`). A node holds one
character, its children, and the names of the subscribers whose prefix ends at
this node.

- **subscribe** walks the prefix and creates the missing nodes;
- **delivery** walks the message key from the root and collects the
  subscribers of every node it passes. Each of them has a prefix of the key,
  so lookup costs O(key length) plus the number of matches, however many
  subscribers there are;
- **unsubscribe** removes the name and then deletes nodes that became empty,
  up to the root;
- the empty prefix is stored on the root, so wildcard subscribers are added
  to the delivery list straight away, without walking the trie.

Why: prefix matching is exactly a walk down a trie, and many consumers can
share a prefix (they share a node). A hash table of prefixes would have to
probe every prefix length of each key; a sorted tree would need range scans.
The trie is only used by its topic thread, so it needs no lock.

## Testing

Unit tests use GoogleTest and run under CTest.

```sh
make test       # Debug build with ASan + UBSan, builds and runs every test
make tsan       # the same tests under ThreadSanitizer (separate build-tsan/)
make test-lock-file   # builds and runs one test executable (test_lock_file)
```

The prefix-matching tests on their own:

```sh
make test-server   # builds testserv (trie, topic, protocol tests) and runs it
ctest --test-dir build -R '^TrieTest[.]' --output-on-failure --no-tests=error
```

With Homebrew LLVM 22.1.8 on Intel macOS, the default Debug build can fail to
link `test_ipc_paths` and `test_request_sender`; adding `-O1`
(`make test SANITIZERS="-fsanitize=address,undefined -O1"`) fixed it locally.

Prefix-matching tests live in `tests/test_trie.cpp`. They are built into the
`testserv` executable, which links `server_core`, and are registered with
`gtest_discover_tests`. They cover:

- exact match, prefix match and no match;
- a key shorter than the prefix, and nested prefixes;
- the empty prefix receiving every message, alone and mixed with other
  prefixes;
- an empty trie;
- removal: one client, a parent prefix, everyone, a prefix that does not
  exist, a client that does not exist; plus inserting the same subscriber
  twice;
- a large random test with a fixed seed. It compares the trie against a
  brute-force `starts_with` check over many random prefixes and keys.

Delivery through a real topic (trie + journal + Sender) is covered by
`tests/test_topic.cpp` and `tests/test_delivery.cpp`. The other tests cover
the hash map, frame parsing, the protocol, FIFOs, the command handler and the
client argument parser.

## Resources

- [`fifo(7)`](https://man7.org/linux/man-pages/man7/fifo.7.html),
  [`pipe(7)`](https://man7.org/linux/man-pages/man7/pipe.7.html) (`PIPE_BUF`
  and atomic writes), [`poll(2)`](https://man7.org/linux/man-pages/man2/poll.2.html),
  [`flock(2)`](https://man7.org/linux/man-pages/man2/flock.2.html),
  [`sigaction(2)`](https://man7.org/linux/man-pages/man2/sigaction.2.html)
- [Apache Kafka documentation: topics, offsets, consumer commits](https://kafka.apache.org/documentation/)
- [cppreference: C++ modules](https://en.cppreference.com/w/cpp/language/modules),
  [`std::condition_variable`](https://en.cppreference.com/w/cpp/thread/condition_variable),
  [`std::shared_mutex`](https://en.cppreference.com/w/cpp/thread/shared_mutex),
  [`std::expected`](https://en.cppreference.com/w/cpp/utility/expected)
- [Trie (Wikipedia)](https://en.wikipedia.org/wiki/Trie),
  [FNV hash (Wikipedia)](https://en.wikipedia.org/wiki/Fowler%E2%80%93Noll%E2%80%93Vo_hash_function)
- [GoogleTest user guide](https://google.github.io/googletest/),
  [CMake: `import std`](https://www.kitware.com/import-std-in-cmake-3-30/),
  [CMake: C++ modules](https://cmake.org/cmake/help/v4.4/manual/cmake-cxxmodules.7.html)
- In this repository: [PROTOCOL.md](PROTOCOL.md) (wire format and protocol
  proposal), [DEFENSE.md](DEFENSE.md) (contribution history)

### How AI was used

We used Claude (Claude Code) as an assistant:

- **Tests:** it wrote most of the unit tests in `tests/` from our descriptions
  of the expected behaviour; we reviewed them and used them to find bugs.
- **Review:** it reviewed our code in `src/` and pointed out bugs and races
  (file and line plus the problem); we wrote most fixes ourselves, and it
  applied a few small ones on our explicit request.
- **Explanations:** FIFO semantics (EOF, `PIPE_BUF`, `O_NONBLOCK`), C++
  modules, and protocol and shutdown design trade-offs.
- **Build and tooling:** Makefile and CMake setup (compiler detection,
  sanitizer builds, test targets) and end-to-end checks against the provided
  test binaries.
- **Documentation:** a draft of this README, which we checked against the code.
  Codex (OpenAI) then revised it against the subject, our contribution notes
  and the implementation, and checked the commands.

The design and the server and client code in `src/` are ours.
