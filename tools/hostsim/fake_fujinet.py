#!/usr/bin/env python3
#
# fake_fujinet.py - a stand-in FujiNet for the PC simulator's tests: it
# connects to BMAdam's FujiNet port, as FujiNet-PC does ("Bus over IP"), and
# serves one disk image as AdamNet's disk drive 1 (device 4), as FujiNet's
# D1. Every other device is silent, as an empty address is.
#
#   fake_fujinet.py PORT DISK.dsk [SECONDS]
#
# The protocol is adamcore's (src/boip.c): each packet starts with
# (type << 4) | device. From the ADAM: 0 RESET, 1 STATUS, 3 CLR, 4 RECEIVE,
# 6 SEND (a big-endian 16-bit length, the payload and an XOR checksum),
# D READY. Answers: 8 STATUS (size low and high, device type, status,
# checksum), 9 ACK, B DATA (length, payload, checksum). A block read is
# SEND of the block number (5 bytes), ACK, RECEIVE, ACK, CLR, DATA; a
# write is SEND of the block number, ACK, SEND of the block, ACK. The disk
# image is read as FujiNet reads ADAM disks (its sectors 5:1 interleaved).
#
# This file is part of BMAdam, a bare metal Coleco ADAM emulator for the
# Raspberry Pi. See LICENSE for licensing details.
#

import socket
import sys
import time

DEV = 4


def xor(data):
    c = 0
    for b in data:
        c ^= b
    return c


def offsets(block):
    lo = block * 1024
    hi = lo + 2560 if block % 4 < 2 else lo - 1536
    return lo, hi


def main():
    port, path = int(sys.argv[1]), sys.argv[2]
    seconds = float(sys.argv[3]) if len(sys.argv) > 3 else 60.0
    disk = bytearray(open(path, 'rb').read())
    end = time.time() + seconds
    sock = None
    while sock is None and time.time() < end:
        try:
            sock = socket.create_connection(('127.0.0.1', port), timeout=1)
        except OSError:
            time.sleep(0.2)
    if sock is None:
        print('fake_fujinet: no connection', flush=True)
        return 1
    sock.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
    sock.settimeout(0.5)
    print('fake_fujinet: connected', flush=True)
    buf = bytearray()
    block = 0
    reads = writes = 0

    def need(n):
        while len(buf) < n:
            try:
                got = sock.recv(4096)
            except socket.timeout:
                if time.time() > end:
                    raise EOFError
                continue
            if not got:
                raise EOFError
            buf.extend(got)

    try:
        while time.time() < end:
            need(1)
            head = buf[0]
            kind, dev = head >> 4, head & 0x0F
            if kind == 6:
                need(3)
                length = (buf[1] << 8) | buf[2]
                need(4 + length)
                payload = bytes(buf[3:3 + length])
                del buf[:4 + length]
                if dev != DEV:
                    continue
                if length == 5:
                    block = int.from_bytes(payload[0:4], 'little')
                elif length == 1024:
                    lo, hi = offsets(block)
                    disk[lo:lo + 512] = payload[:512]
                    disk[hi:hi + 512] = payload[512:]
                    open(path, 'wb').write(disk)
                    writes += 1
                sock.sendall(bytes([0x90 | dev]))
                continue
            del buf[:1]
            if dev != DEV:
                continue
            if kind == 1:                     # STATUS
                body = bytes([0x00, 0x04, 0x01, 0x40])
                sock.sendall(bytes([0x80 | dev]) + body + bytes([xor(body)]))
            elif kind in (4, 0xD):            # RECEIVE, READY
                sock.sendall(bytes([0x90 | dev]))
            elif kind == 3:                   # CLR: the block
                lo, hi = offsets(block)
                data = bytes(disk[lo:lo + 512] + disk[hi:hi + 512])
                sock.sendall(bytes([0xB0 | dev, 0x04, 0x00]) + data + bytes([xor(data)]))
                reads += 1
                print('fake_fujinet: read block %d' % block, flush=True)
    except EOFError:
        pass
    print('fake_fujinet: %d reads, %d writes' % (reads, writes), flush=True)
    sock.close()
    return 0


if __name__ == '__main__':
    sys.exit(main())
