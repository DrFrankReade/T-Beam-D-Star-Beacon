import argparse
import datetime as dt
import pathlib
import sys
import time

import serial


def main() -> int:
    parser = argparse.ArgumentParser(description="Capture T-Beam serial output for RS-MS1 analysis.")
    parser.add_argument("--port", default="COM3")
    parser.add_argument("--baud", type=int, default=115200)
    parser.add_argument("--log", required=True)
    args = parser.parse_args()

    log_path = pathlib.Path(args.log)
    log_path.parent.mkdir(parents=True, exist_ok=True)

    print(f"Opening {args.port} at {args.baud} baud")
    print(f"Logging to {log_path.resolve()}")
    print()
    print("GO - SEND RS-MS1 TEST MESSAGES NOW")
    print("Press Ctrl+C in this window when finished, or tell Codex you are done.")
    print()

    with serial.Serial(args.port, args.baud, timeout=0.1, write_timeout=1.0,
                       rtscts=False, dsrdtr=False) as ser, log_path.open("a", encoding="utf-8", errors="replace") as log:
        ser.dtr = False
        ser.rts = False
        log.write(f"# capture started {dt.datetime.now().isoformat()} port={args.port} baud={args.baud}\n")
        log.flush()
        line = bytearray()
        while True:
            data = ser.read(4096)
            if not data:
                continue
            for b in data:
                if b in (10, 13):
                    if line:
                        text = line.decode("utf-8", errors="replace")
                        stamp = dt.datetime.now().strftime("%H:%M:%S.%f")[:-3]
                        rendered = f"{stamp} {text}"
                        print(rendered)
                        log.write(rendered + "\n")
                        log.flush()
                        line.clear()
                else:
                    line.append(b)
            time.sleep(0.001)


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except KeyboardInterrupt:
        print()
        print("Capture stopped.")
        raise SystemExit(0)
