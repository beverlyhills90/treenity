# treenity protocol

This file describes the bytes that travel through the FIFOs between the
server and the clients, and the order in which they are exchanged.

The code lives in `src/common/`:

- `protocol_type.ixx`: one struct per frame type, each with `serialize()`
  and `deserialize()`;
- `protoRW.ixx` (module `readwrite`): `Writer` and `Reader`, see
  [Writer and Reader](#writer-and-reader);
- `protocol.ixx` (module `protocol`): `frame_dispatcher`, which picks the
  decoder from the frame's `type` byte.

## Channels

```
client ── request ──▶ /tmp/treenity.server.<server pid>     (one, shared by all clients)
client ◀── RESPONSE ── /tmp/treenity.server.<server pid>.<client pid>
subscriber ◀── RESPONSE, then MSG ... MSG, then SHUTDOWN ── the same reply FIFO
```

- **Request FIFO.** The server creates `/tmp/treenity.server.<pid>` and prints
  its path on stdout; this path is the IPC identifier passed to `client`.
  Every client writes its requests here.
- **Lock file.** Next to it the server creates the regular file
  `<request fifo>.lock`. It carries no data; clients `flock` it so that their
  frames never interleave (see [Several writers](#several-writers)).
- **Reply FIFO.** Each client process creates `<request fifo>.<client pid>`
  and puts that path into its requests as `reply_path`. The server opens it
  for writing to send `RESPONSE` frames. For a subscriber the same FIFO then
  carries the `MSG` stream and the final `SHUTDOWN`.

All FIFOs and the lock file are created with mode `0600`.

## Frame

Every message in every direction is one frame:

```
+--------+-------------------+---------------------------+
| type   | len               | payload                   |
| 1 byte | 4 bytes, unsigned | len bytes                 |
+--------+-------------------+---------------------------+
```

| Field     | Size    | Meaning                                         |
|-----------|---------|-------------------------------------------------|
| `type`    | 1 byte  | what the frame is, see [Frame types](#frame-types) |
| `len`     | 4 bytes | number of bytes in `payload` |
| `payload` | `len`   | the frame fields, in the order given below |

A reader reads `type` and `len` first, then exactly `len` more bytes. The next
frame starts right after the payload. A FIFO has no message boundaries, so a
single `read` may return part of a frame or several frames: both sides keep
the incomplete bytes until the rest arrives.

Every decoder checks that `len` matches the fields exactly: no missing bytes,
no bytes left over.

A request frame may be at most 8,192 bytes, including its five-byte header.
The server checks this limit as soon as the header arrives. The client rejects
an oversized request before writing it to the FIFO.

## Encoding of values

| Value       | Bytes | Encoding |
|-------------|-------|----------|
| `u8`        | 1     | the byte as is |
| `u32`       | 4     | unsigned, **little-endian**: least significant byte first |
| string      | 4 + n | a `u32` with the length `n`, then the `n` bytes |

Example: the `u32` value `0x01020304` (16 909 060) is sent as `04 03 02 01`.

Strings are raw bytes. They are not terminated by `\0` and may contain any
byte, including `\0`, `:` and newlines, because the length tells where each
one ends. C++ structs are never written to a FIFO as they are.

## Frame types

| `type` | Name           | Direction         | Payload, in order |
|--------|----------------|-------------------|-------------------|
| 1      | `MSG`          | server → subscriber | `offset:u32`, `key:string`, `value:string` |
| 8      | `SHUTDOWN`     | server → subscriber | empty |
| 16     | `CREATE`       | client → server   | `reply_path:string`, `topic:string` |
| 17     | `LIST`         | client → server   | `reply_path:string` |
| 18     | `PRODUCE_OPEN` | client → server   | `reply_path:string`, `topic:string` |
| 19     | `PRODUCE`      | client → server   | `reply_path:string`, `topic:string`, `key:string`, `value:string` |
| 20     | `SUBSCRIBE`    | client → server   | `reply_path:string`, `client_id:string`, `topic:string`, `prefix:string`, `has_offset:u8`, then `offset:u32` only if `has_offset = 1` |
| 21     | `COMMIT`       | client → server   | `reply_path:string` (always empty), `client_id:string`, `next_offset:u32` |
| 22     | `DISCONNECT`   | client → server   | `reply_path:string` (always empty), `client_id:string` |
| 23     | `INFO`         | client → server   | `reply_path:string`, `client_id:string` |
| 32     | `RESPONSE`     | server → client   | `request_type:u8`, `status:u8`, `text:string` |

The numbers are the `TYPE` enum in `src/common/protocol_type.ixx`.

Rules for the request fields:

- `reply_path` is the client's reply FIFO. `COMMIT` and `DISCONNECT` get no
  response, so their `reply_path` must be empty; a non-empty one makes the
  frame invalid.
- `has_offset` must be `0` or `1`. An omitted offset and an explicit offset 0
  are different requests (see [Subscriber](#subscriber)).
- An empty `prefix` matches every key.
- Topic names and client IDs must match `[a-zA-Z0-9_.-]{1,32}`.
- `--raw` changes only how the client reads stdin and writes stdout. Text and
  raw clients send the same frames.

## MSG

One message of the topic whose key starts with the subscriber's prefix.

```
+--------+-----------+---------+-----------+-----------+
| offset | key_len   | key     | value_len | value     |
| u32    | u32       | key_len | u32       | value_len |
+--------+-----------+---------+-----------+-----------+
```

| Field    | Encoding | Meaning |
|----------|----------|---------|
| `offset` | `u32`    | offset of the message in the topic. After processing it the client commits `offset + 1` |
| `key`    | string   | the message key, any bytes |
| `value`  | string   | the message value, any bytes |

The fields follow the order of the subscriber's `--raw` output from the
subject: `[offset][keysize][key][valuesize][value]`. The client writes that
output with the same `Writer`, so its integers are little-endian too.

**Size.** `len` must be exactly `12 + key_len + value_len`. Key plus value is
at most 1024 bytes, so a `MSG` with `len` above 1036 is rejected.

**Example.** Offset 0, key `user.create` (11 bytes), value
`{"user":"reach","age":25}` (25 bytes). `len` = 12 + 11 + 25 = 48 = `0x30`.

```
01                                  type = MSG
30 00 00 00                         len = 48
00 00 00 00                         offset = 0
0B 00 00 00                         key_len = 11
75 73 65 72 2E 63 72 65 61 74 65    "user.create"
19 00 00 00                         value_len = 25
7B 22 75 73 65 72 22 3A 22 72 65    {"user":"re
61 63 68 22 2C 22 61 67 65 22 3A    ach","age":
32 35 7D                            25}
```

## SHUTDOWN

The server is stopping, or the subscription is over. The payload is empty:
`len` is always 0.

```
08                                  type = SHUTDOWN
00 00 00 00                         len = 0
```

## RESPONSE

```
[request_type:u8][status:u8][text:string]
```

`request_type` is the `type` of the request being answered; the client
checks that it matches the request it sent. A response has no offset.

| Status | Meaning | Client |
|--------|---------|--------|
| 0 | success | continues, or prints the result and exits 0 |
| 1 | invalid request or arguments | prints `text` to stderr, exits 1 |
| 2 | topic or client error | prints `text` to stderr, exits 2 |
| 3 | server-side failure | prints `text` to stderr, exits 3 |

A status the client does not know is treated as an IPC error (exit 3).

The client checks its arguments and the connection itself before it sends
anything: bad arguments, an unusable IPC identifier, or a request it cannot
send give exit 1; losing the server afterwards gives exit 3. This follows the
subject's precedence `1 > 3 > 2`.

What a successful response carries, and what the client prints:

| Request | `text` on success | Client stdout |
|---------|-------------------|---------------|
| `CREATE` | empty | `topic created` |
| `LIST` | topic names joined by `,`, in no fixed order; empty when there are none | `text` |
| `INFO` | JSON object with `client`, `topic`, `offset`, `prefix`, `ipc` | `text` |
| `PRODUCE_OPEN`, `PRODUCE` | empty | nothing |
| `SUBSCRIBE` | empty | `subscribed to <topic>`, then the messages |

Each line printed ends with a newline. In `INFO`, `offset` is the next offset
the client will read and `ipc` is its reply FIFO.

## Exchanges

### CREATE, LIST, INFO

The client creates its reply FIFO, sends the request, reads one `RESPONSE`
and exits.

### Producer

1. The client sends `PRODUCE_OPEN` and waits for the response before reading
   stdin, so a missing topic gives status 2 even when stdin is empty.
2. For every input record it sends one `PRODUCE` and waits for its response.
   Status 0 means that the message was **put into the topic's queue**, not
   that it was stored or delivered yet.
3. On any non-zero status or IPC error the client stops and exits with the
   matching code.

The key + value limit of 1024 bytes is checked by the client: a text line
without `:` or over the limit is reported on stderr and skipped; in raw mode
an oversized or incomplete record ends the producer with exit 1. The server
does not repeat the size check.

### Subscriber

1. The client opens its reply FIFO for reading, then sends `SUBSCRIBE`.
2. The server rejects an unknown topic and a client ID that already has an
   active subscription with status 2.
3. The start offset is the explicit `offset` when `has_offset = 1`;
   otherwise the client's last committed offset if it subscribes to the same
   topic again; otherwise 0. The new prefix and reply FIFO replace the old
   ones.
4. The topic's own thread registers the subscriber. Only then does the
   server queue `RESPONSE` (status 0), followed by the history from the start
   offset that matches the prefix, followed by live messages. Live messages
   also start at the start offset: when it is past the end of the topic, the
   messages produced below it are skipped and delivery begins at that offset.
   All of them go through one Sender thread, so they arrive in this order with
   no gap and no duplicate.
5. After printing a message at offset N, the client sends `COMMIT` with
   `next_offset = N + 1` through the **request** FIFO. The server stores it in
   the client's metadata; `INFO` and a later resubscription use it.
6. On Ctrl+C the client sends `DISCONNECT` through the request FIFO and exits
   0. The server removes the subscriber from the topic, waits for the topic
   to confirm, and closes its Sender. The metadata (topic, offset, prefix) is
   kept, and the client ID can subscribe again.

`COMMIT` and `DISCONNECT` for an unknown or inactive client are logged on
the server's stderr and ignored; they never create a client.

### Server shutdown

On SIGINT or SIGTERM the server stops handling requests except `COMMIT`,
stops every topic and closes every Sender queue. A subscriber's Sender writes
`SHUTDOWN` before it exits, and the subscriber exits 0 when it reads it. The
whole shutdown has a 5-second deadline; then the server removes its request
FIFO, the lock file and every reply FIFO it has seen, and exits.

## FIFO rules

### Opening

- The server keeps a write descriptor open on its own request FIFO, so the
  moments without clients are not read as end of input.
- The client creates its reply FIFO and opens it for reading without
  waiting, before it sends a request. The server opens the reply FIFO for
  writing in non-blocking mode: if nobody reads it, the open fails right away
  and the server logs it instead of blocking.
- Before the server opens the reply FIFO, the client's reads return nothing.
  That is not an error; the client keeps waiting until its deadline.
- A client removes only its own reply FIFO when it exits.

### Several writers

A write to a FIFO is atomic only up to `PIPE_BUF` bytes, which is 512 on
macOS (`fpathconf(fd, _PC_PIPE_BUF)`). A `PRODUCE` with a 1024-byte key and
value is larger than that, so two clients writing at once could mix their
bytes.

Therefore **every client takes an exclusive `flock` on `<request
fifo>.lock` for one whole request frame**, including `COMMIT` and
`DISCONNECT`, and releases it before waiting for the response. A mutex inside
one process could not do this, because the writers are separate processes.

### Timeouts

| Who | What | Limit |
|-----|------|-------|
| client | take the lock and write one request | 5 s |
| client | wait for a `RESPONSE` | 5 s |
| server | write one frame to a reply FIFO | 600 ms |
| server | whole shutdown | 5 s |

A server write that does not finish in time closes that Sender: a slow or
dead subscriber is dropped instead of blocking a topic. Both programs ignore
`SIGPIPE` and handle `EPIPE` as an error.

## Errors

### On the server

| Case | What the server does |
|------|----------------------|
| a request with a field the rules above reject (topic name, client ID) | `RESPONSE` with status 1 |
| `reply_path` empty in a request that needs a response | logs it, drops the request |
| a frame the server does not handle (`MSG`, `SHUTDOWN`, `RESPONSE`) | logs it, ignores it |
| any request other than `COMMIT` during shutdown | logs it, ignores it |
| a complete frame that cannot be decoded: unknown `type`, fields that disagree with `len`, or `has_offset` other than 0 or 1 | logs it, discards the frame, and continues |
| a request header declares a frame larger than 8,192 bytes | stops reading the request FIFO and shuts down with code 3 |
| a partial request is still incomplete five seconds after its first bytes arrive | stops reading the request FIFO and shuts down with code 3 |

The request FIFO is one byte stream shared by every client. Once a complete
frame has been extracted, its contents can be rejected without losing the next
frame. If the server loses the frame boundary, it closes the request FIFO and
uses the shutdown path to notify subscribers with `SHUTDOWN` and remove its IPC
files. A client waiting for a response that never arrives reports an IPC error
with exit code 3. The deadline bounds how long the server waits for a partial
frame. Bytes from different writers can still appear to complete one frame if
they arrive before the deadline.

### On a subscriber

Frames come from the server, so a broken frame means the server or the IPC
channel failed. The subscriber exits with code **3** when:

- `type` is not `MSG` or `SHUTDOWN`;
- `len` does not match the fields, or a `MSG` has `len` above 1036;
- the FIFO ends in the middle of a frame;
- the FIFO ends between frames without a `SHUTDOWN` (the server is gone).

After a `SHUTDOWN` the subscriber exits with code 0.

## Writer and Reader

`src/common/protoRW.ixx` (module `readwrite`) has two helpers that turn
values into bytes and back, following [Encoding of values](#encoding-of-values).
They only work with bytes in memory and never touch a FIFO, so the encoding
is tested without any FIFO.

- **One place for the byte layout.** Frame code calls them and never shifts
  bytes itself.
- **The same rules on both sides.** A mismatch shows up in the tests of one
  file instead of between two programs.
- **Safe reading.** The bytes come from another process and may be cut off.
  Every `Reader` call checks that enough bytes are left and returns
  `std::nullopt` instead of reading past the end of the buffer.

`Writer` appends to `buf` (`std::vector<std::byte>`):

| Method        | Writes |
|---------------|--------|
| `u8(value)`   | one byte |
| `u32(value)`  | four bytes, little-endian |
| `str(text)`   | the length of `text` as `u32`, then its bytes |

`Reader` reads from `data` (`std::span<const std::byte>`), starting at `pos`;
every successful call moves `pos` past what it read:

| Method     | Returns |
|------------|---------|
| `u8()`     | the next byte, or `std::nullopt` if none is left |
| `u32()`    | the next four bytes as a little-endian `u32`, or `std::nullopt` if fewer than four are left |
| `n(len)`   | the next `len` bytes as a span, or `std::nullopt` if fewer than `len` are left |

## Byte example: CREATE

`reply_path = "/tmp/r"` and `topic = "orders"`, six bytes each. The payload is
`4 + 6 + 4 + 6 = 20` bytes; the whole frame is 25 bytes.

```text
10                              # CREATE = 16
14 00 00 00                     # len = 20
06 00 00 00 2f 74 6d 70 2f 72   # "/tmp/r"
06 00 00 00 6f 72 64 65 72 73   # "orders"
```

A successful response is 11 bytes:

```text
20 06 00 00 00                  # RESPONSE = 32, len = 6
10 00                           # answers CREATE, status 0
00 00 00 00                     # empty text
```

Comments and line breaks are only for reading; they are not sent. `/tmp/r`
is a short example, not a real reply FIFO path.

## References

- [pipe(7): FIFO semantics and `PIPE_BUF`](https://man7.org/linux/man-pages/man7/pipe.7.html)
- [fifo(7)](https://man7.org/linux/man-pages/man7/fifo.7.html)
- [flock(2)](https://man7.org/linux/man-pages/man2/flock.2.html)
