# RS-MS1 Bluetooth SPP Protocol Notes

Scope: app-level RS-MS1A / RS-MS1I traffic over Bluetooth SPP between the app and a radio or radio emulator. This is separate from the D-Star RF DV slow-data and fast-data transport layers.

These notes are sanitized for publication. Raw lab captures may contain operator callsigns and should not be published without a separate scrub.

For the broader non-voice D-Star data layer map, DPRS examples, picture checksum context, and public source list, see `docs/d-star-nonvoice-data-protocol.md`.

## D-Star Data Layers

Do not collapse these into one concept:

| Layer | Purpose | Firmware handling |
|---|---|---|
| Native DV TX Message | Radio display message, normally 20 characters | Config tab `Native DV`; sent with D-Star voice/data frames |
| RS-MS1 text | App-to-app text chat used by RS-MS1A / RS-MS1I | Messages tab; framed as `$$Msg` app data |
| DPRS/GPS app data | APRS-style position text in the D-Star data lane | Captured as non-message app data, not shown as RS-MS1 chat |
| RS-MS1 picture | App-to-app image transfer | Parsed/documented separately from text |
| D-Star fill/sync frames | RF transport idle/sync/settling frames | Not part of the RS-MS1 payload |

The T-Beam web Messages tab sends RS-MS1 text over D-Star DV app data, defaulting to normal data unless web text fast-data TX is enabled. The Bluetooth RS-MS1 bridge remains separate and should continue to pass app traffic through without changing the RS-MS1 payload grammar.

## Text Frames

Text messages use this byte shape:

```text
$$Msg,<from>,<to>,0011<addr_checksum><escaped_text><escaped_text_checksum>\r\0
```

Field meaning:

| Bytes | Meaning |
|---|---|
| `$$Msg,` | RS-MS1 text frame marker |
| `<from>` | Literal source string. Do not pad or trim beyond the configured transmitted string. |
| `,` | Field separator |
| `<to>` | Literal destination string. May be blank. |
| `,` | Field separator |
| `0011` | Text-frame control prefix |
| `<addr_checksum>` | Two uppercase hex characters generated from `<from>` and `<to>` |
| `<escaped_text>` | User text after applying RS-MS1 escaping to reserved bytes |
| `<escaped_text_checksum>` | Additive checksum byte for the unescaped text, escaped only if reserved |
| `\r\0` | Text frame terminator |

The address byte in `0011xx` is generated from the literal source and destination strings:

```text
addr_checksum = (0x1A + sum(ascii(from)) + sum(ascii(to))) & 0xFF
```

The text payload checksum is generated from the unescaped text bytes:

```text
text_checksum = sum(unescaped_text_bytes) & 0xFF
```

RS-MS1 rejects text frames when either checksum is wrong. Source and destination are literal app strings, not hidden padded fields.

Neutral address checksum examples:

```text
N0CALL + blank     -> 0011B4
N0CALL + CQCQCQ    -> 001170
AAAAAAAA + blank   -> 001122
ZZZZZZZZ + blank   -> 0011EA
```

### Annotated Minimal Packet

Text `A` from `N0CALL` to a blank app-level destination:

```text
$$Msg,N0CALL,,0011B4AA\r\0
```

Breakdown:

| Portion | Meaning |
|---|---|
| `$$Msg,` | RS-MS1 text frame marker |
| `N0CALL` | source |
| `,,` | separator, blank destination, separator |
| `0011` | control prefix |
| `B4` | `(0x1A + sum("N0CALL") + sum("")) & 0xFF` |
| first `A` | text payload byte `0x41` |
| second `A` | text checksum `sum("A") & 0xFF == 0x41` |
| `\r\0` | terminator |

The repeated `A` is intentional: the first byte is the message text and the second byte is the checksum.

## Escaping

Escaped bytes on the wire use:

```text
EF xx -> xx ^ 0x80
```

Outbound text uses the inverse operation for reserved bytes, including the final text checksum byte when that checksum is a reserved byte:

```text
reserved byte B -> EF (B ^ 0x80)
```

Observed reserved originals include:

```text
00, 0D, 11, 13, 1A, 24, 2C, E7, EF, FD, FE, FF
```

