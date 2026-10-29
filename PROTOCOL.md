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
| 1      | `MSG`      | one message from the topic, see [MSG](#msg) |
| 8      | `SHUTDOWN` | the server is stopping, see [SHUTDOWN](#shutdown) |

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

## Not defined yet

- the client → server requests in the main FIFO
- byte order of the integers in the subscriber's `--raw` output (the
  subject does not say)
