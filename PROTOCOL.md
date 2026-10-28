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

## Not defined yet

- byte order of `len`
- layout of the `MSG` payload: which fields (offset, key, value), in what
  order, and how each field is encoded
- payload of `SHUTDOWN`
- what a reader does with an unknown `type`
- what a reader does when the FIFO ends in the middle of a frame
- the client → server requests in the main FIFO
