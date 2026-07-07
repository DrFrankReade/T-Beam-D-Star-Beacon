# RS-MS1A Bluetooth SPP Picture Format Standard

Date: 2026-07-06

Scope: app-level RS-MS1A picture traffic over Bluetooth SPP. This is the host-to-radio/app protocol, not D-STAR RF DV framing.

These notes are sanitized for publication.

## Frame

Picture frames are CR-terminated:

```text
$$Pic,<source>,<destination>,<picture_control><escaped_picture_payload>\r
```

`<source>` and `<destination>` are the visible ASCII strings used by RS-MS1A.

## Picture Control

`picture_control` is four uppercase ASCII hex characters:

```text
picture_control = <picture_number_hex><check_hex>
```

`picture_number_hex` is the one-byte picture number rendered as two uppercase hex characters. RS-MS1A displays this byte as an unsigned decimal picture number.

The second byte is a required check byte:

```text
check = (
  0x58
  + sum(ascii(source))
  + sum(ascii(destination))
  + sum(ascii(picture_number_hex))
) & 0xFF
```

Use the literal visible source and destination strings. Do not pad, trim, or normalize them before computing the check byte.

Use a new picture number for a new picture. Reuse the same picture number only when retransmitting tiles to repair or retry the same picture.

## Tile Payload

Picture payloads are tiled into 16 x 16 JPEG scan payloads. Tiles are sent left-to-right by row, then top-to-bottom.

Unescaped tile payload:

```text
<record> <x> <y> <jpeg_scan_payload> <tile_checksum>
```

Tile checksum:

```text
tile_checksum = sum(record + x + y + jpeg_scan_payload) & 0xFF
```

Observed and validated record bytes:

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

The 160 x 120 mode uses a 160 x 128 tiled canvas, padded to a full 16-pixel tile row.

## JPEG Table Selection

Outbound tile payloads use independent 16 x 16 baseline JPEG scan payloads with 4:2:0 chroma subsampling.

The current phone-side visual best mapping, selected from a full-image matrix on 2026-07-06, is:

```text
RS-MS1 quality 25 -> IJG/libjpeg q25
RS-MS1 quality 50 -> IJG/libjpeg q50
RS-MS1 quality 75 -> IJG/libjpeg q75
```

This result was subjective but consistent across 160 x 120, 320 x 240, and 640 x 480 test images. Keep the mapping editable in code; do not hard-code unrelated assumptions into the protocol parser.

## Escaping

Checksums are computed before escaping. The current escape mechanism is:

```text
escaped byte = EF, original_byte ^ 0x80
```

Observed escaped original bytes include:

```text
00, 0D, 11, 13, 1A, 24, 2C, E7, EF, FD, FE, FF
```

## Metadata

Metadata frames are not required for outbound generated pictures. A receive-only capture of RS-MS1A Picture 6 produced 300 tile frames, record `0x0A`, and no metadata frames.

Changing the observed metadata byte that had looked picture-number-like did not change the displayed picture number in accepted outbound tests. The displayed picture number comes from the first byte of `picture_control`.

An inbound 640 x 480 capture with attached text and location produced:

```text
control = 128D
picture number = 0x12 / decimal 18
record = 0x11 = 640x480 quality 50%
tiles = 1200/1200, grid 40 x 30, bad tile checksums = 0
```

That capture repeated one metadata record 60 times, once per 20 picture tiles:

```text
60 34 16 88 00 01 01 17 38 31 00 00 B4
```

The last metadata byte is an additive checksum over the preceding metadata bytes.

## Attached Message And Location

The 640 x 480 capture also included a normal `$$Msg` frame before the picture tiles. The text message body checksum still matched the text checksum rule. After the text checksum byte, RS-MS1A appended a picture binding suffix:

```text
,<picture_number_hex><suffix_checksum_byte>
```

For the observed picture number `0x12`, the suffix was:

```text
2C 31 32 63
"," "1" "2" 0x63
```

`0x63` equals `sum(ascii("12")) & 0xFF`.

An outbound strip-only attachment matrix later validated this suffix for generated traffic. RS-MS1A displayed multiple pictures with attached text apparently bound to the matching picture numbers.

