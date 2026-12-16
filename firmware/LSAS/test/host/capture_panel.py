#!/usr/bin/env python3
"""Read the known panel's serial log without toggling its reset lines."""
import argparse
from pathlib import Path
import time
import termios
import serial

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("output", type=Path)
parser.add_argument("--seconds", type=int, default=180)
parser.add_argument("--port", choices=("/dev/cu.usbmodem5B910080691", "/dev/cu.usbmodem1123201"),
                    default="/dev/cu.usbmodem5B910080691",
                    help="Known panel ports only; never select attached radio ports")
args = parser.parse_args()
if not 1 <= args.seconds <= 300:
    parser.error("seconds must be 1..300")
port = serial.Serial(port=None, baudrate=115200, timeout=0.25)
port.dtr = False
port.rts = False
port.port = args.port  # Both choices were identified as panel ports, never radios.
port.open()
# macOS can drop modem lines when the last reader closes with HUPCL set.
# Preserve their existing levels at close; opening may still glitch the USB
# adapter, so do not use reconnection as a non-reset-safe live diagnostic.
attributes = termios.tcgetattr(port.fileno())
attributes[2] &= ~termios.HUPCL
termios.tcsetattr(port.fileno(), termios.TCSANOW, attributes)
pending = b""
deadline = time.monotonic() + args.seconds
print(f"Capturing panel for {args.seconds} seconds: {args.output}", flush=True)
try:
    with args.output.open("wb") as output:
        while time.monotonic() < deadline:
            chunk = port.read(4096)
            if not chunk:
                continue
            output.write(chunk)
            output.flush()
            pending += chunk
            while b"\n" in pending:
                line, pending = pending.split(b"\n", 1)
                decoded = line.decode("utf-8", errors="replace").rstrip()
                if any(term in decoded for term in
                       ("hf_diagnostic", "hf_cell_probe", "hf_coeff_snapshot", "stability", "Splash visible:", "Splash complete:", "panic", "Guru Meditation", "rst:",
                        "assert failed", "Brownout", "watchdog", "ELF file SHA256")):
                    print(decoded, flush=True)
finally:
    port.close()
print("Capture complete.", flush=True)
