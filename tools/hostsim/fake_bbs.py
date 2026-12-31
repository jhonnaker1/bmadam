#!/usr/bin/env python3
#
# fake_bbs.py - a stand-in bulletin board for the PC simulator's tests of the
# modem: it speaks telnet as many do, greets, sends small letters back as capitals,
# and hangs up at a Return.
#
#   fake_bbs.py PORT [SECONDS] > LOG
#
# The log has every byte that came, in hex.
#
# This file is part of BMAdam, a bare metal Coleco ADAM emulator for the
# Raspberry Pi. See LICENSE for licensing details.
#

import socket
import sys

IAC = 255


def main():
    port = int(sys.argv[1])
    server = socket.socket()
    server.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    server.bind(('127.0.0.1', port))
    server.listen(1)
    server.settimeout(float(sys.argv[2]) if len(sys.argv) > 2 else 60)
    print('ready', flush=True)
    s, _ = server.accept()
    s.settimeout(30)
    # WILL ECHO, DO TERMINAL-TYPE, DO NAWS, WILL ECHO again, and ask for the type;
    # then a 255 of its own and a CR NUL.
    s.sendall(bytes([IAC, 251, 1, IAC, 253, 24, IAC, 253, 31, IAC, 251, 1,
                     IAC, 250, 24, 1, IAC, 240]) + b'WELCOME' + bytes([IAC, IAC]) + b'\r\0>')
    got = b''
    try:
        while b'\r' not in got:
            data = s.recv(256)
            if not data:
                print('they hung up')
                break
            got += data
            s.sendall(bytes(c - 32 for c in data if 97 <= c <= 122))
        else:
            s.sendall(b'BYE')
    except OSError as e:
        print(e)
    print(got.hex(), flush=True)
    s.close()


main()