The same capture repeated a D-PRS/APRS-looking location sideband frame 60 times, also once per 20 picture tiles:

```text
$$CRC????,<source-ssid>>API31,DSTAR*:!DDMM.hhN/DDDMM.hhW>/RS-MS1A TX Picture
```

The `CRC????` field is CRC-16/X-25 over the APRS/D-PRS body plus `\r`:

```text
crc_input = <source-ssid>>API31,DSTAR*:!DDMM.hhN/DDDMM.hhW>/RS-MS1A TX Picture\r
poly/reflected = 0x8408
init = 0xFFFF
xorout = 0xFFFF
```

This matched the known zero-coordinate and nonzero-coordinate captures. Generated outbound D-PRS frames using this CRC model were sent with the accepted attachment matrix. RS-MS1A did not expose coordinates in the tested UI, so the coordinate display path remains accepted for the current milestone but not independently visible on the phone.

The capture gateway now classifies `$$CRC...` frames separately as D-PRS/location frames instead of treating them as random unknown traffic.

## Duplicate Tail Artifacts

Raw receive capture `unified_receive_tail_artifact_raw_20260706_135816` proved that some short `APP_UNKNOWN` records are not metadata. They are duplicate suffixes of earlier valid raw app frames. In that run, 15 unknown records were present:

```text
14 matched suffixes of previous $$Pic frames
1 matched the suffix of a previous $$CRC D-PRS/location frame
3 of the picture-frame suffixes also matched pure tile-payload tails
```

These records are already visible in firmware `APP_FRAME` raw output as standalone CR-terminated frames, so they are not created by the host-side report generator. Treat them as transport/framing artifacts unless a future capture shows a stable non-suffix structure.

Special black-box ESP32 firmware later buffered raw Bluetooth bytes in RAM and printed only low-rate counters. That capture still found duplicate suffix frames, including five duplicate suffixes during the first complete 320 x 240 Q50 transfer. This makes host-side parsing and serial debug logging very unlikely as the direct cause.

Implementation rule:

```text
Receive path: ignore duplicate suffix fragments that match a prior valid app-frame tail.
Transmit path: do not synthesize duplicate suffix fragments.
```

Canonical outbound picture-with-attachment traffic should consist only of the intentional app frames:

```text
optional $$Msg frame with picture binding suffix
optional repeated $$CRC D-PRS/location frame, if RS-MS1A requires repetition for display
$$Pic metadata frames only if a future outbound test proves they are required
$$Pic tile frames
```

## Validation

The earlier row-only proof matrix displayed the following picture numbers in RS-MS1A:

```text
68, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 16, 17, 25, 73,
112, 113, 114, 115, 116, 117, 122, 127, 128, 138, 144,
239, 254, 255, 73
```

That run varied source, destination, resolution, quality record, picture number, and generated image pattern. It validates the `0x58 + source + destination + ASCII(picture_number_hex)` picture-control check rule.

The stress matrix also displayed all expected row-only pictures:

```text
68, 12, 13, 14, 15, 16, 26, 31, 32, 44, 63, 74, 90, 111,
126, 129, 153, 160, 170, 192, 204, 221, 238, 253, 73,
48, 49, 50, 51, 52, 53, 54, 55, 56, 57, 58, 59, 255, 73
```

The stress run included low hex-letter picture numbers, max-length and short source/destination strings, all resolution/quality record classes, high picture numbers, generated check-byte values including reserved/escaped byte values, and generated image stress patterns.

The outbound attachment strip matrix displayed:

```text
68, 1, 2, 3, 4, 5, 6, 112, 113, 114, 118, 119, 120, 121, 73
```

That run used the same `0x58 + source + destination + ASCII(picture_number_hex)` picture check rule, all three resolution classes, all three quality record classes, alternate source/destination strings, attached text, and generated D-PRS/location sideband frames. Text attachment was visibly successful for multiple pictures. Coordinate display was not exposed by RS-MS1A during the test.

Row-only transmission of a selected tile row is valid for fast header and tiling verification. Full-image sends should still be used for final visual image-quality validation.
