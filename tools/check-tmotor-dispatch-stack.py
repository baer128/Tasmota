#!/usr/bin/env python3
"""Check the Xtensa release ELF for the console stack regression (no hardware IO).

Usage: python3 tools/check-tmotor-dispatch-stack.py firmware.elf xtensa-esp-elf-objdump
The compiled dispatcher must not reserve the 2304-byte telemetry buffer while
processing configuration commands, including with release LTO enabled.
"""
import json
import re
import subprocess
import sys

if len(sys.argv) != 3:
    raise SystemExit(__doc__)
text = subprocess.check_output([sys.argv[2], "-d", "-C", sys.argv[1]], text=True)
frames = {}
for name in ("Xdrv125(unsigned long)", "TmotorAppendStatus()"):
    match = re.search(r"^[0-9a-f]+ <" + re.escape(name) + r">:\n[^\n]*\bentry\s+a1,\s*(0x[0-9a-f]+|[0-9]+)", text, re.M)
    if match:
        frames[name] = int(match[1], 0)
# Missing symbols are errors, not skipped tests: preserve the noinline boundary.
valid = 0 < frames.get("Xdrv125(unsigned long)", 0) <= 256 and frames.get("TmotorAppendStatus()", 0) >= 2304
print(json.dumps({"result": "PASS" if valid else "FAIL", "frames_bytes": frames,
                  "dispatcher_budget_bytes": 256, "scope": "static Xtensa entry frames, not measured task peak"}, indent=2))
raise SystemExit(0 if valid else 1)
