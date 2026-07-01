import argparse
import datetime as dt
import json
import queue
import threading
import time
import tkinter as tk
from pathlib import Path
from tkinter import scrolledtext
from urllib.parse import urlencode
from urllib.request import Request, urlopen


VARIANTS = [
    {"id": "A", "rf_your": "CQCQCQ", "mode": "empty", "to": "", "fast": False, "note": "RF YOUR CQ, empty payload TO, slow"},
    {"id": "B", "rf_your": "CQCQCQ", "mode": "custom", "to": "CQCQCQ", "fast": False, "note": "RF YOUR CQ, payload TO CQ, slow"},
    {"id": "C", "rf_your": "CQCQCQ", "mode": "destination", "to": "", "fast": False, "note": "RF YOUR CQ, payload TO destination, slow"},
    {"id": "D", "rf_your": "CQCQCQ", "mode": "empty", "to": "", "fast": True, "note": "RF YOUR CQ, empty payload TO, fast"},
]


def get_json(url: str, timeout: float):
    with urlopen(url, timeout=timeout) as response:
        return json.loads(response.read().decode("utf-8", "replace"))


def post_json(url: str, fields: dict, timeout: float):
    body = urlencode(fields).encode("ascii")
    request = Request(url, data=body, method="POST")
    request.add_header("Content-Type", "application/x-www-form-urlencoded")
    with urlopen(request, timeout=timeout) as response:
        return json.loads(response.read().decode("utf-8", "replace"))