Current firmware outbound escaping intentionally follows that reserved set. Do not assume every byte below `0x20` is escaped. For example, checksum `0x0E` must be transmitted raw; over-escaping it as `EF 8E` makes RS-MS1 reject the message.

Inbound parsers should accept `EF xx` anywhere inside the text/checksum payload and unescape before validating checksums. Do not treat raw commas inside message text as field separators; commas in payload text are escaped as `EF AC`.

### Text Packet Examples

The examples below use neutral callsigns. Printable strings show non-printable bytes as `\xNN`; hex strings show the exact bytes.

#### Blank Destination, Printable Checksum

Source `N0CALL`, blank destination, text `A`:

```text
frame: $$Msg,N0CALL,,0011B4AA\x0D\x00
hex:   24 24 4D 73 67 2C 4E 30 43 41 4C 4C 2C 2C 30 30 31 31 42 34 41 41 0D 00
```

Fields:

| Field | Value |
|---|---|
| source | `N0CALL` |
| destination | blank |
| address checksum | `B4` |
| text bytes | `41` |
| text checksum | `41` |

#### CQCQCQ Destination

Source `N0CALL`, destination `CQCQCQ`, text `A`:

```text
frame: $$Msg,N0CALL,CQCQCQ,001170AA\x0D\x00
hex:   24 24 4D 73 67 2C 4E 30 43 41 4C 4C 2C 43 51 43 51 43 51 2C 30 30 31 31 37 30 41 41 0D 00
```

Only the address checksum changes from `B4` to `70` because the destination string is now included in the address checksum.

#### Escaped Comma In Text

Source `N0CALL`, blank destination, text `Hello, world`:

```text
frame: $$Msg,N0CALL,,0011B4Hello\xEF\xAC worldh\x0D\x00
hex:   24 24 4D 73 67 2C 4E 30 43 41 4C 4C 2C 2C 30 30 31 31 42 34 48 65 6C 6C 6F EF AC 20 77 6F 72 6C 64 68 0D 00
```

Fields:

| Field | Value |
|---|---|
| escaped comma | `2C -> EF AC` |
| unescaped text checksum | `68`, printable `h` |

The checksum is computed over the original unescaped bytes, including the comma.

#### Raw Control-Range Checksum

Source `N0CALL`, blank destination, text `Seema a lot more reliable`:

```text
frame: $$Msg,N0CALL,,0011B4Seema a lot more reliable\x0E\x0D\x00
hex:   24 24 4D 73 67 2C 4E 30 43 41 4C 4C 2C 2C 30 30 31 31 42 34 53 65 65 6D 61 20 61 20 6C 6F 74 20 6D 6F 72 65 20 72 65 6C 69 61 62 6C 65 0E 0D 00
```

Fields:

| Field | Value |
|---|---|
| text checksum | `0E` |
| escaping | none for `0E` |

This case is important. `0E` is below `0x20`, but RS-MS1 accepts it raw and rejects the over-escaped form `EF 8E`.

#### Escaped Dollar Sign

Source `W1AW`, destination `N0CALL`, text `Cost $5`:

```text
frame: $$Msg,W1AW,N0CALL,0011D4Cost \xEF\xA45\x12\x0D\x00
hex:   24 24 4D 73 67 2C 57 31 41 57 2C 4E 30 43 41 4C 4C 2C 30 30 31 31 44 34 43 6F 73 74 20 EF A4 35 12 0D 00
```

Fields:

| Field | Value |
|---|---|
| source | `W1AW` |
| destination | `N0CALL` |
| address checksum | `D4` |
| escaped dollar | `24 -> EF A4` |
| text checksum | `12`, transmitted raw |

## DPRS/GPS App Data

GPS/DPRS lines are also carried in the D-Star app-data lane, but they are not RS-MS1 text chat frames. A typical received shape is:

```text
$$CRC<crc>,<aprs_payload>
```

Neutral example shape:

```text
$$CRC????,N0CALL-7>API52,DSTAR*:!3401.08N/11827.46W[/
```

Fields:

