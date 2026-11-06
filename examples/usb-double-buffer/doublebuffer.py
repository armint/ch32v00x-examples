#!/usr/bin/env python3
"""Host side of the CH32V307 double-buffered OUT test (needs pyusb).

Finds the device 1209:0002. The device checks every bulk OUT packet (sequence
number, size and bytes) and counts the errors; this script reads the counters.
Checks, in this sequence:

1. 300 packets of different sizes, no delay on the device.
2. 100 packets while the device waits 5 ms before it reads each packet.
3. Timing with a device delay of 100 ms. The second packet must be accepted
   while the device still holds the first one (two buffers). The third packet
   must wait until the device has read the first one (NAK when both are full).
4. CLEAR_FEATURE(ENDPOINT_HALT) in the middle of a run: the data toggle goes
   to DATA0 on both sides and no packet is lost.
5. SET_INTERFACE (the endpoint opens again): the same.

Exit code 0: all checks pass.
"""

import struct
import sys
import time

import usb.core
import usb.util

VID, PID = 0x1209, 0x0002
EP_OUT = 0x02
REQ_SET_DELAY, REQ_RESET_STATS, REQ_GET_STATS = 0x10, 0x11, 0x12
ERROR_NAMES = {0: "none", 1: "sequence", 2: "size", 3: "pattern", 4: "short"}


class Link:
    def __init__(self, dev, mps):
        self.dev = dev
        self.mps = mps
        self.sequence = 0

    def set_delay(self, ms):
        self.dev.ctrl_transfer(0x40, REQ_SET_DELAY, ms, 0, None, timeout=1000)

    def reset(self):
        self.dev.ctrl_transfer(0x40, REQ_RESET_STATS, 0, 0, None, timeout=1000)
        self.sequence = 0

    def stats(self):
        data = bytes(self.dev.ctrl_transfer(0xC0, REQ_GET_STATS, 0, 0, 16, timeout=1000))
        packets, errors, first_packet, first_kind = struct.unpack("<IIII", data)
        return packets, errors, first_packet, first_kind

    def packet(self, size):
        seq = self.sequence
        body = bytes((seq * 7 + i) & 0xFF for i in range(4, size))
        self.sequence = (self.sequence + 1) & 0xFFFF
        return struct.pack("<HH", seq, size) + body

    def send(self, size, timeout=5000):
        self.dev.write(EP_OUT, self.packet(size), timeout=timeout)

    def sizes(self, count):
        choices = [4, 5, 17, self.mps // 2, self.mps - 1, self.mps]
        return [choices[i % len(choices)] for i in range(count)]

    def wait_for(self, packets, timeout):
        """Waits until the device has checked this many packets in this run."""
        end = time.monotonic() + timeout
        while True:
            got = self.stats()
            if got[0] >= packets or time.monotonic() > end:
                return got
            time.sleep(0.02)


def verdict(label, link, expected_packets, delay_ms):
    packets, errors, first_packet, first_kind = link.wait_for(expected_packets, 2 + expected_packets * delay_ms / 1000.0)
    if packets != expected_packets or errors != 0:
        print(f"FAIL: {label}: {packets} of {expected_packets} packets, {errors} errors"
              f" (first: packet {first_packet}, {ERROR_NAMES.get(first_kind, first_kind)})")
        return False
    print(f"ok: {label}: {packets} packets, no errors")
    return True


def run(link, label, count, delay_ms):
    link.set_delay(delay_ms)
    link.reset()
    for size in link.sizes(count):
        link.send(size)
    return verdict(label, link, count, delay_ms)


def timing(link):
    delay = 100
    link.set_delay(delay)
    link.reset()
    t0 = time.monotonic()
    link.send(link.mps)
    link.send(link.mps)
    two = (time.monotonic() - t0) * 1000
    t1 = time.monotonic()
    link.send(link.mps)
    third = (time.monotonic() - t1) * 1000
    ok = True
    print(f"timing: two packets {two:.1f} ms, third packet {third:.1f} ms (device delay {delay} ms)")
    if two > delay / 2:
        print("FAIL: the second packet waited for the first one: the endpoint is not double-buffered"
              " (check the UEP_BUF_MOD bit)")
        ok = False
    if third < delay / 2:
        print("FAIL: the third packet was accepted while both buffers were full")
        ok = False
    return verdict("timing run", link, 3, delay) and ok


def clear_halt_midway(link):
    link.set_delay(0)
    link.reset()
    for size in link.sizes(50):
        link.send(size)
    if not verdict("before clear_halt", link, 50, 0):
        return False
    link.dev.clear_halt(EP_OUT)
    for size in link.sizes(50):
        link.send(size)
    return verdict("after clear_halt", link, 100, 0)


def set_interface_midway(link):
    link.set_delay(0)
    link.reset()
    for size in link.sizes(50):
        link.send(size)
    if not verdict("before set_interface", link, 50, 0):
        return False
    # The reopen drops what waits and sets DATA0; the host does the same for its toggle.
    link.dev.set_interface_altsetting(interface=0, alternate_setting=0)
    link.reset()
    for size in link.sizes(50):
        link.send(size)
    return verdict("after set_interface", link, 50, 0)


def main():
    dev = usb.core.find(idVendor=VID, idProduct=PID)
    if dev is None:
        print("FAIL: device 1209:0002 not found")
        return 1
    dev.set_configuration()
    intf = dev.get_active_configuration()[(0, 0)]
    mps = usb.util.find_descriptor(intf, bEndpointAddress=EP_OUT).wMaxPacketSize
    speed = {usb.util.SPEED_HIGH: "high", usb.util.SPEED_FULL: "full"}.get(dev.speed, str(dev.speed))
    print(f"speed {speed}, bulk packet size {mps}")
    link = Link(dev, mps)

    checks = [
        lambda: run(link, "300 packets, no delay", 300, 0),
        lambda: run(link, "100 packets, 5 ms delay", 100, 5),
        lambda: timing(link),
        lambda: clear_halt_midway(link),
        lambda: set_interface_midway(link),
    ]
    for check in checks:
        if not check():
            return 1
    print("PASS: double-buffered OUT endpoint")
    return 0


if __name__ == "__main__":
    sys.exit(main())