class TxMatrixApp:
    def __init__(self, root, args):
        self.root = root
        self.args = args
        self.index = -1
        self.current = None
        self.current_marked = True
        self.events = queue.Queue()
        self.busy = False
        self.log_path = Path(args.log)
        self.log_path.parent.mkdir(parents=True, exist_ok=True)
        self.log = self.log_path.open("a", encoding="utf-8", errors="replace")

        root.title("RS-MS1A Web TX Matrix")
        root.geometry("980x680")
        root.protocol("WM_DELETE_WINDOW", self.close)

        self.banner = tk.Label(
            root,
            text="RS-MS1A WEB TX FORMAT MATRIX",
            bg="#004b8d",
            fg="white",
            font=("Segoe UI", 18, "bold"),
            padx=12,
            pady=12,
        )
        self.banner.pack(fill="x")

        self.current_label = tk.Label(
            root,
            text="Click Send next variant. Watch RS-MS1A on the phone.",
            anchor="w",
            justify="left",
            font=("Segoe UI", 14, "bold"),
            padx=10,
            pady=8,
        )
        self.current_label.pack(fill="x")

        buttons = tk.Frame(root)
        buttons.pack(fill="x", padx=10, pady=5)
        self.send_button = tk.Button(buttons, text="Send next variant", command=self.send_next, font=("Segoe UI", 12, "bold"))
        self.send_button.pack(side="left")
        self.seen_button = tk.Button(buttons, text="Seen in RS-MS1A", command=lambda: self.mark("SEEN"), font=("Segoe UI", 12))
        self.seen_button.pack(side="left", padx=8)
        self.not_seen_button = tk.Button(buttons, text="Not seen", command=lambda: self.mark("NOT_SEEN"), font=("Segoe UI", 12))
        self.not_seen_button.pack(side="left")
        self.done_button = tk.Button(buttons, text="Done", command=self.close, font=("Segoe UI", 12, "bold"))
        self.done_button.pack(side="right")

        self.text = scrolledtext.ScrolledText(root, font=("Consolas", 10), wrap="word")
        self.text.pack(fill="both", expand=True, padx=10, pady=6)

        self.write_line(f"# started {dt.datetime.now().isoformat()} url={args.url}")
        self.write_line("Use Send next variant, then mark Seen or Not seen after checking RS-MS1A.")
        self.root.after(150, self.drain_events)

    def write_line(self, line: str):
        stamp = dt.datetime.now().strftime("%H:%M:%S.%f")[:-3]
        rendered = f"{stamp} {line}"
        self.text.insert("end", rendered + "\n")
        self.text.see("end")
        self.log.write(rendered + "\n")
        self.log.flush()

    def send_next(self):
        if self.busy:
            return
        if self.current and not self.current_marked:
            self.write_line(f"NEED_MARK {self.current['id']} before sending next variant")
            self.current_label.config(text=f"Mark {self.current['message']} as Seen or Not seen before continuing.")
            return
        self.index += 1
        if self.index >= len(VARIANTS):
            self.current_label.config(text="All variants sent. Click Done.")
            self.write_line("# all variants sent")
            return
        variant = dict(VARIANTS[self.index])
        message = f"TBEAM-{variant['id']}-{int(time.time()) % 10000:04d}"
        variant["message"] = message
        self.current = variant
        self.current_marked = False
        self.current_label.config(
            text=f"Sending {message}: mode={variant['mode']} fast={variant['fast']} note={variant['note']}"
        )
        self.write_line(f"SEND_REQUEST {json.dumps(variant, sort_keys=True)}")
        self.busy = True
        threading.Thread(target=self._send_variant, args=(variant,), daemon=True).start()

    def _send_variant(self, variant):
        try:
            before = get_json(self.args.url, self.args.timeout)
            fields = {
                "DestinationCallsign": variant.get("rf_your") or before.get("DestinationCallsign") or self.args.destination,
                "AppMessage": variant["message"],
                "AppPayloadToMode": variant["mode"],
                "AppUseFastData": "true" if variant["fast"] else "false",
            }
            if variant["mode"] == "custom":
                fields["AppPayloadTo"] = variant["to"]
            response = post_json(self.args.url, fields, self.args.timeout)
            self.events.put(("sent", variant, response))
        except Exception as exc:
            self.events.put(("error", variant, str(exc)))

    def drain_events(self):
        try:
            while True:
                event = self.events.get_nowait()
                if event[0] == "sent":
                    _, variant, response = event
                    self.busy = False
                    self.write_line(f"SENT {variant['id']} queued={response.get('queued')} message={variant['message']} rf_your={variant.get('rf_your')}")
                    self.write_line(f"TX_FAST {response.get('AppDataTxFast')} TX_TO_MODE {response.get('AppDataTxPayloadToMode')} TX_TO {response.get('AppDataTxPayloadTo')!r}")
                    self.write_line(f"TX_ESC {response.get('AppDataTxEscaped')}")
                    self.write_line(f"TX_HEX {response.get('AppDataTxHex')}")
                    self.current_label.config(
                        text=f"Now check RS-MS1A for {variant['message']}. Then click Seen or Not seen."
                    )
                    try:
                        self.root.bell()
                    except Exception:
                        pass
                elif event[0] == "error":
                    _, variant, error = event
                    self.busy = False
                    self.write_line(f"ERROR {variant.get('id')} {error}")
        except queue.Empty:
            pass
        self.root.after(150, self.drain_events)

    def mark(self, result: str):
        if not self.current:
            self.write_line(f"MARK {result} no-current-variant")
            return
        self.current_marked = True
        self.write_line(f"MARK {result} {json.dumps(self.current, sort_keys=True)}")

    def close(self):
        self.write_line("# stopped")
        try:
            self.log.close()
        except Exception:
            pass
        self.root.destroy()


def main():
    parser = argparse.ArgumentParser(description="Visible RS-MS1A web TX format matrix.")
    parser.add_argument("--url", default="http://192.168.4.1/api/messages")
    parser.add_argument("--log", required=True)
    parser.add_argument("--timeout", type=float, default=4.0)
    parser.add_argument("--destination", default="CQCQCQ")
    args = parser.parse_args()
    root = tk.Tk()
    TxMatrixApp(root, args)
    root.mainloop()


if __name__ == "__main__":
    main()
