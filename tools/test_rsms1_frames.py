import unittest


ESCAPED_BYTES = {0x00, 0x0D, 0x11, 0x13, 0x1A, 0x24, 0x2C, 0xE7, 0xEF, 0xFD, 0xFE, 0xFF}
HEX_DIGITS = "0123456789ABCDEF"


def address_checksum(source: str, destination: str) -> int:
    return (0x1A + sum(source.encode("ascii")) + sum(destination.encode("ascii"))) & 0xFF


def text_checksum(text: bytes) -> int:
    return sum(text) & 0xFF


def escape_byte(value: int) -> bytes:
    if value in ESCAPED_BYTES:
        return bytes((0xEF, value ^ 0x80))
    return bytes((value,))


def escape_payload(payload: bytes) -> bytes:
    out = bytearray()
    for value in payload:
        out.extend(escape_byte(value))
    return bytes(out)


def unescape_payload(payload: bytes) -> bytes:
    out = bytearray()
    i = 0
    while i < len(payload):
        value = payload[i]
        if value == 0xEF:
            i += 1
            if i >= len(payload):
                raise ValueError("truncated escape")
            value = payload[i] ^ 0x80
        out.append(value)
        i += 1
    return bytes(out)


def canonicalize_six_hex(value: str) -> str | None:
    out = []
    for ch in value:
        if ch in HEX_DIGITS:
            out.append(ch)
            continue
        if "a" <= ch <= "f":
            out.append(ch.upper())
            continue
        distances = [(ord(ch) ^ ord(candidate)).bit_count() for candidate in HEX_DIGITS]
        best = min(distances)
        if best > 1 or distances.count(best) != 1:
            return None
        out.append(HEX_DIGITS[distances.index(best)])
    return "".join(out)


def build_message(source: str, destination: str, text: str) -> bytes:
    text_bytes = text.encode("ascii")
    control = f"0011{address_checksum(source, destination):02X}"
    return (
        f"$$Msg,{source},{destination},{control}".encode("ascii")
        + escape_payload(text_bytes + bytes((text_checksum(text_bytes),)))
        + b"\r\x00"
    )


def build_picture_bound_message(source: str, destination: str, text: str, picture_number: int) -> bytes:
    text_bytes = text.encode("ascii")
    control = f"0011{address_checksum(source, destination):02X}"
    picture_hex = f"{picture_number:02X}".encode("ascii")
    suffix_checksum = sum(picture_hex) & 0xFF
    return (
        f"$$Msg,{source},{destination},{control}".encode("ascii")
        + escape_payload(text_bytes + bytes((text_checksum(text_bytes),)))
        + b"," + picture_hex + bytes((suffix_checksum,))
        + b"\r\x00"
    )


def parse_message(frame: bytes):
    body = frame.rstrip(b"\x00\r")
    parts = body.split(b",", 3)
    if len(parts) != 4 or parts[0] != b"$$Msg":
        raise ValueError("bad header")
    source = parts[1].decode("ascii")
    destination = parts[2].decode("ascii")
    control = parts[3][:6].decode("ascii")
    if (len(control) != 6 or not all(c in HEX_DIGITS or "a" <= c <= "f" for c in control) or
            not control.startswith("0011")):
        recovered = canonicalize_six_hex(control)
        if recovered is not None:
            control = recovered
    control = control.upper()
    payload = unescape_payload(parts[3][6:])
    binding = None
    checksum_index = len(payload) - 1
    if len(payload) >= 5 and payload[-4] == 0x2C and all(chr(ch).upper() in HEX_DIGITS for ch in payload[-3:-1]):
        suffix_checksum = (payload[-3] + payload[-2]) & 0xFF
        if payload[-1] == suffix_checksum:
            binding = int(bytes(payload[-3:-1]).decode("ascii"), 16)
            checksum_index = len(payload) - 5
    text = payload[:checksum_index]
    checksum = payload[checksum_index]
    if control != f"0011{address_checksum(source, destination):02X}":
        raise ValueError("bad address checksum")
    if checksum != text_checksum(text):
        raise ValueError("bad text checksum")
    return source, destination, control, text.decode("ascii"), binding


