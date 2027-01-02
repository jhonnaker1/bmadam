#!/usr/bin/env python3
"""
make_supercart.py FILE - a 128K cartridge of our own on Opcode's Super Game Cartridge board,
for run_tests.sh: no game of Opcode's can come with BMAdam.

It looks for every bank in the three windows it doesn't run from, then counts its starts in
its flash chip, as a game keeps its scores: it erases 4K and programs a byte, from RAM. The
screen says "BANKS OK" and "START n", in the BIOS's letters. At its end it
leaves another bank at 8000H and waits in RAM, so it only starts again if a reset puts the
first one back.

This file is part of BMAdam, a bare metal Coleco ADAM emulator for the Raspberry Pi. See
LICENSE for licensing details.
"""
import sys

BANK, BANKS = 0x2000, 16
MARK = 0x0ff0               # where each bank has its number (not in the 4K it erases)
RAM = 0x7100                # the part that runs there
COUNT, BAD = 0x7000, 0x7001


class Code:
    def __init__(self, at):
        self.at, self.code, self.labels, self.uses = at, bytearray(), {}, []

    def __call__(self, *parts):
        for p in parts:
            if isinstance(p, int):
                self.code.append(p)
            elif isinstance(p, str):                       # a label's address
                self.uses.append((len(self.code), p, 2))
                self.code += b'\0\0'
            elif p[0] == 'rel':
                self.uses.append((len(self.code), p[1], 1))
                self.code.append(0)
            else:                                          # ('w', number)
                self.code += p[1].to_bytes(2, 'little')

    def label(self, name):
        self.labels[name] = self.at + len(self.code)

    def done(self):
        for at, name, size in self.uses:
            if size == 2:
                self.code[at:at + 2] = self.labels[name].to_bytes(2, 'little')
            else:
                self.code[at] = (self.labels[name] - (self.at + at + 1)) & 0xff
        return bytes(self.code)


def w(n):
    return ('w', n)


def poke(c, address, value):
    c(0x3e, value, 0x32, w(address))                       # ld a,value / ld (address),a


def chip(c, address, value):
    """A command's write, at the chip's own address, through the window at E000H."""
    poke(c, 0xfffe, address // BANK)
    poke(c, 0xe000 + address % BANK, value)


# ---- In RAM: the chip can't be run from while it is written to
r = Code(RAM)
SCORE = 0x1f000
poke(r, 0xfffe, SCORE // BANK)
r(0x3a, w(0xe000 + SCORE % BANK), 0x3c, 0x32, w(COUNT))    # count = (score) + 1
for a, v in ((0x5555, 0xaa), (0x2aaa, 0x55), (0x5555, 0x80), (0x5555, 0xaa), (0x2aaa, 0x55),
             (SCORE, 0x30)):
    chip(r, a, v)
r.label('erasing')
r(0x3a, w(0xe000 + SCORE % BANK), 0xfe, 0xff, 0x20, ('rel', 'erasing'))
for a, v in ((0x5555, 0xaa), (0x2aaa, 0x55), (0x5555, 0xa0)):
    chip(r, a, v)
poke(r, 0xfffe, SCORE // BANK)
r(0x3a, w(COUNT), 0x32, w(0xe000 + SCORE % BANK), 0x47)    # ld b,a
r.label('programming')
r(0x3a, w(0xe000 + SCORE % BANK), 0xb8, 0x20, ('rel', 'programming'), 0xc9)
r.label('end')
poke(r, 0xffff, 5)
r.label('wait')
r(0x18, ('rel', 'wait'))
ram = r.done()

# ---- In the first bank, at 8000H
c = Code(0x8024)
c(0xf3, 0xaf, 0x32, w(BAD))                                # di; bad = 0
for register, window in ((0xfffc, 0xa000), (0xfffd, 0xc000), (0xfffe, 0xe000)):
    c(0x06, 0)                                             # ld b,0
    c.label('bank%x' % window)
    c(0x78, 0x32, w(register), 0x3a, w(window + MARK), 0xb8, 0x28, 5, 0x3e, 1, 0x32, w(BAD),
      0x04, 0x78, 0xfe, BANKS, 0x20, ('rel', 'bank%x' % window))
c(0x21, 'ram', 0x11, w(RAM), 0x01, w(len(ram)), 0xed, 0xb0)   # ldir
c(0xcd, w(RAM))
c(0xcd, w(0x1f85), 0xcd, w(0x1f7f))                        # the BIOS: mode 1, and its letters
c(0x3e, 0xd0, 0x21, w(0x1b00), 0x11, w(1), 0xcd, w(0x1f82))    # no sprites
c(0x3e, 0xf4, 0x21, w(0x2000), 0x11, w(32), 0xcd, w(0x1f82))   # white on blue
c(0xaf, 0xd3, 0xbf, 0x3e, 0x58, 0xd3, 0xbf, 0x01, w(0x0300))
c.label('clear')
c(0x3e, 0x20, 0xd3, 0xbe, 0x0b, 0x78, 0xb1, 0x20, ('rel', 'clear'))
c(0xaf, 0xd3, 0xbf, 0x3e, 0x58, 0xd3, 0xbf)
c(0x21, 'good', 0x3a, w(BAD), 0xb7, 0x28, 3, 0x21, 'wrong')
c.label('print')
c(0x7e, 0xb7, 0x28, 5, 0xd3, 0xbe, 0x23, 0x18, ('rel', 'print'))
c(0x3a, w(COUNT), 0x06, 0x2f)                              # the count, to 99
c.label('tens')
c(0x04, 0xd6, 10, 0x30, ('rel', 'tens'), 0xc6, 0x3a, 0x4f, 0x78, 0xfe, 0x30, 0x28, 2, 0xd3, 0xbe,
  0x79, 0xd3, 0xbe)
for value, register in ((0xf4, 0x87), (0xc0, 0x81)):       # a blue border; the screen on
    c(0x3e, value, 0xd3, 0xbf, 0x3e, register, 0xd3, 0xbf)
c(0xc3, w(r.labels['end']))
c.label('good')
c(*b'BANKS OK'.ljust(32) + b'START \0')
c.label('wrong')
c(*b'BANKS WRONG'.ljust(32) + b'START \0')
c.label('ram')
c(*ram)
code = c.done()
assert len(code) < MARK - 0x24

image = bytearray(b'\xff' * BANK * BANKS)
# 55H AAH: the BIOS starts it at once, with no title. Its RST and interrupt
# entries, 800CH to 8023H, only return.
image[0:12] = bytes([0x55, 0xaa, 0, 0, 0, 0, 0, 0, 0, 0]) + (0x8024).to_bytes(2, 'little')
image[0x0c:0x21] = b'\xc9' * 21
image[0x21:0x24] = bytes([0xed, 0x45, 0])
image[0x24:0x24 + len(code)] = code
for n in range(BANKS):
    image[n * BANK + MARK] = n
image[SCORE] = 0
open(sys.argv[1], 'wb').write(image)
