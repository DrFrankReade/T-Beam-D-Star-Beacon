import argparse
import datetime as dt
import json
import queue
import threading
import time
import tkinter as tk
from pathlib import Path
from tkinter import scrolledtext
from urllib.request import urlopen


def get_json(url: str, timeout: float):
    with urlopen(url, timeout=timeout) as response:
        return json.loads(response.read().decode("utf-8", "replace"))


class MonitorApp:
    def __init__(self, root, args):
        self.root = root
        self.args = args
        self.events = queue.Queue()
        self.stop_event = threading.Event()
        self.last_key = None
        self.started = time.time()
        self.log_path = Path(args.log)
        self.log_path.parent.mkdir(parents=True, exist_ok=True)
        self.log = self.log_path.open("a", encoding="utf-8", errors="replace")

        root.title("RS-MS1A T-Beam Monitor")
        root.geometry("900x620")
        root.protocol("WM_DELETE_WINDOW", self.stop)

        self.banner = tk.Label(
            root,
            text="GO - SEND RS-MS1A TEXT FROM THE ID-52 / PHONE NOW",
            bg="#b00020",
            fg="white",
            font=("Segoe UI", 18, "bold"),
            padx=12,
            pady=12,
        )
        self.banner.pack(fill="x")

        self.summary = tk.Label(
            root,
            text="Waiting for T-Beam app-data counters...",
            anchor="w",
            justify="left",
            font=("Consolas", 11),
            padx=10,
            pady=8,
        )
        self.summary.pack(fill="x")

        self.text = scrolledtext.ScrolledText(root, font=("Consolas", 10), wrap="word")
        self.text.pack(fill="both", expand=True, padx=10, pady=6)

        bottom = tk.Frame(root)
        bottom.pack(fill="x", padx=10, pady=8)
        self.done_button = tk.Button(bottom, text="I am done", command=self.stop, font=("Segoe UI", 12, "bold"))
        self.done_button.pack(side="left")
        self.path_label = tk.Label(bottom, text=str(self.log_path.resolve()), anchor="w")
        self.path_label.pack(side="left", padx=12)

        self.write_line(f"# started {dt.datetime.now().isoformat()} url={args.url}")
        self.write_line("GO - SEND RS-MS1A TEST MESSAGES NOW.")
        try:
            root.bell()
        except Exception:
            pass

        self.thread = threading.Thread(target=self.poll_loop, daemon=True)
        self.thread.start()
        self.root.after(150, self.drain_events)

    def write_line(self, line: str):
        stamp = dt.datetime.now().strftime("%H:%M:%S.%f")[:-3]
        rendered = f"{stamp} {line}"
        self.text.insert("end", rendered + "\n")
        self.text.see("end")
        self.log.write(rendered + "\n")
        self.log.flush()

    def poll_loop(self):
        while not self.stop_event.is_set():
            try:
                data = get_json(self.args.url, self.args.timeout)
                key = (
                    data.get("AppReceivedCount"),
                    data.get("AppDataRxByteCount"),
                    data.get("AppDataRxLineCount"),
                    data.get("AppDataRxRejectedLineCount"),
                    data.get("AppDataRxLastHex"),
                    data.get("NativeReceivedText"),
                )
                if key != self.last_key:
                    self.last_key = key
                    self.events.put(("data", data))
            except Exception as exc:
                self.events.put(("error", str(exc)))

            if self.args.seconds > 0 and time.time() - self.started >= self.args.seconds:
                self.events.put(("done", "Timed window complete."))
                return
            self.stop_event.wait(self.args.interval)

    def render_data(self, data):
        now = data.get("NowMillis", 0)
        app_count = data.get("AppReceivedCount", 0)
        raw_bytes = data.get("AppDataRxByteCount", 0)
        raw_lines = data.get("AppDataRxLineCount", 0)
        rejected = data.get("AppDataRxRejectedLineCount", 0)
        self.summary.config(
            text=(
                f"msg={app_count} rawBytes={raw_bytes} rawLines={raw_lines} "
                f"rejected={rejected} nowMs={now}\n"
                f"parsed: {data.get('AppReceivedCallsign', '')}: {data.get('AppReceivedText', '')}"
            )
        )
        self.write_line(
            f"msg={app_count} rawBytes={raw_bytes} rawLines={raw_lines} rejected={rejected} "
            f"native={data.get('NativeReceivedText', '')!r}"
        )
        if data.get("AppReceivedText"):
            self.write_line(f"PARSED {data.get('AppReceivedCallsign', '')}: {data.get('AppReceivedText', '')}")
        if data.get("AppReceivedHistory"):
            self.write_line(f"HISTORY {data.get('AppReceivedHistory')}")
        if data.get("AppDataRxLastEscaped"):
            self.write_line(f"RAW_ESC {data.get('AppDataRxLastEscaped')}")
            self.write_line(f"RAW_HEX {data.get('AppDataRxLastHex')}")

    def drain_events(self):
        try:
            while True:
                kind, payload = self.events.get_nowait()
                if kind == "data":
                    self.render_data(payload)
                elif kind == "error":
                    self.write_line(f"ERROR {payload}")
                elif kind == "done":
                    self.banner.config(text="DONE - TELL CODEX YOU ARE DONE", bg="#555555")
                    self.write_line(payload)
        except queue.Empty:
            pass

        if not self.stop_event.is_set():
            self.root.after(150, self.drain_events)

    def stop(self):
        self.stop_event.set()
        self.banner.config(text="STOPPED - WINDOW MAY BE CLOSED", bg="#555555")
        self.write_line("# stopped")
        try:
            self.log.close()
        except Exception:
            pass
        self.root.after(250, self.root.destroy)


def main():
    parser = argparse.ArgumentParser(description="Visible RS-MS1A/T-Beam web API monitor.")
    parser.add_argument("--url", default="http://192.168.4.1/api/messages")
    parser.add_argument("--log", required=True)
    parser.add_argument("--seconds", type=int, default=0, help="0 means run until the window button is pressed")
    parser.add_argument("--interval", type=float, default=1.0)
    parser.add_argument("--timeout", type=float, default=1.2)
    args = parser.parse_args()

    root = tk.Tk()
    MonitorApp(root, args)
    root.mainloop()


if __name__ == "__main__":
    main()
