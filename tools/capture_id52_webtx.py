import argparse
import datetime as dt
import json
import pathlib
import time
from urllib.parse import urlencode
from urllib.request import ProxyHandler, Request, build_opener

import serial


def escaped(data: bytes) -> str:
    out = []
    for b in data:
        if 0x20 <= b <= 0x7E and b != 0x5C:
            out.append(chr(b))
        elif b == 0x5C:
            out.append("\\\\")
        else:
            out.append(f"\\x{b:02X}")
    return "".join(out)


def hex_bytes(data: bytes) -> str:
    return " ".join(f"{b:02X}" for b in data)


def post_json(opener, url: str, fields: dict, timeout: float):
    body = urlencode(fields).encode("ascii")
    request = Request(url, data=body, method="POST")
    request.add_header("Content-Type", "application/x-www-form-urlencoded")
    with opener.open(request, timeout=timeout) as response:
        return json.loads(response.read().decode("utf-8", "replace"))


def get_json(opener, url: str, timeout: float):
    with opener.open(url, timeout=timeout) as response:
        return json.loads(response.read().decode("utf-8", "replace"))


def log_line(log, line: str):
    stamp = dt.datetime.now().strftime("%H:%M:%S.%f")[:-3]
    rendered = f"{stamp} {line}"
    print(rendered, flush=True)
    log.write(rendered + "\n")
    log.flush()


def main() -> int:
    parser = argparse.ArgumentParser(description="Capture ID-52 USB DV Data while triggering a T-Beam web RS-MS1 TX.")
    parser.add_argument("--serial-port", default="COM5")
    parser.add_argument("--baud", type=int, default=115200)
    parser.add_argument("--url", default="http://192.168.4.1/api/messages")
    parser.add_argument("--message", default="com5 probe")
    parser.add_argument("--destination", default="CQCQCQ")
    parser.add_argument("--payload-to-mode", default="default", choices=["default", "empty", "destination", "custom"])
    parser.add_argument("--payload-to", default="")
    parser.add_argument("--fast", action="store_true")
    parser.add_argument("--no-post", action="store_true", help="Only read the serial port; do not trigger a web TX.")
    parser.add_argument("--duration", type=float, default=8.0)
    parser.add_argument("--timeout", type=float, default=8.0)
    parser.add_argument("--log", required=True)
    args = parser.parse_args()

    log_path = pathlib.Path(args.log)
    log_path.parent.mkdir(parents=True, exist_ok=True)
    opener = build_opener(ProxyHandler({}))

    with log_path.open("a", encoding="utf-8", errors="replace") as log:
        log_line(log, f"# started {dt.datetime.now().isoformat()} port={args.serial_port} baud={args.baud}")
        log_line(log, f"# opening serial")
        with serial.Serial(args.serial_port, args.baud, timeout=0.05, write_timeout=1.0,
                           rtscts=False, dsrdtr=False) as ser:
            ser.dtr = False
            ser.rts = False
            time.sleep(0.25)
            pre = ser.read(4096)
            if pre:
                log_line(log, f"SER_PRE len={len(pre)} esc={escaped(pre)} hex={hex_bytes(pre)}")

            if args.no_post:
                log_line(log, "API_POST skipped")
            else:
                before = get_json(opener, args.url, args.timeout)
                log_line(log, "API_BEFORE " + json.dumps(before, sort_keys=True))
                fields = {
                    "DestinationCallsign": args.destination,
                    "AppMessage": args.message,
                    "AppPayloadToMode": args.payload_to_mode,
                    "AppUseFastData": "true" if args.fast else "false",
                }
                if args.payload_to:
                    fields["AppPayloadTo"] = args.payload_to
                response = post_json(opener, args.url, fields, args.timeout)
                log_line(log, "API_POST " + json.dumps(response, sort_keys=True))

            deadline = time.monotonic() + args.duration
            total = bytearray()
            while time.monotonic() < deadline:
                data = ser.read(4096)
                if data:
                    total.extend(data)
                    log_line(log, f"SER_CHUNK len={len(data)} esc={escaped(data)} hex={hex_bytes(data)}")
                time.sleep(0.01)

            after = get_json(opener, args.url, args.timeout)
            log_line(log, "API_AFTER " + json.dumps(after, sort_keys=True))
            log_line(log, f"SER_TOTAL len={len(total)} esc={escaped(total)} hex={hex_bytes(total)}")
        log_line(log, "# stopped")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
