import unittest


ESCAPED_BYTES = {0x00, 0x0D, 0x11, 0x13, 0x1A, 0x24, 0x2C, 0xE7, 0xEF, 0xFD, 0xFE, 0xFF}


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


def build_message(source: str, destination: str, text: str) -> bytes:
    text_bytes = text.encode("ascii")
    control = f"0011{address_checksum(source, destination):02X}"
    return (
        f"$$Msg,{source},{destination},{control}".encode("ascii")
        + escape_payload(text_bytes + bytes((text_checksum(text_bytes),)))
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
    payload = unescape_payload(parts[3][6:])
    text = payload[:-1]
    checksum = payload[-1]
    if control != f"0011{address_checksum(source, destination):02X}":
        raise ValueError("bad address checksum")
    if checksum != text_checksum(text):
        raise ValueError("bad text checksum")
    return source, destination, control, text.decode("ascii")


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
        self.assertEqual(parse_message(frame), ("N0CALL L", "", "001120", "Basta!"))

    def test_build_and_parse_destination(self):
        frame = build_message("N0CALL L", "CQCQCQ", "Seems a lot more reliable")
        self.assertTrue(frame.startswith(b"$$Msg,N0CALL L,CQCQCQ,0011DC"))
        self.assertEqual(parse_message(frame), ("N0CALL L", "CQCQCQ", "0011DC", "Seems a lot more reliable"))

    def test_reject_bad_checksums(self):
        frame = build_message("N0CALL L", "CQCQCQ", "sad panda")
        self.assertIn(b"0011DC", frame)
        with self.assertRaises(ValueError):
            parse_message(frame.replace(b"0011DC", b"0011DD", 1))
        with self.assertRaises(ValueError):
            parse_message(frame.replace(b"sad", b"sax", 1))


if __name__ == "__main__":
    unittest.main()
