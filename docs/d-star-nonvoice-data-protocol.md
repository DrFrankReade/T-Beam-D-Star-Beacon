# D-Star Non-Voice Data Protocol Notes

Scope: this document covers the non-voice data paths used by this T-Beam firmware:

- D-Star RF header fields used by the firmware
- Native 20-character DV text
- DPRS/GPS app-data strings
- RS-MS1 text chat frames
- First-look RS-MS1 picture frames

It intentionally does not document AMBE voice encoding, voice interleaving internals, or repeater network routing beyond the callsign fields needed by this firmware.

These notes combine public D-Star references, this firmware's implementation, and sanitized bench reverse-engineering of RS-MS1A/RS-MS1I app traffic. Raw captures are not suitable for publication until separately scrubbed.

## Layer Map

Do not treat these as the same message type:

| Layer | Marker or field | Purpose | Current firmware behavior |
|---|---|---|---|
| RF header | 42-byte D-Star RF header | Route and identify the RF transmission | Encoded/decoded with FEC/interleaving and CRC by `lib/DSTAR` |
| Native DV text | slow-data type `0x40` | Radio display message, 20 characters | Config tab only; not the Messages tab |
| DPRS/GPS app data | slow-data type `0x30`, often `$$CRC...` | APRS-style position/status text | Generated for beacons, classified as non-chat on RX |
| RS-MS1 text | `$$Msg,` | App-to-app text chat | Messages tab RX/TX, 128-character web input limit |
| RS-MS1 picture | `$$Pic,` | App-to-app tiled image transfer | Documented; firmware picture UI not in V0.1 |
| Fill/sync data | D-Star transport frames | Idle, sync, or receiver settling | Not part of RS-MS1 checksums or display text |

V0.1 Text Only means RF text chat, DPRS beacon support, native DV text configuration, GPS status, power safety, and web/serial diagnostics are in scope. Picture send/receive is intentionally not in this firmware release.

## RF Header

The D-Star RF header is 42 bytes in this codebase:

```text
flags[3]
RPT2 / destination repeater[8]
RPT1 / repeater[8]
YOUR / companion[8]
MY call[8]
MY rig ID[4]
CRC[2]
padding[1]
```

The firmware builds these fields in `prepareHeader()` from:

| Config key | Header field |
|---|---|
| `Destination` | RPT2 |
| `Repeater` | RPT1 |
| `Companion` | YOUR |
| `Callsign` | MY call |
| `RigId` | MY rig ID |

The header CRC is a CCITT-style CRC implemented in `lib/DSTAR/DSTAR.cpp`:

```text
crc = calcCCITTCRC(header, 0, RF_HEADER_SIZE - 3)
header[RF_HEADER_SIZE - 3] = low byte
header[RF_HEADER_SIZE - 2] = high byte
```

The header is convolutionally encoded, interleaved, and pseudo-randomized before RF transmission. RX reverses those steps and only updates the heard-callsign state when the header CRC validates.

## Native DV Text

Native D-Star DV text is the short radio display message, not RS-MS1 chat.

Important properties:

- Payload length is 20 characters.
- It is encoded as slow-data type `0x40`.
- It has no RS-MS1 address checksum.
- It has no RS-MS1 text checksum.
- Short strings are space padded to 20 characters.

This firmware keeps native DV text on the Config tab. The Messages tab is reserved for RS-MS1 text chat.

Example native DV text payload, before D-Star slow-data framing:

```text
HELLO DSTAR         # 20 bytes total after space padding
```

The slow-data packetization is handled by `DStarDV::setMSG()`. It emits four 5-byte chunks, spread across pairs of D-Star data frames.

## DPRS/GPS App Data

DPRS/GPS is app data in the D-Star data lane. It is not RS-MS1 text chat.

This firmware generates a DPRS string by computing a CRC over the APRS-style payload and prepending `$$CRC`:

```text
payload = <source>">API..."<aprs-position-or-status>
crc     = calcCCITTCRC(payload)
frame   = "$$CRC" + crc_hex + "," + payload
```

