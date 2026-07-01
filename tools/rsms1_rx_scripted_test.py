import argparse
import datetime as dt
import json
import queue
import threading
import time
import tkinter as tk
from pathlib import Path
from tkinter import scrolledtext
from urllib.request import ProxyHandler, build_opener


CASES = [
    {
        "id": "RX-01",
        "mode": "Normal data",
        "text": "one",
        "note": "Send exactly this short word.",
    },
    {
        "id": "RX-02",
        "mode": "Normal data",
        "text": "two",
        "note": "Second short word.",
    },
    {
        "id": "RX-03",
        "mode": "Normal data",
        "text": "three",
        "note": "Third short word.",
    },
    {
        "id": "RX-04",
        "mode": "Normal data",
        "text": "red six",
        "note": "Two words with a space.",
    },
    {
        "id": "RX-05",
        "mode": "Normal data",
        "text": "done",
        "note": "Final short word.",
    },
]


HTTP_OPENER = build_opener(ProxyHandler({}))


def get_json(url: str, timeout: float):
    with HTTP_OPENER.open(url, timeout=timeout) as response:
        return json.loads(response.read().decode("utf-8", "replace"))


class ScriptedRxApp:
    def __init__(self, root, args):
        self.root = root
        self.args = args
        self.events = queue.Queue()
        self.stop_event = threading.Event()
        self.case_index = 0
        self.last_key = None
        self.baseline = None
        self.log_path = Path(args.log)
        self.log_path.parent.mkdir(parents=True, exist_ok=True)
        self.log = self.log_path.open("a", encoding="utf-8", errors="replace")

        root.title("RS-MS1 Receive Test")
        root.geometry("980x720")
        root.protocol("WM_DELETE_WINDOW", self.stop)

        self.banner = tk.Label(
            root,
            text="RS-MS1 RECEIVE TEST",
            bg="#006341",
            fg="white",
            font=("Segoe UI", 18, "bold"),
            padx=12,
            pady=12,
        )
        self.banner.pack(fill="x")

        self.case_label = tk.Label(
            root,
            text="",
            anchor="w",
            justify="left",
            font=("Segoe UI", 14, "bold"),
            padx=10,
            pady=8,
        )
        self.case_label.pack(fill="x")

        self.send_text = tk.Text(root, height=3, font=("Consolas", 18, "bold"), wrap="word")
        self.send_text.pack(fill="x", padx=10, pady=6)
        self.send_text.configure(state="disabled")

        buttons = tk.Frame(root)
        buttons.pack(fill="x", padx=10, pady=6)
        tk.Button(buttons, text="Copy string", command=self.copy_current, font=("Segoe UI", 12)).pack(side="left")
        tk.Button(buttons, text="I sent it / next string", command=self.next_case, font=("Segoe UI", 12, "bold")).pack(side="left", padx=8)
        tk.Button(buttons, text="Done", command=self.stop, font=("Segoe UI", 12, "bold")).pack(side="right")

        self.summary = tk.Label(root, text="", anchor="w", justify="left", font=("Consolas", 11), padx=10, pady=6)
        self.summary.pack(fill="x")

        self.log_widget = scrolledtext.ScrolledText(root, font=("Consolas", 10), wrap="word")
        self.log_widget.pack(fill="both", expand=True, padx=10, pady=6)

        self.write_line(f"# started {dt.datetime.now().isoformat()} url={args.url}")
        self.update_case(reset_baseline=False)
        self.thread = threading.Thread(target=self.poll_loop, daemon=True)
        self.thread.start()
        self.root.after(150, self.drain_events)

    @property
    def current_case(self):
        return CASES[min(self.case_index, len(CASES) - 1)]

    def write_line(self, line: str):
        stamp = dt.datetime.now().strftime("%H:%M:%S.%f")[:-3]
        rendered = f"{stamp} {line}"
        self.log_widget.insert("end", rendered + "\n")
        self.log_widget.see("end")
        self.log.write(rendered + "\n")
        self.log.flush()

    def update_case(self, reset_baseline=True):
        case = self.current_case
        self.case_label.config(
            text=f"{case['id']} - {case['mode']}\n{case['note']}"
        )
        self.send_text.configure(state="normal")
        self.send_text.delete("1.0", "end")
        self.send_text.insert("1.0", case["text"])
        self.send_text.configure(state="disabled")
        if reset_baseline:
            self.baseline = None
        self.write_line(f"PROMPT {json.dumps(case, sort_keys=True)}")
        try:
            self.root.bell()
        except Exception:
            pass

    def copy_current(self):
        self.root.clipboard_clear()
        self.root.clipboard_append(self.current_case["text"])
        self.write_line(f"COPIED {self.current_case['id']}")

    def next_case(self):
        self.write_line(f"USER_SENT_OR_NEXT {self.current_case['id']}")
        if self.case_index + 1 < len(CASES):
            self.case_index += 1
            self.update_case(reset_baseline=True)
        else:
            self.banner.config(text="ALL STRINGS COMPLETE - CLICK DONE", bg="#555555")
            self.write_line("# all strings complete")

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
            self.stop_event.wait(self.args.interval)

    def render_data(self, data):
        if self.baseline is None:
            self.baseline = data
        msg_count = data.get("AppReceivedCount", 0)
        raw_bytes = data.get("AppDataRxByteCount", 0)
        raw_lines = data.get("AppDataRxLineCount", 0)
        rejected = data.get("AppDataRxRejectedLineCount", 0)
        base_msg = self.baseline.get("AppReceivedCount", 0)
        base_bytes = self.baseline.get("AppDataRxByteCount", 0)
        delta_msg = msg_count - base_msg
        delta_bytes = raw_bytes - base_bytes
        self.summary.config(
            text=(
                f"active={self.current_case['id']} msg={msg_count} rawBytes={raw_bytes} "
                f"rawLines={raw_lines} rejected={rejected} deltaMsg={delta_msg} deltaBytes={delta_bytes}\n"
                f"parsed: {data.get('AppReceivedCallsign', '')}: {data.get('AppReceivedText', '')}"
            )
        )
        self.write_line(
            f"STATE active={self.current_case['id']} msg={msg_count} rawBytes={raw_bytes} "
            f"rawLines={raw_lines} rejected={rejected} deltaMsg={delta_msg} deltaBytes={delta_bytes} "
            f"native={data.get('NativeReceivedText', '')!r}"
        )
        if data.get("AppReceivedText"):
            self.write_line(f"PARSED {data.get('AppReceivedCallsign', '')}: {data.get('AppReceivedText', '')}")
        if data.get("AppReceivedHistory"):
            self.write_line(f"HISTORY {data.get('AppReceivedHistory')}")
        if data.get("AppDataRxLastEscaped"):
            self.write_line(f"RAW_ESC {data.get('AppDataRxLastEscaped')}")
            self.write_line(f"RAW_HEX {data.get('AppDataRxLastHex')}")
        if delta_msg or delta_bytes:
            self.banner.config(text=f"DETECTED DATA DURING {self.current_case['id']}", bg="#b26a00")

    def drain_events(self):
        try:
            while True:
                kind, payload = self.events.get_nowait()
                if kind == "data":
                    self.render_data(payload)
                else:
                    self.write_line(f"ERROR {payload}")
        except queue.Empty:
            pass
        if not self.stop_event.is_set():
            self.root.after(150, self.drain_events)

    def stop(self):
        self.stop_event.set()
        self.write_line("# stopped")
        try:
            self.log.close()
        except Exception:
            pass
        self.root.after(200, self.root.destroy)


def main():
    parser = argparse.ArgumentParser(description="Visible scripted receive test for RS-MS1 messages.")
    parser.add_argument("--url", default="http://192.168.4.1/api/messages")
    parser.add_argument("--log", required=True)
    parser.add_argument("--interval", type=float, default=0.75)
    parser.add_argument("--timeout", type=float, default=1.2)
    args = parser.parse_args()
    root = tk.Tk()
    ScriptedRxApp(root, args)
    root.mainloop()


if __name__ == "__main__":
    main()