| Portion | Meaning |
|---|---|
| `$$CRC` | DPRS/APRS-style app-data prefix |
| `<crc>` | DPRS checksum/control field; not the RS-MS1 text checksum |
| `N0CALL-7>API52,DSTAR*:` | APRS-style source/path/application header |
| `!3401.08N/11827.46W[/` | APRS-style position payload |

The web Messages parser should classify these as non-message app data. They should not appear as RS-MS1 text chat and they are not evidence of a malformed `$$Msg` frame.

## RF Transport And Fill Padding

The RS-MS1 text frame is an app-level byte stream. It is then segmented into D-Star DV app-data frames for RF transmission. Web-originated text defaults to normal DV app data, but can be sent with D-Star DV Fast Data when explicitly enabled.

Normal web-originated text now transmits with no extra D-Star fill padding:

```text
AppDataTxLeadFillFrames=0
AppDataTxTrailFillFrames=0
```

Those keys remain available as hidden advanced `config.txt` compatibility options. They are bounded to `0..64` and are subtracted from RF app-data capacity before a message is queued. Use them only if a receiver demonstrably needs extra settling margin.

Fill frames are not part of the RS-MS1 payload. They must not be included in the `$$Msg` checksum, and they should not be displayed as received text.

## Picture Frames

Picture frames use:

```text
$$Pic,<from>,<to>,<control><escaped_picture_payload>\r
```

Picture frames are CR-terminated and do not include a trailing NUL.

The four hex characters in `<control>` are two bytes:

```text
picture_number_hex = two uppercase ASCII hex digits for the picture index byte
check    = (
  0x58
  + sum(ascii(from))
  + sum(ascii(to))
  + sum(ascii(picture_number_hex))
) & 0xFF
control  = <sequence><check>
```

For a new picture, increment the sequence. For retry or block repair of the same picture, reuse the same sequence. Do not use the older `0x7C + source + destination + numeric_sequence` shortcut.

Picture payload tiles are independent 16 x 16 JPEG scan payloads:

```text
<record> <x> <y> <jpeg_scan_payload> <tile_checksum>
tile_checksum = sum(record + x + y + jpeg_scan_payload) & 0xFF
```

Observed record bytes:

```text
00 = 160x120, quality 25%, 10 x 8 tiles
01 = 160x120, quality 50%, 10 x 8 tiles
02 = 160x120, quality 75%, 10 x 8 tiles
08 = 320x240, quality 25%, 20 x 15 tiles
09 = 320x240, quality 50%, 20 x 15 tiles
0A = 320x240, quality 75%, 20 x 15 tiles
10 = 640x480, quality 25%, 40 x 30 tiles
11 = 640x480, quality 50%, 40 x 30 tiles
12 = 640x480, quality 75%, 40 x 30 tiles
```

Image encoding should stay on a host or companion tool where possible. The T-Beam firmware should act as a gateway for host-generated `$$Pic` frames rather than attempting JPEG tiling on-device.

Attached picture text uses a normal `$$Msg` frame with a raw binding suffix after the escaped text checksum:

```text
,<picture_number_hex><suffix_checksum>
suffix_checksum = sum(ascii(picture_number_hex)) & 0xFF
```

## Firmware Checklist

Current firmware expectations:

| Behavior | Required result |
|---|---|
| Web RS-MS1 text send | Build `$$Msg` frames automatically from configured source/destination and user text |
| Native DV text send | Keep separate from RS-MS1 text; native DV remains a 20-character radio message |
| Address checksum | Generate `0011xx` from literal source/destination strings |
| Text checksum | Sum unescaped text bytes, append one checksum byte, escape it only if reserved |
| Text escaping | Escape only the observed reserved byte set; do not escape every byte below `0x20` |
| Inbound text validation | Unescape payload before checksum validation |
| Inbound DPRS/GPS | Treat `$$CRC...` as non-message app data, not RS-MS1 chat |
| RF padding | Default to no extra fill frames; keep hidden config option for receiver compatibility |
| Public examples | Use neutral callsigns and scrub raw captures before publication |

Regression strings worth testing:

```text
A
Hello, world
Seema a lot more reliable
Cost $5
```

These exercise printable checksums, escaped comma, raw checksum `0x0E`, and escaped dollar sign respectively.
