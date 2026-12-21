# SPDX-License-Identifier: AGPL-3.0-or-later
"""Look for LTE synchronization signals using ESP-SDR burst firmware."""
import argparse
from collections import Counter
import ctypes
from pathlib import Path
import random
import time
import zlib

import serial


def command(port, text):
    port.write((text + "\n").encode())
    line = port.readline().decode("ascii").strip()
    if not line or line.startswith("ERR"):
        raise RuntimeError(f"{text}: {line or 'timeout'}")
    return line


def connect(port, slow, show_info=True):
    port.timeout = 0.4
    # USB Serial/JTAG can hold the boot log until the port is opened and send it then.
    time.sleep(0.7)
    port.reset_input_buffer()
    nonce = f"SYNC {time.monotonic_ns() % 1000000000}"
    for attempt in range(10):
        if slow and attempt == 5:
            port.baudrate = 1000000
        port.reset_input_buffer()
        port.write((nonce + "\n").encode())
        if port.readline().strip() == nonce.encode():
            break
        time.sleep(0.25)
    else:
        raise RuntimeError("No ESP-SDR SYNC response")
    port.timeout = 2
    info = command(port, "INFO").split()
    if len(info) != 4 or info[1:3] != ["6", "burst"]:
        raise RuntimeError(f"Expected ESP-SDR v6 burst firmware, got {info}")
    if show_info:
        print(*info, flush=True)
    return min(int(info[3]), 16380)


def capture(port, count):
    # Rate code 6 is 16 MS/s. CAP preserves the native 32-bit dump words.
    header = command(port, f"CAP {count} 6").split()
    if len(header) != 4 or header[:2] != ["DATA", str(count)]:
        raise RuntimeError(f"Invalid capture header {header}")
    data = port.read(4 * count)
    if len(data) != 4 * count or zlib.crc32(data) != int(header[2], 16):
        raise RuntimeError(f"Short or corrupt capture ({len(data)} bytes)")
    return data


def capture_session(args, tune, shift_hz, bursts, hits, search, search_shift, show_info):
    with serial.Serial(args.port, 2000000, timeout=2, write_timeout=2) as port:
        count = connect(port, args.slow_uart, show_info)
        if args.slow_uart:
            if port.baudrate != 1000000 and command(port, "BAUD 1000000") != "OK BAUD 1000000":
                raise RuntimeError("UART speed change failed")
            port.baudrate = 1000000
            time.sleep(0.1)
            count = min(count, 8192)
        try:
            for pin, state in args.gpio:
                command(port, f"GPIO {pin} {state}")
            if command(port, f"FREQ {tune}") != "OK":
                raise RuntimeError("Tuning failed")
            for _ in range(bursts):
                # The loop time is steady, so the 1 ms burst can keep landing on the same part of
                # the 5 ms sync period and miss PSS and SSS for a whole run. Move it around.
                if args.jitter_ms > 0:
                    time.sleep(random.uniform(0, args.jitter_ms / 1000.0))
                data = capture(port, count)
                pci = search_shift(data, count, shift_hz) if shift_hz else search(data, count)
                if pci < -1:
                    raise RuntimeError("Unsupported burst size or allocation failure")
                if pci >= 0:
                    hits[pci] += 1
        finally:
            if args.slow_uart:
                command(port, "BAUD 2000000")
                port.baudrate = 2000000
                time.sleep(0.1)
            port.write(b"RELEASE\n")


def gpio_setting(text):
    pin, _, state = text.partition("=")
    if not pin.isdigit() or state not in ("Z", "0", "1"):
        raise argparse.ArgumentTypeError("expected PIN=Z, PIN=0 or PIN=1")
    return int(pin), state


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("port")
    parser.add_argument("mhz", nargs="+", type=float,
                        help="cell centre in MHz; the radio is tuned to the nearest whole MHz and the "
                             "host shifts the rest (2120.3: tuned 2120, shifted +300 kHz)")
    parser.add_argument("--tune-offset-mhz", type=int, default=0,
                        help="tune this many whole MHz further away and shift that too (to check the "
                             "shift on a known cell)")
    parser.add_argument("--bursts", type=int, default=32)
    parser.add_argument("--slow-uart", action="store_true")
    parser.add_argument("--gpio", action="append", type=gpio_setting, default=[], metavar="PIN=STATE",
                        help="set a spare GPIO (Z, 0 or 1) before tuning, each time the port is opened: "
                             "for a board with an antenna switch")
    parser.add_argument("--reopen-every", type=int, default=25,
                        help="bursts per opening of the port (0: all in one)")
    parser.add_argument("--jitter-ms", type=float, default=5.0,
                        help="longest random wait before each capture (0 turns it off)")
    args = parser.parse_args()
    if args.bursts < 1:
        parser.error("Expected a positive burst count")
    lib = ctypes.CDLL(str(Path(__file__).resolve().parent / "build/search.so"))
    search = lib.search
    search.argtypes = [ctypes.c_char_p, ctypes.c_int]
    search_shift = lib.search_shift
    search_shift.argtypes = [ctypes.c_char_p, ctypes.c_int, ctypes.c_double]
    for freq in args.mhz:
        tune = round(freq) + args.tune_offset_mhz
        shift_hz = round((freq - tune) * 1e6)
        hits = Counter()
        left = args.bursts
        while left:
            # Opening the port restarts the board, and with it the 1 ms grid its captures start on.
            # A run split over several openings does not depend on where one grid puts PSS and SSS.
            n = min(left, args.reopen_every) if args.reopen_every > 0 else left
            if left != args.bursts:
                time.sleep(2)
            capture_session(args, tune, shift_hz, n, hits, search, search_shift, left == args.bursts)
            left -= n
        repeated = {pci: n for pci, n in hits.items() if n >= 2}
        where = f"{freq:g} MHz" + (f" (tuned {tune}, shifted {shift_hz / 1e3:+g} kHz)" if shift_hz else "")
        print(f"{where}, {args.bursts} bursts, repeated PCI candidates {repeated}", flush=True)
        time.sleep(2)


if __name__ == "__main__":
    main()
