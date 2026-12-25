# RFS v1 – gespeicherte RAW-Messung

LittleFS: `/signals/<readable-name>.rfs` (since firmware 0.6.0-alpha.2). The stable randomly generated 64-bit identifier remains in the header; the UTF-8 display name is independent of the filename. Filenames use a safe ASCII stem derived from the display name (max. 32 characters), with collision suffixes `_2`, `_3`, etc. Legacy `<16 hex digits>.rfs` files remain supported and can be renamed explicitly in the file manager, after CRC verification; renaming changes neither contents nor ID. A record is a diagnostic capture, not a validated protocol or a transmission instruction. It can contain unrelated RF signals, partial frames, and recorded measurement gaps.

All multi-byte integers are little-endian. Fixed header: 96 bytes, then `nameBytes` UTF-8 bytes (1–64; no terminator), then `pulseCount` fixed-size pulse records, then `blockCount` fixed-size block diagnostic records, then 4-byte CRC32/ISO-HDLC over every preceding byte (initial and final XOR 0xffffffff, reflected polynomial 0xedb88320).

| Offset | Bytes | Field |
|---:|---:|---|
| 0 | 4 | ASCII `RFS1` |
| 4 | 2 | Format version = 1 |
| 6 | 2 | Header length incl. name = 96 + nameBytes |
| 8 | 4 | RAM capture generation (per boot) |
| 12 | 4 | Frequency Hz at start |
| 16 | 4 | Pulse count |
| 20 | 4 | RMT block record count |
| 24 | 4 | ISR drops |
| 28 | 4 | Edge errors |
| 32 | 4 | Overwritten pulses |
| 36 | 4 | Dropped block records |
| 40 | 4 | RMT idle µs |
| 44 | 4 | RMT filter µs |
| 48 | 4 | RF error, signed int32 |
| 52 | 8 | Wall duration µs |
| 60 | 8 | Captured interval sum µs |
| 68 | 4 | Analysis symbol time in tenths of µs |
| 72 | 2 | Analysis gap threshold in symbols |
| 74 | 1 | Analysis tolerance percent |
| 75 | 1 | Expected preamble length |
| 76 | 1 | Backend: 1=RMT, 0=GPIO |
| 77 | 1 | Modulation: 1=OOK, 0=non-OOK |
| 78 | 2 | Display name length in bytes |
| 80 | 16 | ASCII hex file ID |

Pulse record (9 bytes): time_us (uint32), duration_us (uint32), flags (uint8: bit 0=HIGH, bit 1=block start). Times retain the original capture semantics, including uint32 wrap if present. The RMT cumulative pulse timeline does not include unmeasured inter-block gaps.

Block record (24 bytes): dequeue_us (uint64), first_pulse_index (uint32), pulse_count (uint32), interval_sum_us (uint32), batch_index (uint32). Includes empty records; dequeue time is software time, not an RF hardware timestamp.

Writes use `/rfs-write.tmp`, verify length and CRC from flash, then rename to the final name. No overwrite of an existing signal, no automatic formatting. The browser sends the capture generation and last applied analysis settings; if the currently stopped capture differs, saving is refused. Derived analysis results are reproducible from the raw records and settings; they are not duplicated in the file. The file manager displays the name from a structurally valid header, without re-reading all bytes on each page load. Full CRC verification is performed during save; loading and verification of existing files for analysis is a later feature.