Neutral example shape:

```text
$$CRC2F0,N0CALL-7>API52,DSTAR*:!3401.08N/11827.46W[/
```

Field breakdown:

| Portion | Meaning |
|---|---|
| `$$CRC` | DPRS/APRS-style app-data prefix |
| `2F0` or similar | CRC/control field seen in DPRS data; exact value depends on payload |
| `N0CALL-7` | APRS source with SSID |
| `API52` | Application identifier commonly emitted by ID-52-class radios |
| `DSTAR*` | APRS path / D-Star marker |
| `!3401.08N/11827.46W[/` | APRS position and symbol payload |

The web chat parser classifies `$$CRC...` and `>API` app data as non-chat. These packets should not be displayed as RS-MS1 text and should not increment RS-MS1 checksum failures.

## RS-MS1 Text Frames

RS-MS1 text chat is an app-level byte stream:

```text
$$Msg,<from>,<to>,0011<address_checksum><escaped_text><escaped_text_checksum>\r\0
```

Address/control checksum:

```text
address_checksum = (0x1A + sum(ascii(from)) + sum(ascii(to))) & 0xFF
control          = "0011" + uppercase_hex(address_checksum)
```

Payload checksum:

```text
text_checksum = sum(unescaped_text_bytes) & 0xFF
```

RS-MS1 rejects frames with a bad address checksum or bad payload checksum. Source and destination are literal app strings; do not pad them internally for the checksum.

### Text Examples

Source `N0CALL`, blank destination, text `A`:

```text
printable: $$Msg,N0CALL,,0011B4AA\r\0
hex:       24 24 4D 73 67 2C 4E 30 43 41 4C 4C 2C 2C 30 30 31 31 42 34 41 41 0D 00
```

Breakdown:

| Bytes | Meaning |
|---|---|
| `$$Msg,` | RS-MS1 text marker |
| `N0CALL` | source |
| `,,` | blank destination between commas |
| `0011B4` | text control with address checksum |
| first `A` | message byte `0x41` |
| second `A` | payload checksum `0x41` |
| `0D 00` | CR and NUL terminator |

Source `N0CALL`, destination `CQCQCQ`, text `Hello, world`:

```text
printable: $$Msg,N0CALL,CQCQCQ,001170Hello\xEF\xAC worldh\r\0
hex:       24 24 4D 73 67 2C 4E 30 43 41 4C 4C 2C 43 51 43 51 43 51 2C 30 30 31 31 37 30 48 65 6C 6C 6F EF AC 20 77 6F 72 6C 64 68 0D 00
```

Notable bytes:

- `001170` changes because destination `CQCQCQ` is included in the address checksum.
- Text comma `0x2C` is escaped as `EF AC`.
- Payload checksum for `Hello, world` is `0x68`, printable `h`.

Regression string `Seema a lot more reliable`:

```text
printable: $$Msg,N0CALL,,0011B4Seema a lot more reliable\x0E\r\0
hex:       24 24 4D 73 67 2C 4E 30 43 41 4C 4C 2C 2C 30 30 31 31 42 34 53 65 65 6D 61 20 61 20 6C 6F 74 20 6D 6F 72 65 20 72 65 6C 69 61 62 6C 65 0E 0D 00
```

The payload checksum is raw `0x0E`. RS-MS1 accepts that byte raw. Over-escaping every byte below `0x20` breaks this case.

## RS-MS1 Escaping

Observed escape form:

```text
wire EF xx -> original byte xx ^ 0x80
original byte B -> wire EF (B ^ 0x80)
```

Observed originals requiring escaping:

```text
00, 0D, 11, 13, 1A, 24, 2C, E7, EF, FD, FE, FF
```

Examples:

