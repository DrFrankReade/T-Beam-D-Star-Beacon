#!/usr/bin/env python3
import argparse
import csv
import datetime as dt
import json
import os
import subprocess
import sys
import time
import urllib.error
import urllib.request


def utc_now():
    return dt.datetime.now(dt.timezone.utc)


def iso_now():
    return utc_now().isoformat(timespec="seconds")


def fetch_json(base_url, path, timeout):
    url = base_url.rstrip("/") + path
    start = time.monotonic()
    with urllib.request.urlopen(url, timeout=timeout) as response:
        body = response.read()
    elapsed_ms = int((time.monotonic() - start) * 1000)
    return json.loads(body.decode("utf-8", errors="replace")), elapsed_ms, len(body)


def fetch_text(base_url, path, timeout):
    url = base_url.rstrip("/") + path
    start = time.monotonic()
    with urllib.request.urlopen(url, timeout=timeout) as response:
        body = response.read()
    elapsed_ms = int((time.monotonic() - start) * 1000)
    return body.decode("utf-8", errors="replace"), elapsed_ms, len(body)


def windows_wifi_connect(profile):
    if os.name != "nt" or not profile:
        return
    subprocess.run(
        ["netsh", "wlan", "connect", f"name={profile}", f"ssid={profile}", "interface=Wi-Fi"],
        stdout=subprocess.DEVNULL,
        stderr=subprocess.DEVNULL,
        timeout=20,
        check=False,
    )


def write_jsonl(path, record):
    with open(path, "a", encoding="utf-8") as handle:
        handle.write(json.dumps(record, separators=(",", ":"), ensure_ascii=False))
        handle.write("\n")


