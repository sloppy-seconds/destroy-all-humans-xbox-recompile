#!/usr/bin/env python3
"""Poll guest memory over xemu's QEMU monitor and write a timestamped CSV.

Why the monitor instead of gdb breakpoints
------------------------------------------
A gdb stub breakpoint costs a stop/resume round-trip per hit. The three breakpoints in
xemu_drive_capture.gdb slowed the title to a crawl, which is worse than merely annoying: a sample
taken "when the player reached the farm" could not be trusted to be anywhere near the critical
allocation. The monitor reads guest RAM while the machine keeps running, so the title stays at full
speed and every sample carries a real timestamp.

What it reads
-------------
The title's sub-allocator cursors live in the heap object that MEM32(0x00250A9C) names (0x00278E58):

    +0x24  span start, static        +0x28  span end, static
    +0x2C  low cursor, moves up     +0x30  high cursor, moves down

Free space is high - low. The recompiler's own probe uses DAH_HEAP_LOW / DAH_HEAP_HIGH
(0x00278E84 / 0x00278E88 in recomp_manual.c) -- the same +0x2C/+0x30 -- so the two sides are directly
comparable. An earlier xemu script read +0x24/+0x28 and therefore reported a frozen "free" that was
really the static span; that is the bug this script exists to avoid repeating.

Usage
-----
    tools/monitor_poll.py [out.csv] [hz]

Start xemu with a monitor socket, e.g.
    flatpak run app.xemu.xemu -monitor tcp::4444,server,nowait
"""
import re
import socket
import sys
import time

HEAP = 0x00278E58
PORT = 4444
# The monitor prints the address with no 0x prefix ("00278e84: 0x... 0x...") and echoes the typed
# command back with ANSI cursor escapes, so match the data line by its bare hex address.
REPLY = re.compile(r"^[0-9a-f]+:\s*(.*)$", re.I | re.M)
WORD = re.compile(r"0x([0-9a-f]+)", re.I)
ANSI = re.compile(r"\x1b\[[0-9;?]*[A-Za-z]")


def drain(sock: socket.socket, timeout: float = 0.5) -> str:
    sock.settimeout(timeout)
    chunks = []
    try:
        while True:
            b = sock.recv(4096)
            if not b:
                break
            chunks.append(b)
            if b.rstrip().endswith(b")"):  # "(xemu)" prompt
                break
    except socket.timeout:
        pass
    return b"".join(chunks).decode("utf-8", "replace")


def cmd(sock: socket.socket, line: str) -> str:
    sock.sendall((line + "\n").encode())
    return drain(sock)


def read_words(sock: socket.socket, addr: int, n: int) -> list[int]:
    # `x/` reads VIRTUAL addresses through the guest CPU's page tables; `xp/` reads physical. The XDK
    # runs with the MMU on, so they are not the same, and only the virtual form agrees with what gdb
    # (and the recompiler, which is flat) reports. Using xp/ silently returned unrelated data.
    out = ANSI.sub("", cmd(sock, f"x/{n}xw 0x{addr:x}"))
    hits = REPLY.findall(out)
    if not hits:
        return []
    return [int(w, 16) for w in WORD.findall(hits[-1])][:n]


def main() -> int:
    out_path = sys.argv[1] if len(sys.argv) > 1 else "/var/tmp/heap_series.csv"
    hz = float(sys.argv[2]) if len(sys.argv) > 2 else 20.0
    period = 1.0 / hz

    s = socket.create_connection(("127.0.0.1", PORT), timeout=5)
    drain(s)

    with open(out_path, "w", buffering=1) as f:
        f.write("t,span_lo,span_hi,cur_lo,cur_hi,free_bytes\n")
        t0 = time.time()
        n = 0
        try:
            while True:
                # +0x24..+0x30 is four consecutive words.
                w = read_words(s, HEAP + 0x24, 4)
                if len(w) == 4:
                    free = (w[3] - w[2]) if w[3] >= w[2] else 0
                    f.write(f"{time.time()-t0:.3f},{w[0]:08x},{w[1]:08x},"
                            f"{w[2]:08x},{w[3]:08x},{free}\n")
                    n += 1
                time.sleep(period)
        except KeyboardInterrupt:
            pass
    print(f"samples={n} -> {out_path}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