def picture_check(source: str, destination: str, sequence: int) -> int:
    picture_hex = f"{sequence:02X}".encode("ascii")
    return (0x58 + sum(source.encode("ascii")) + sum(destination.encode("ascii")) + sum(picture_hex)) & 0xFF


def picture_control(source: str, destination: str, sequence: int) -> str:
    return f"{sequence:02X}{picture_check(source, destination, sequence):02X}"


def picture_control_matches(source: str, destination: str, sequence: int, check: int) -> bool:
    return check == picture_check(source, destination, sequence)


def picture_payload_checksum(payload_without_checksum: bytes) -> int:
    return sum(payload_without_checksum) & 0xFF


def picture_geometry(record: int):
    if 0x00 <= record <= 0x02:
        return 160, 128, 10, 8
    if 0x08 <= record <= 0x0A:
        return 320, 240, 20, 15
    if 0x10 <= record <= 0x12:
        return 640, 480, 40, 30
    return None


def picture_quality(record: int) -> int:
    if picture_geometry(record) is None:
        return 0
    return (25, 50, 75)[record & 0x07]


def build_picture_tile(source: str, destination: str, sequence: int, record: int, x: int, y: int, scan: bytes) -> bytes:
    payload = bytes((record, x, y)) + scan
    return (
        f"$$Pic,{source},{destination},{picture_control(source, destination, sequence)}".encode("ascii")
        + escape_payload(payload + bytes((picture_payload_checksum(payload),)))
        + b"\r"
    )


def build_picture_metadata(source: str, destination: str, sequence: int) -> bytes:
    payload = bytes.fromhex("60 34 01 08 00 01 01 18 27 49 00 00")
    return (
        f"$$Pic,{source},{destination},{picture_control(source, destination, sequence)}".encode("ascii")
        + escape_payload(payload + bytes((picture_payload_checksum(payload),)))
        + b"\r"
    )


def parse_picture_tile(frame: bytes):
    body = frame.rstrip(b"\r")
    parts = body.split(b",", 3)
    if len(parts) < 3 or parts[0] != b"$$Pic":
        raise ValueError("bad picture header")
    source = parts[1].decode("ascii")
    if len(parts) == 4:
        destination = parts[2].decode("ascii")
        rest = parts[3]
        control = rest[:4].decode("ascii")
        payload_bytes = rest[4:]
    else:
        recovered = None
        rest = parts[2]
        for control_start in range(0, min(8, len(rest) - 4) + 1):
            destination_candidate = rest[:control_start].decode("ascii")
            control_candidate = rest[control_start:control_start + 4].decode("ascii", "ignore")
            if len(control_candidate) != 4 or any(ch not in HEX_DIGITS for ch in control_candidate.upper()):
                continue
            candidate_payload = unescape_payload(rest[control_start + 4:])
            if (len(candidate_payload) >= 2 and
                    candidate_payload[-1] == picture_payload_checksum(candidate_payload[:-1])):
                recovered = destination_candidate, control_candidate.upper(), rest[control_start + 4:]
                break
        if recovered is None:
            raise ValueError("bad picture header")
        destination, control, payload_bytes = recovered
    sequence = int(control[:2], 16)
    check = int(control[2:], 16)
    payload = unescape_payload(payload_bytes)
    if payload[-1] != picture_payload_checksum(payload[:-1]):
        raise ValueError("bad picture payload checksum")
    geometry = picture_geometry(payload[0])
    if geometry is None or payload[1] >= geometry[2] or payload[2] >= geometry[3]:
        raise ValueError("bad picture tile coordinate")
    return source, destination, control, payload[0], payload[1], payload[2], payload[3:-1]