def main():
    parser = argparse.ArgumentParser(description="Long-running T-Beam web/API stability monitor")
    parser.add_argument("--base-url", default="http://192.168.4.1")
    parser.add_argument("--duration-hours", type=float, default=8.0)
    parser.add_argument("--interval-seconds", type=float, default=30.0)
    parser.add_argument("--timeout-seconds", type=float, default=8.0)
    parser.add_argument("--wifi-profile", default="D-StarBeacon")
    parser.add_argument("--output-dir", default=r"C:\temp\tbeam-soak")
    parser.add_argument("--probe-page-every", type=int, default=20)
    args = parser.parse_args()

    stamp = utc_now().strftime("%Y%m%d-%H%M%SZ")
    run_dir = os.path.join(args.output_dir, stamp)
    os.makedirs(run_dir, exist_ok=True)
    csv_path = os.path.join(run_dir, "samples.csv")
    jsonl_path = os.path.join(run_dir, "raw.jsonl")
    event_path = os.path.join(run_dir, "events.log")

    end_time = time.monotonic() + args.duration_hours * 3600.0
    fields = [
        "utc",
        "ok",
        "failure",
        "chat_ms",
        "heap_ms",
        "page_ms",
        "heap_free",
        "heap_largest",
        "heap_min",
        "psram_size",
        "psram_free",
        "psram_largest",
        "flash_size",
        "sketch_size",
        "free_sketch",
        "littlefs_total",
        "littlefs_used",
        "chat_capacity",
        "chat_stored",
        "msg_count",
        "raw_count",
        "bad_count",
        "ignored_count",
        "pending_len",
        "entries",
        "tx_pending",
        "ptt_active",
        "radio_active",
        "rx_mhz",
        "tx_mhz",
        "chat_bytes",
        "heap_bytes",
        "page_bytes",
        "consecutive_failures",
    ]
    with open(csv_path, "w", newline="", encoding="utf-8") as handle:
        csv.DictWriter(handle, fieldnames=fields).writeheader()

    print(f"Soak monitor started: {run_dir}", flush=True)
    write_jsonl(jsonl_path, {"type": "start", "utc": iso_now(), "args": vars(args)})

    iteration = 0
    consecutive_failures = 0
    last_entry_id = 0

    while time.monotonic() < end_time:
        iteration += 1
        row = {field: "" for field in fields}
        row["utc"] = iso_now()
        row["ok"] = "false"
        page_ms = ""
        page_bytes = ""
        page_text = None
        chat = None
        heap = None
        failure = ""
        chat_ms = heap_ms = chat_bytes = heap_bytes = ""

        try:
            chat, chat_ms, chat_bytes = fetch_json(args.base_url, "/api/chat?diag=1", args.timeout_seconds)
            heap, heap_ms, heap_bytes = fetch_json(args.base_url, "/api/heap", args.timeout_seconds)
            if args.probe_page_every > 0 and iteration % args.probe_page_every == 0:
                page_text, page_ms, page_bytes = fetch_text(args.base_url, "/index.html", args.timeout_seconds)
                if "T-Beam D-Star Beacon" not in page_text:
                    raise RuntimeError("index page marker missing")
            row["ok"] = "true"
            consecutive_failures = 0
        except Exception as exc:
            failure = repr(exc)
            consecutive_failures += 1
            if consecutive_failures in (1, 3) or consecutive_failures % 10 == 0:
                windows_wifi_connect(args.wifi_profile)

        if chat:
            entries = chat.get("entries") or []
            for entry in entries:
                entry_id = int(entry.get("id") or 0)
                if entry_id > last_entry_id:
                    write_jsonl(jsonl_path, {"type": "chat_entry", "utc": row["utc"], "entry": entry})
                    last_entry_id = entry_id
            row.update(
                {
                    "msg_count": chat.get("AppReceivedCount", ""),
                    "raw_count": chat.get("AppDataRxLineCount", ""),
                    "bad_count": chat.get("AppDataRxRejectedLineCount", ""),
                    "ignored_count": chat.get("AppDataRxIgnoredLineCount", ""),
                    "pending_len": chat.get("AppDataRxPendingLen", ""),
                    "entries": len(entries),
                    "tx_pending": chat.get("TxPendingFrames", ""),
                    "ptt_active": chat.get("PttActive", ""),
                    "radio_active": chat.get("RadioActive", ""),
                    "rx_mhz": chat.get("RXFrequency", ""),
                    "tx_mhz": chat.get("TXFrequency", ""),
                }
            )
        if heap:
            row.update(
                {
                    "heap_free": heap.get("free", ""),
                    "heap_largest": heap.get("largest", ""),
                    "heap_min": heap.get("minFree", ""),
                    "psram_size": heap.get("psramSize", ""),
                    "psram_free": heap.get("psramFree", ""),
                    "psram_largest": heap.get("psramLargest", ""),
                    "flash_size": heap.get("flashSize", ""),
                    "sketch_size": heap.get("sketchSize", ""),
                    "free_sketch": heap.get("freeSketchSpace", ""),
                    "littlefs_total": heap.get("littlefsTotal", ""),
                    "littlefs_used": heap.get("littlefsUsed", ""),
                    "chat_capacity": heap.get("chatCapacity", ""),
                    "chat_stored": heap.get("chatStored", ""),
                }
            )
        row.update(
            {
                "failure": failure,
                "chat_ms": chat_ms,
                "heap_ms": heap_ms,
                "page_ms": page_ms,
                "chat_bytes": chat_bytes,
                "heap_bytes": heap_bytes,
                "page_bytes": page_bytes,
                "consecutive_failures": consecutive_failures,
            }
        )
        with open(csv_path, "a", newline="", encoding="utf-8") as handle:
            csv.DictWriter(handle, fieldnames=fields).writerow(row)
        if failure:
            with open(event_path, "a", encoding="utf-8") as handle:
                handle.write(f"{row['utc']} failure {consecutive_failures}: {failure}\n")
            print(f"{row['utc']} FAIL {consecutive_failures}: {failure}", flush=True)
        else:
            print(
                f"{row['utc']} ok heap={row['heap_free']} largest={row['heap_largest']} "
                f"psram={row['psram_free']} chat={row['chat_stored']}/{row['chat_capacity']} "
                f"msgs={row['msg_count']} raw={row['raw_count']}",
                flush=True,
            )
        time.sleep(max(1.0, args.interval_seconds))

    write_jsonl(jsonl_path, {"type": "end", "utc": iso_now(), "consecutive_failures": consecutive_failures})
    print(f"Soak monitor complete: {run_dir}", flush=True)
    return 0


if __name__ == "__main__":
    sys.exit(main())