| Original | Wire bytes | Meaning |
|---|---|---|
| `00` | `EF 80` | NUL in payload/checksum area |
| `0D` | `EF 8D` | CR in payload/checksum area |
| `24` | `EF A4` | dollar sign |
| `2C` | `EF AC` | comma |
| `EF` | `EF 6F` | escape byte itself |
| `FE` | `EF 7E` | high checksum/data byte |

Inbound parsing must unescape before validating the RS-MS1 text checksum.

## RS-MS1 Picture Frames

Picture frames use:

```text
$$Pic,<from>,<to>,<sequence><check><escaped_picture_payload>\r
```

There is no trailing NUL after picture frames.

Picture control bytes:

```text
sequence = picture index byte
offset   = (0x7C + sum(ascii(from)) + sum(ascii(to))) & 0xFF
check    = (sequence + offset) & 0xFF
control  = uppercase_hex(sequence) + uppercase_hex(check)
```

For a new picture, increment `sequence`. For a retry or block repair of the same picture, reuse the same sequence.

Neutral control examples:

| Source | Destination | Sequence | Offset | Check | Control |
|---|---:|---:|---:|---:|---|
| `N0CALL` | blank | `0x01` | `0x16` | `0x17` | `0117` |
| `N0CALL` | `CQCQCQ` | `0x01` | `0xD2` | `0xD3` | `01D3` |
| `W1AW` | `N0CALL` | `0x44` | `0x36` | `0x7A` | `447A` |

Picture payload records are tiled JPEG fragments:

```text
<record> <x> <y> <jpeg_scan_payload> <tile_checksum>
tile_checksum = sum(record + x + y + jpeg_scan_payload) & 0xFF
```

Observed record bytes:

| Record | Image size | Tile grid |
|---|---|---|
| `09` | 320 x 240 | 20 x 15 tiles |
| `12` | 640 x 480 | 40 x 30 tiles |

Each tile is an independent 16 x 16 JPEG scan payload. Successful outbound host-generated pictures used baseline JPEG 4:2:0/subsampling-2 tiles with metadata disabled.

Firmware direction for picture work:

- Put JPEG resize/tile/encode work on the browser, host, or a companion tool.
- Let the T-Beam stream already-built `$$Pic` frames through RF/Bluetooth.
- Add RX picture capture before TX picture generation.
- Keep picture frames separate from `/api/chat`; use a picture-specific endpoint or debug endpoint.

## RF Segmentation And Padding

RS-MS1 text and DPRS strings are app-level byte streams. D-Star RF then splits those bytes into normal DV slow data or DV fast data.

V0.1 web-originated RS-MS1 text uses normal DV slow app data and no added fill padding:

```text
AppDataTxLeadFillFrames=0
AppDataTxTrailFillFrames=0
```

The hidden config keys remain available for compatibility testing and are bounded to `0..64`. Fill frames are not part of the RS-MS1 payload and are not included in RS-MS1 checksums.

## Firmware Test Strings

Use short strings when bench testing through RS-MS1A/RS-MS1I:

```text
A
Hello, world
Seema a lot more reliable
Cost $5
```

These cover:

| String | Exercise |
|---|---|
| `A` | printable payload checksum |
| `Hello, world` | escaped comma |
| `Seema a lot more reliable` | raw control-range checksum `0x0E` |
| `Cost $5` | escaped dollar sign |

## Sources

- Jonathan Naylor, G4KLX, "The Format of D-Star Slow Data", version 0.2. Mirror: https://www.qsl.net/kb9mwr/projects/dv/dstar/Slow%20Data.pdf
- KB9MWR D-Star reference archive, including DV packet, GPS, and D-Star frame documents: https://www.qsl.net/kb9mwr/projects/dv/dstar/
- G4KLX MMDVMHost source tree, used as a practical implementation reference for D-Star data handling: https://github.com/g4klx/MMDVMHost
- This firmware's `lib/DSTAR` implementation for RF header CRC/FEC/interleaving and `lib/DStarDV` for slow/fast app-data packetization.
- Sanitized RS-MS1 reverse-engineering notes in `docs/rs-ms1-bluetooth-spp-protocol.md`.