class RsMs1FrameTests(unittest.TestCase):
    def test_known_address_checksums(self):
        self.assertEqual(address_checksum("N0CALL L", ""), 0x20)
        self.assertEqual(address_checksum("N0CALL L", "CQCQCQ"), 0xDC)
        self.assertEqual(address_checksum("AAAAAAAA", ""), 0x22)
        self.assertEqual(address_checksum("ZZZZZZZZ", ""), 0xEA)

    def test_observed_escaping(self):
        self.assertEqual(escape_byte(0x2C), bytes.fromhex("EF AC"))
        self.assertEqual(escape_byte(0x11), bytes.fromhex("EF 91"))
        self.assertEqual(escape_byte(0xFE), bytes.fromhex("EF 7E"))
        self.assertEqual(unescape_payload(bytes.fromhex("EF AC EF 91 EF 7E")), bytes((0x2C, 0x11, 0xFE)))

    def test_build_and_parse_blank_destination(self):
        frame = build_message("N0CALL L", "", "Basta!")
        self.assertTrue(frame.startswith(b"$$Msg,N0CALL L,,001120"))
        self.assertEqual(parse_message(frame), ("N0CALL L", "", "001120", "Basta!", None))

    def test_build_and_parse_destination(self):
        frame = build_message("N0CALL L", "CQCQCQ", "Seems a lot more reliable")
        self.assertTrue(frame.startswith(b"$$Msg,N0CALL L,CQCQCQ,0011DC"))
        self.assertEqual(parse_message(frame), ("N0CALL L", "CQCQCQ", "0011DC", "Seems a lot more reliable", None))

    def test_parse_one_bit_lowercase_control_corruption(self):
        frame = build_message("N0CALL", "CQCQCQ", "rx after flash")
        self.assertIn(b"001170", frame)
        self.assertEqual(
            parse_message(frame.replace(b"001170", b"0011w0", 1)),
            ("N0CALL", "CQCQCQ", "001170", "rx after flash", None),
        )

    def test_reject_bad_checksums(self):
        frame = build_message("N0CALL L", "CQCQCQ", "sad panda")
        self.assertIn(b"0011DC", frame)
        with self.assertRaises(ValueError):
            parse_message(frame.replace(b"0011DC", b"0011DD", 1))
        with self.assertRaises(ValueError):
            parse_message(frame.replace(b"sad", b"sax", 1))

    def test_known_picture_controls(self):
        self.assertEqual(picture_control("N0CALL", "", 0x01), "0153")
        self.assertEqual(picture_control("N0CALL", "CQCQCQ", 0x01), "010F")
        self.assertEqual(picture_control("N0CALL", "CQCQCQ", 0x44), "4416")
        self.assertEqual(picture_control("W1AW", "CQCQCQ", 0x44), "449C")
        self.assertEqual(picture_control("K1ABC", "CQCQCQ", 0x44), "44BE")
        self.assertEqual(picture_control("N7TEST", "CQCQCQ", 0x44), "4441")
        self.assertEqual(picture_control("ZZZZZZZZ", "CQCQCQ", 0x44), "444C")

    def test_picture_control_uses_ascii_picture_number_not_numeric_sequence(self):
        old_shortcut = (0x7C + sum(b"N0CALL") + sum(b"CQCQCQ") + 0x01) & 0xFF
        self.assertEqual(old_shortcut, 0xD3)
        self.assertEqual(picture_control("N0CALL", "CQCQCQ", 0x01), "010F")
        self.assertTrue(picture_control_matches("N0CALL", "CQCQCQ", 0x01, 0x0F))
        self.assertFalse(picture_control_matches("N0CALL", "CQCQCQ", 0x01, old_shortcut))

    def test_build_and_parse_picture_bound_text(self):
        frame = build_picture_bound_message("N0CALL", "CQCQCQ", "Attached text", 0x12)
        self.assertTrue(frame.startswith(b"$$Msg,N0CALL,CQCQCQ,001170"))
        self.assertIn(bytes.fromhex("2C 31 32 63"), frame)
        self.assertEqual(parse_message(frame), ("N0CALL", "CQCQCQ", "001170", "Attached text", 0x12))

    def test_picture_record_geometry_and_quality_matrix(self):
        expected = {
            0x00: ((160, 128, 10, 8), 25),
            0x01: ((160, 128, 10, 8), 50),
            0x02: ((160, 128, 10, 8), 75),
            0x08: ((320, 240, 20, 15), 25),
            0x09: ((320, 240, 20, 15), 50),
            0x0A: ((320, 240, 20, 15), 75),
            0x10: ((640, 480, 40, 30), 25),
            0x11: ((640, 480, 40, 30), 50),
            0x12: ((640, 480, 40, 30), 75),
        }
        for record, (geometry, quality) in expected.items():
            self.assertEqual(picture_geometry(record), geometry)
            self.assertEqual(picture_quality(record), quality)
        self.assertIsNone(picture_geometry(0x03))
        self.assertEqual(picture_quality(0x60), 0)

    def test_build_and_parse_picture_tile(self):
        frame = build_picture_tile("N0CALL", "CQCQCQ", 0x44, 0x09, 1, 2, b"ABC,\x11")
        self.assertTrue(frame.startswith(b"$$Pic,N0CALL,CQCQCQ,4416"))
        self.assertIn(bytes.fromhex("EF AC"), frame)
        self.assertIn(bytes.fromhex("EF 91"), frame)
        self.assertEqual(
            parse_picture_tile(frame),
            ("N0CALL", "CQCQCQ", "4416", 0x09, 1, 2, b"ABC,\x11"),
        )

    def test_known_picture_metadata_record_checksum(self):
        frame = build_picture_metadata("N0CALL", "CQCQCQ", 0x44)
        self.assertTrue(frame.startswith(b"$$Pic,N0CALL,CQCQCQ,4416"))
        self.assertIn(bytes.fromhex("60 34 01 08 EF 80 01 01 18 27 49 EF 80 EF 80 27"), frame)

    def test_parse_picture_tile_with_missing_control_comma(self):
        frame = build_picture_tile("N0CALL", "CQCQCQ", 0x44, 0x09, 1, 2, b"ABC")
        recovered = frame.replace(b"CQCQCQ,4416", b"CQCQCQ4416", 1)
        self.assertEqual(
            parse_picture_tile(recovered),
            ("N0CALL", "CQCQCQ", "4416", 0x09, 1, 2, b"ABC"),
        )

    def test_parse_picture_tile_accepts_unresolved_control_byte(self):
        frame = build_picture_tile("N0CALL", "CQCQCQ", 0x44, 0x0A, 1, 2, b"ABC")
        self.assertEqual(
            parse_picture_tile(frame.replace(b"4416", b"44FF", 1)),
            ("N0CALL", "CQCQCQ", "44FF", 0x0A, 1, 2, b"ABC"),
        )

    def test_missing_control_comma_uses_payload_checksum_not_control_checksum(self):
        frame = build_picture_tile("N0CALL", "CQCQCQ", 0x44, 0x0A, 1, 2, b"ABC")
        recovered = frame.replace(b"CQCQCQ,4416", b"CQCQCQ44FF", 1)
        self.assertEqual(
            parse_picture_tile(recovered),
            ("N0CALL", "CQCQCQ", "44FF", 0x0A, 1, 2, b"ABC"),
        )

    def test_reject_bad_picture_checksums(self):
        frame = build_picture_tile("N0CALL", "CQCQCQ", 0x44, 0x09, 0, 0, b"tile")
        self.assertEqual(
            parse_picture_tile(frame.replace(b"4416", b"4417", 1)),
            ("N0CALL", "CQCQCQ", "4417", 0x09, 0, 0, b"tile"),
        )
        with self.assertRaises(ValueError):
            parse_picture_tile(frame.replace(b"tile", b"tild", 1))

    def test_accept_observed_rf_picture_control_mismatch_with_valid_tile_checksum(self):
        frame = build_picture_tile(
            "N0CALL", "CQCQCQ", 0x50, 0x09, 0x13, 0x0E,
            bytes.fromhex("C5 A3 14 B4 62 90 CF"),
        ).replace(picture_control("N0CALL", "CQCQCQ", 0x50).encode("ascii"), b"508F", 1)
        self.assertEqual(
            parse_picture_tile(frame),
            ("N0CALL", "CQCQCQ", "508F", 0x09, 0x13, 0x0E, bytes.fromhex("C5 A3 14 B4 62 90 CF")),
        )


if __name__ == "__main__":
    unittest.main()
