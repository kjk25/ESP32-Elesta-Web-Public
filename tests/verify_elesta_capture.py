"""Verify captured checksums independently and prepare input for the C++ test.

Run with Python 3 from any directory. The C++ test takes the generated
.test-output/elesta-rx-test.bin path as its only argument.
"""
import sys
import binascii
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
if len(sys.argv) != 2:
    raise SystemExit("Usage: python tests/verify_elesta_capture.py PATH_TO_CAPTURE")
CAPTURE = Path(sys.argv[1])
OUTPUT = ROOT / ".test-output" / "elesta-rx-test.bin"
raw = CAPTURE.read_bytes()
capture_text = raw.decode("utf-16" if raw.startswith((b"\xff\xfe", b"\xfe\xff")) else "utf-8-sig")

rx = []
checked = 0
for line in capture_text.splitlines():
    match = re.search(r": ((?:[0-9A-F]{2}\.)+[0-9A-F]{2}) \((\d+)\)", line)
    if not match:
        continue
    frame = bytes.fromhex(match[1].replace(".", " "))
    if "[in:" in line:
        rx.append(frame)
    if (len(frame) not in (14, 19, 20) or frame[0] != 1
            or frame[-1] != 4 or len(frame) != frame[6] + 9):
        continue
    assert frame[5] == frame[1] ^ frame[2] ^ frame[3] ^ frame[4], line
    assert frame[7] == frame[6] ^ 0xFF, line
    assert binascii.crc_hqx(frame[6:-3], 0) == int.from_bytes(frame[-3:-1], "big"), line
    checked += 1

assert checked > 0 and rx, "No matching captured telegrams found"
OUTPUT.parent.mkdir(exist_ok=True)
OUTPUT.write_bytes(b"".join(rx))
print(f"PASS: {checked} captured telegrams verified; RX test input written")
