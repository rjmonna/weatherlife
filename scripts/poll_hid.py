#!/usr/bin/env python3
"""Passively poll the Tenx HID device and log changes in its 16-byte response.

Only issues HID GetFeature (read) requests mirroring CAL_USB_READ; it never
writes to the device. Intended for observing the effect of a physical button.
"""

import argparse
import sys
import time

TENX_VID = 0x1130
TENX_PID = 0x0202


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--seconds", type=float, default=60.0)
    parser.add_argument("--interval", type=float, default=0.05)
    args = parser.parse_args()

    import hid

    items = [i for i in hid.enumerate(TENX_VID, TENX_PID)
             if i.get("usage_page") == 1 and i.get("usage") == 0]
    if len(items) != 1:
        print(f"expected one Usage 0 interface, found {len(items)}", file=sys.stderr)
        return 1
    dev = hid.device()
    dev.open_path(items[0]["path"])
    last = None
    start = time.monotonic()
    print("Polling; push REGI now.", flush=True)
    try:
        while time.monotonic() - start < args.seconds:
            data = bytes(dev.get_feature_report(0, 17))
            if data != last:
                nib = "".join(f"{b & 0x0f:x}" for b in data[1:])
                print(f"{time.monotonic() - start:8.3f}s {data.hex(' ')} nibbles={nib}",
                      flush=True)
                last = data
            time.sleep(args.interval)
    finally:
        dev.close()
    return 0


if __name__ == "__main__":
    sys.exit(main())
