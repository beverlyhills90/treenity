# treenity protocol

This file describes the bytes that travel through the FIFOs between the
server and the clients.

## Server → subscriber

The server writes frames to the subscriber's FIFO
(`/tmp/treenity.server.<PID>.<client>`). The subscriber reads them.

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
| 1      | `MSG`      | one message from the topic |
| 8      | `SHUTDOWN` | the server is stopping |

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

## Not defined yet

- layout of the `MSG` payload: which fields (offset, key, value) and in
  what order
- payload of `SHUTDOWN`
- what a reader does with an unknown `type`
- what a reader does when the FIFO ends in the middle of a frame
- the client → server requests in the main FIFO
