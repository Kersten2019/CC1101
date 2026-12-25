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

## RFS v2 (firmware 0.6.0-alpha.3)

The first 96 header bytes retain the field offsets above, except the magic is `RFS2`, version is 2, the header length includes the 112-byte fixed header plus name, and pulse/block counts at offsets 16 and 20 refer to **stored** RAW records (zero if omitted). Extension:

| Offset | Bytes | Field |
|---:|---:|---|
| 96 | 4 | Analysis section size in bytes |
| 100 | 4 | Flags: bit 0 = full RAW archive present; other bits zero |
| 104 | 4 | Observed pulse count, regardless of archive option |
| 108 | 4 | Observed block record count, regardless of archive option |

Layout: fixed header (112 bytes), display name, analysis section, optional RAW pulse records, optional RAW block records, CRC32 (same as v1). The analysis section is ASCII CSV, without a column header, LF-separated (no trailing LF required). Each row contains precisely 13 fields:

`preamble_bits,preamble_hex,data_bits,data_hex,count,end_count,pause_before_min_us,pause_before_max_us,pause_after_min_us,pause_after_max_us,cycle_min_us,cycle_max_us,cycle_count`

All lengths and counts are unsigned decimal; hex uppercase, right-zero-padded to the next nibble as in the UI. A preamble length of zero uses `-` for its hex. Unknown or absent time ranges use 0/0 (never manufactured). Count is the number of observations; end_count counts measured trailing pauses; cycle_count counts measured contiguous cycles. The summary combines identical observed data/preamble strings in the selected browser view regardless of termination reason; standalone preamble observations are not separately duplicated. The view selection limits which groups are retained, and does not change the RAW archive. Summary length at most 12,288 bytes and 64 groups; the UI refuses rather than silently truncates. Analysis-only saves require at least one group. RAW-inclusive saves may have an empty summary. The server validates row shape, bounds, lengths and timing consistency before saving, and verifies the whole file CRC before rename. The file manager reads either v1 or v2 metadata and displays the saved v2 analysis after CRC verification; v1 files are not automatically converted. These are diagnostic observations, not validated protocol messages or transmission instructions.
