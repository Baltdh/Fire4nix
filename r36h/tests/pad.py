#!/usr/bin/env python3
"""Drives the browser with fake gamepad events and takes screenshots.

usage: pad.py DEVICE_OR_FIFO OUTPUT_DIR step...
Steps: a button name (up, a, start...), select+start, shot:NAME, wait:SECONDS,
       stick:X,Y,SECONDS and type:text (typed on the on-screen keyboard).
With "uinput" as the device, a virtual R36H gamepad is created first.
"""
import fcntl
import os
import struct
import subprocess
import sys
import time

KEYS = {"b": 0x130, "a": 0x131, "x": 0x133, "y": 0x134, "l1": 0x136, "r1": 0x137, "l2": 0x138, "r2": 0x139,
        "select": 0x13A, "start": 0x13B, "up": 0x220, "down": 0x221, "left": 0x222, "right": 0x223}
ROWS = ["qwertyuiop", "asdfghjklç", "zxcvbnm./-", "1234567890"]


class Pad:
    def __init__(self, target):
        if target != "uinput":
            self.fd = os.open(target, os.O_RDWR)
            return
        self.fd = os.open("/dev/uinput", os.O_RDWR)
        for request, codes in ((0x40045564, (1, 3)), (0x40045565, KEYS.values()), (0x40045567, (0, 1, 3, 4))):
            for code in codes:
                fcntl.ioctl(self.fd, request, code)
        limits = [0] * 256
        for axis in (0, 1, 3, 4):
            limits[axis] = 1800
            limits[128 + axis - 64] = -1800
        os.write(self.fd, struct.pack("80s4HI256i", b"r36s_Gamepad", 0x19, 1, 1, 1, 0, *limits))
        fcntl.ioctl(self.fd, 0x5501)

    def event(self, kind, code, value):
        now = time.time()
        os.write(self.fd, struct.pack("llHHi", int(now), int(now % 1 * 1e6), kind, code, value)
                 + struct.pack("llHHi", int(now), 0, 0, 0, 0))

    def press(self, name):
        names = name.split("+")
        for key in names:
            self.event(1, KEYS[key], 1)
            time.sleep(.05)
        for key in reversed(names):
            self.event(1, KEYS[key], 0)
            time.sleep(.05)

    def type(self, text):
        row = col = 0
        for char in text:
            to_row = next(i for i, r in enumerate(ROWS) if char in r)
            to_col = ROWS[to_row].index(char)
            for name, count in (("down", to_row - row), ("up", row - to_row),
                                ("right", to_col - col), ("left", col - to_col)):
                for _ in range(count):
                    self.press(name)
            row, col = to_row, to_col
            self.press("a")


def main():
    pad = Pad(sys.argv[1])
    if sys.argv[3:] == ["hold"]:  # keep the device alive, steps come on stdin
        steps = (line.strip() for line in sys.stdin)
        print("ready", flush=True)
    else:
        steps = sys.argv[3:]
    for step in steps:
        name, _, value = step.partition(":")
        if name == "wait":
            time.sleep(float(value))
        elif name == "shot":
            subprocess.run(["grim", os.path.join(sys.argv[2], value + ".png")], check=True)
        elif name == "type":
            pad.type(value)
        elif name == "stick":
            x, y, seconds = value.split(",")
            pad.event(3, 0, int(x))
            pad.event(3, 1, int(y))
            time.sleep(float(seconds))
            pad.event(3, 0, 0)
            pad.event(3, 1, 0)
        else:
            pad.press(name)
            time.sleep(.15)
        print("step", step, flush=True)


if __name__ == "__main__":
    main()
