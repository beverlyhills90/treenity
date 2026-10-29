# treenity protocol

This file describes the bytes that travel through the FIFOs between the
server and the clients.

The client → server section below is a **B-side proposal**, dated 2026-10-29.
Its request numbers, replies and transport rules are not implemented yet and
must be agreed with A before implementing the complete exchange. The existing
`MSG = 1`, `SHUTDOWN = 8`, frame header and value encoding are preserved.

## Server → subscriber

The server writes frames to the subscriber's FIFO
(`consumer_path` supplied by the client). The subscriber reads them. A typical
path starts with `/tmp/treenity.server.<PID>.<client>`; a unique suffix may be
added so a second client does not reuse an active client's FIFO.

### Frame

```
+--------+-------------------+---------------------------+
| type   | len               | payload                   |
| 1 byte | 4 bytes, unsigned | len bytes                 |
+--------+-------------------+---------------------------+
```

| Field     | Size    | Meaning                                         |
|-----------|---------|-------------------------------------------------|
| `type`    | 1 byte  | what the frame is, see [Frame types](#frame-types) |
| `len`     | 4 bytes | number of bytes in `payload`, 0 to 4 294 967 295 |
| `payload` | `len`   | the frame data                                  |

A reader reads `type` and `len` first, then exactly `len` more bytes.
The next frame starts right after the payload.

### Frame types

| `type` | Name       | Payload |
|--------|------------|---------|
| 1      | `MSG`      | one message from the topic, see [MSG](#msg) |
| 8      | `SHUTDOWN` | the server is stopping, see [SHUTDOWN](#shutdown) |
| 32     | `RESPONSE` | proposed B-side reply; the first frame after `SUBSCRIBE` |

### MSG

One message from the topic that matches the subscriber's prefix.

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

`key` and `value` are strings as defined in
[Encoding of values](#encoding-of-values): a `u32` length, then the bytes.
They may contain any byte, including `\0`, `:` and newlines, because the
length tells where each one ends.

The fields follow the order of the subscriber's `--raw` output from the
subject: `[offset][keysize][key][valuesize][value]`.

**Size.** The frame `len` must be exactly `12 + key_len + value_len`.
The subject limits key + value to 1024 bytes, so `len` of a `MSG` is at
most 1036.

**Example.** The first message of the subject's example: offset 0, key
`user.create` (11 bytes), value `{"user":"reach","age":25}` (25 bytes).
`len` = 12 + 11 + 25 = 48 = `0x30`.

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

### SHUTDOWN

The server is stopping. The client exits with code 0 after it.

The payload is empty: `len` is always 0.

```
08                                  type = SHUTDOWN
00 00 00 00                         len = 0
```

### Reading errors

Frames come from the server, so a broken frame means the IPC channel or
the server failed. The subscriber exits with code **3** (IPC error) when:

- `type` is not one of the [frame types](#frame-types);
- the FIFO ends in the middle of a frame;
- `len` does not match the fields: a `MSG` whose `len` is not
  `12 + key_len + value_len`, a string that runs past the end of the
  payload, or a `SHUTDOWN` with `len` other than 0;
- `len` of a `MSG` is larger than 1036;
- the FIFO ends between frames without a `SHUTDOWN` before it (the server
  is gone).

After a `SHUTDOWN` the subscriber exits with code 0.

## Encoding of values

These rules apply to every field in every frame.

| Value       | Bytes | Encoding |
|-------------|-------|----------|
| `u8`        | 1     | the byte as is |
| `u32`       | 4     | unsigned, **little-endian**: least significant byte first |
| string      | 4 + n | a `u32` with the length `n`, then the `n` bytes of the string |

Example: the `u32` value `0x01020304` (16 909 060) is sent as the bytes
`04 03 02 01`.

Strings are raw bytes. They are not terminated by `\0` and may contain any
byte, including `\0` and `:`.

## Writer and Reader

`src/common/protocol.ixx` (module `protocol`) has two helpers that turn
values into bytes and back. They follow the rules from
[Encoding of values](#encoding-of-values), so the server and the client
always agree on the byte layout.

They only work with bytes in memory. They do not open or read FIFOs:
reading the bytes from a FIFO is a separate step that comes before
`Reader`, and writing them to a FIFO comes after `Writer`. Because of
this, the encoding can be tested without any FIFO.

### Why they exist

- **One place for the byte layout.** Byte order and string encoding live in
  these two types. Frame code calls them and never shifts bytes itself.
- **The same rules on both sides.** The server encodes with `Writer`, the
  client decodes with `Reader`. A mismatch shows up in the tests of one file
  instead of between two programs.
- **Safe reading.** The bytes come from another process and may be cut off
  or broken. Every `Reader` call checks that enough bytes are left and
  returns `std::nullopt` instead of reading past the end of the buffer.

### Writer

Appends values to its buffer `buf` (`std::vector<std::byte>`).

| Method        | Writes |
|---------------|--------|
| `u8(value)`   | one byte |
| `u32(value)`  | four bytes, little-endian |
| `str(text)`   | the length of `text` as `u32`, then its bytes |

### Reader

Reads values from `data` (`std::span<const std::byte>`), starting at
`pos`. Every successful call moves `pos` past the bytes it read.

| Method     | Returns |
|------------|---------|
| `u8()`     | the next byte, or `std::nullopt` if no bytes are left |
| `u32()`    | the next four bytes as a little-endian `u32`, or `std::nullopt` if fewer than four are left |
| `n(len)`   | the next `len` bytes as a span, or `std::nullopt` if fewer than `len` are left |

## Client → server: B-side proposal

### Channels and framing

All requests go to the server's main FIFO, whose path is printed by `server`.
They use the same `[type:u8][len:u32][payload:len bytes]` frame and the same
little-endian numbers and length-prefixed strings described above.

```
client -- request --> main server FIFO --> B's main loop
client <-- RESPONSE -- reply_path <-------- B
consumer <-- RESPONSE, then MSG/SHUTDOWN --- delivery wrapper used by A
```

Each request payload begins with `reply_path:string`. For `COMMIT` and
`DISCONNECT`, it is the empty string and no response is expected. For the
other requests it is a client-created FIFO:

- Management commands and producers use a temporary reply FIFO, unique to
  their client process and request sequence.
- For `SUBSCRIBE`, `reply_path` is also the dedicated consumer channel. Its
  first frame is the subscription response; messages follow only on success.
- A possible consumer path is
  `/tmp/treenity.server.<server_pid>.<client_id>.<client_pid>.<sequence>`.
  `INFO.ipc` contains the actual supplied consumer path.

Only one request expecting a response may be outstanding per reply channel.
The client reads that response before sending its next acknowledged request.
Different clients use different reply channels. No request ID is needed for
this initial design.

### Request types and payloads

The numbers in this table are proposed wire values, not enum values already
present in `src/common/protocol.ixx`. Values `1` and `8` remain reserved for
the existing server → subscriber frames.

Fields are encoded **in the exact order shown**. Every `string` includes its
own four-byte length; the outer frame's `len` counts the entire payload,
including these lengths. C++ structs themselves are never written to a FIFO.

| Type | Request | Payload, in order | Response |
|------|---------|-------------------|----------|
| 16 | `CREATE` | `reply_path:string`, `topic:string` | Yes |
| 17 | `LIST` | `reply_path:string` | Yes |
| 18 | `PRODUCE_OPEN` | `reply_path:string`, `topic:string` | Yes |
| 19 | `PRODUCE` | `reply_path:string`, `topic:string`, `key:string`, `value:string` | Yes |
| 20 | `SUBSCRIBE` | `reply_path:string`, `client_id:string`, `topic:string`, `prefix:string`, `has_offset:u8`, `offset:u32` only if `has_offset = 1` | Yes, on the consumer channel |
| 21 | `COMMIT` | empty `reply_path:string`, `client_id:string`, `next_offset:u32` | No |
| 22 | `DISCONNECT` | empty `reply_path:string`, `client_id:string` | No |
| 23 | `INFO` | `reply_path:string`, `client_id:string` | Yes |

`has_offset` must be `0` or `1`. An omitted offset and an explicit offset of
zero are different requests. An empty prefix means all keys.

The server validates client IDs and topic names against
`^[a-zA-Z0-9_.-]{1,32}$`. For `PRODUCE`, `key.size() + value.size()` must not
exceed 1024 bytes, excluding frame and field metadata. Key and value remain
arbitrary bytes, including embedded zero bytes.

`--raw` is a client stdin/stdout option, not a separate wire format: both
text and raw clients encode these same requests.

### Server → client: RESPONSE

`RESPONSE` uses type `32` and this payload:

```
[request_type:u8][status:u8][text:string]
```

`request_type` identifies the request being answered. The client checks it
against its outstanding request. A response is not a topic message and does
not have an offset.

| Status | Meaning | Client behavior |
|--------|---------|-----------------|
| 0 | Success | Continue or finish the command successfully |
| 1 | Invalid request or arguments | Print `text` to stderr; exit 1 |
| 2 | Topic/client error | Print `text` to stderr; exit 2 |
| 3 | IPC/processing failure | Print `text` to stderr; exit 3 |

Client-side argument and connection checks still apply. An invalid initial
IPC identifier/connection is exit 1; losing established communication is
exit 3. If several error categories apply, the subject's precedence remains
`1 > 3 > 2`; the response does not override a higher-priority local error.

Success payloads and CLI output are deliberately separate:

| Request | Successful `text` | Client stdout |
|---------|-------------------|---------------|
| `CREATE` | Empty | `topic created` followed by a newline |
| `LIST` | Comma-separated topic names, or empty for no topics | The list followed by a newline |
| `PRODUCE_OPEN` | Empty | Nothing |
| `PRODUCE` | Empty | Nothing |
| `SUBSCRIBE` | Empty | `subscribed to <topic>` followed by a newline, before messages |
| `INFO` | JSON with `client`, `topic`, `offset`, `prefix`, `ipc` | The JSON followed by a newline |

LIST has no required ordering; tests compare its topic names as a set.
INFO strings must be escaped as valid JSON. Subscriber message output still
follows the subject's text/raw rules; control frames are not printed as data.

### Producer exchange

1. Send `PRODUCE_OPEN` and wait for its response before reading messages.
   A missing topic is status 2, including when stdin is empty.
2. For each input record, send one `PRODUCE` and wait for its response.
3. B checks the request and forwards owned key/value data to the topic's
   command queue. Success means **accepted by that queue**, not delivered
   to subscribers or committed by them.
4. On a failed response or transport error, stop producing and return the
   appropriate exit code. Successful producer acknowledgements are silent.

Per-message responses are a proposed change from the earlier planning note,
which suggested no response for `PRODUCE`. They let the client associate an
error with a specific record without adding request IDs or a producer session
registry. There is no producer registration in the client metadata hashmap.

### Subscription, commit and disconnect

1. The consumer creates and opens its unique receive FIFO before submitting
   `SUBSCRIBE`. B validates the request and reserves the ID while A registers
   the subscription. An active or reserved ID is status 2.
2. The start position is the explicit offset, otherwise the saved position
   for resuming that topic, otherwise 0. When changing to another topic with
   no explicit offset, this proposal starts at 0. The new prefix and IPC path
   replace the previous subscription settings after successful registration.
3. Putting `subscribe` in A's queue is not enough for a successful response.
   B waits for A's registration result. Failure releases the reservation.
4. The delivery wrapper writes the successful `RESPONSE` before permitting
   A to write history or live `MSG` frames to the same consumer FIFO. Writes
   to that FIFO must be serialized even when called from different threads.
5. After processing a message at offset N, the client sends `COMMIT` with
   `next_offset = N + 1` through the **main** FIFO. B updates its hashmap and
   forwards the commit to A. `INFO` and resumption use that next offset.
6. `DISCONNECT` also goes through the main FIFO. B requests unsubscribe from
   A. The ID becomes available after A confirms removal; saved metadata is
   retained. The old client sends no more requests after `DISCONNECT`.

`COMMIT` and `DISCONNECT` apply to the client's currently active subscription.
They must not create an unknown client. B logs invalid fire-and-forget
requests to stderr; they receive no reply.

### Opening and closing FIFOs

- B creates the main FIFO and a companion regular file `<main_fifo>.lock`.
  Each server uses its own PID-based paths. Private FIFOs and the lock file
  request owner-only read/write permissions (`0600`).
- B may keep a separate write descriptor open on its main FIFO so that the
  absence of clients is not mistaken for the end of the request stream.
- The client creates its receive FIFO and opens its read side without
  waiting for a server writer, then sends the request. B opens its reply
  writer with bounded waiting; an absent reader must not block B indefinitely.
- An initial empty read before the first server writer has opened a reply
  FIFO is not by itself evidence that the server disconnected.
- Once a reply/delivery exchange is established, an unexpected EOF, truncated
  response or failed write is an IPC error. `SHUTDOWN` is the explicit graceful
  termination indication; consumers finish cleanly with exit 0.
- Clients close descriptors and unlink only their own receive FIFOs. B tracks
  accepted IPC paths for final cleanup, including paths left by failed clients.
  B also removes its main FIFO and lock file on shutdown.

### Multiple writers and partial I/O

FIFO reads have no frame boundaries. A receiver keeps incomplete header or
payload bytes until more arrive; a single read may contain part of a frame
or several frames. `Reader::n()` returning `nullopt` on a partial buffer is
not itself a malformed frame: more transport bytes may still be needed.

Do not assume `PIPE_BUF` is 4096. Query the actual FIFO with
`fpathconf(fd, _PC_PIPE_BUF)`; the development Mac reported **512 bytes**.
A valid 1024-byte key/value plus metadata can exceed that atomic-write limit.

For this shared-main-FIFO proposal, **every client takes the same exclusive
`flock` on `<main_fifo>.lock` for one whole encoded request frame**. Keep the
lock through any partial writes; release it before waiting for a response.
All writers must follow this rule, including COMMIT and DISCONNECT writers.
The regular file carries no requests; it only serializes FIFO writers.

Opening, locking, writing and waiting for replies must have bounded waits.
Handle interrupted/partial I/O and `EAGAIN`; handle `EPIPE` rather than letting
SIGPIPE terminate a client or server unexpectedly. A process-local mutex
cannot serialize independent client processes.

If a writer disappears after writing only part of a frame, the shared byte
stream cannot be reliably resynchronized with this five-byte header. A partial
frame that cannot complete by its transport deadline is therefore a fatal
error for this server's IPC stream: stop accepting requests, notify reachable
clients of status 3 where possible and perform bounded cleanup. Do not guess
the next header or print a normal shutdown confirmation for an IPC failure.
Recovery without disconnecting other clients would require a later transport
revision, such as isolated request FIFOs.

The representation permits a `u32` payload length, but that is not a promise
to allocate that much memory. Parsers validate lengths, available bytes and
resource limits before allocation or dispatch; never trust a wire length as
an allocation instruction.

References: [pipe/FIFO semantics and PIPE_BUF](https://man7.org/linux/man-pages/man7/pipe.7.html),
[flock semantics](https://man.openbsd.org/flock.2),
[macOS write return values and partial writes](https://developer.apple.com/library/archive/documentation/System/Conceptual/ManPages_iPhoneOS/man2/write.2.html).

### Validation and routing to A

Before dispatch, check the type, required fields, flags, field lengths and
that the payload has no trailing bytes. For a complete but invalid request,
return status 1 when a valid reply channel can be recovered; otherwise log
and discard that whole frame. An unknown request type follows the same rule.
Do not mutate registries or topic state for a rejected request.

| Request | B owns | A receives or performs |
|---------|--------|------------------------|
| `CREATE` | Validate, create and register the Topic | Topic construction and its worker |
| `LIST`, `INFO`, `PRODUCE_OPEN` | Registry/hashmap lookups and replies | No topic command required |
| `PRODUCE` | Decode, validate, find the Topic, reply on queue acceptance | Owned key and value in a Produce command |
| `SUBSCRIBE` | Validate/reserve ID, choose offset and supply delivery wrapper | Register subscriber, replay history and deliver new messages |
| `COMMIT` | Update saved next offset | Account for that acknowledgement |
| `DISCONNECT` | Request unsubscribe; retain metadata | Remove active subscription and report completion |

B does not send pointers into its hashmap to A. Topic command structs are an
in-process interface, not the wire layout. The current Topic supports Produce;
subscription, commit, unsubscribe and result events still need implementation
and agreement with A.

On SIGINT/SIGTERM, B requests stop on all topics, continues accepting COMMIT,
and uses one overall five-second shutdown deadline. A sends SHUTDOWN through
the delivery wrapper. B joins topic threads and then cleans up IPC resources.

### Byte example: CREATE

For `reply_path = "/tmp/r"` and `topic = "orders"`, each string has six bytes.
The payload length is `4 + 6 + 4 + 6 = 20`; the full frame is 25 bytes.

```text
10                         # CREATE = 16
14 00 00 00                # payload length = 20
06 00 00 00 2f 74 6d 70 2f 72   # "/tmp/r"
06 00 00 00 6f 72 64 65 72 73   # "orders"
```

A successful empty-text response is 11 bytes:

```text
20 06 00 00 00             # RESPONSE = 32, payload length = 6
10 00                     # answered CREATE, success
00 00 00 00               # empty text
```

Comments, whitespace and line breaks above are explanatory; they are not
transmitted. `/tmp/r` is only a short example, not the real unique path scheme.

## Still to agree with A

- the client → server requests in the main FIFO
- byte order of the integers in the subscriber's `--raw` output (the
  subject does not say)
- acceptance of the proposed request numbers and RESPONSE type
- adoption of per-message PRODUCE replies, the shared writer lock and the
  different-topic resumption policy described above

These are design decisions to discuss, not claims about completed code. This
document does not change `src/common/protocol.ixx` by itself.
