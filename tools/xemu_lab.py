#!/usr/bin/env python3
"""Drive an isolated xemu running the retail game: boot, scripted pad input,
memory reads, frame captures. The reference side of a recomp-vs-xemu comparison.

    .venv/bin/python -I tools/xemu_lab.py run --route ROUTE --out DIR [--seconds N]
    .venv/bin/python -I tools/xemu_lab.py shot --out DIR       (attach to a running lab)

Isolation (never touches the user's own xemu or its disk):
  * a private directory (default /var/tmp/dah-xemu-lab) holding copies of the
    EEPROM and HDD image and a private xemu.toml; the HDD copy is made once and
    reused, and xemu runs with -snapshot so even that copy is never written;
  * its own GDB port (1235) and QMP port (4445);
  * refuses to start if another xemu is running (the HDD lock would fail anyway).

Input: port 1 is bound to xemu's keyboard device only so the title sees a pad
plugged in (with nothing bound it polls XGetDeviceChanges forever and never
opens one). The state it reads is ours: XInputGetState (0x002216B5) is overwritten
in guest memory with a 25-byte stub that copies a pad-state buffer (PAD_BUF, inside
the same function) and returns ERROR_SUCCESS. The driver halts the guest only to
rewrite that buffer when the route moves to its next step.

Routes: one step per line, timed in title loops (the frame counter at 0x0025B1DC):
    <loops> <buttons> [lx ly rx ry]
  buttons: '-' or a '+'-joined list of START BACK A B X Y BLACK WHITE LT RT UP DOWN
  LEFT RIGHT LS RS; sticks -32768..32767. '#' starts a comment. Example:
    600  -            # wait
    10   START        # press START for 10 loops
    120  -
Frames: savevm (flushes GPU surfaces to RAM) then QMP pmemsave of the scanout; xemu
has no QMP screendump. Memory: QMP memsave. Both run with the VM running.
"""
import argparse
import json
import os
import shutil
import socket
import struct
import subprocess
import sys
import time

USER_XEMU = os.path.expanduser("~/.var/app/app.xemu.xemu/data/xemu/xemu")
LAB = "/var/tmp/dah-xemu-lab"
GDB_PORT, QMP_PORT = 1235, 4445
XINPUT_GETSTATE = 0x002216B5
LOOP_COUNTER = 0x0025B1DC

BUTTONS = {   # XINPUT_GAMEPAD wButtons; analog buttons go in bAnalogButtons[]
    "UP": 0x0001, "DOWN": 0x0002, "LEFT": 0x0004, "RIGHT": 0x0008,
    "START": 0x0010, "BACK": 0x0020, "LS": 0x0040, "RS": 0x0080,
}
ANALOG = {"A": 0, "B": 1, "X": 2, "Y": 3, "BLACK": 4, "WHITE": 5, "LT": 6, "RT": 7}


# ---------------------------------------------------------------- setup / launch
def setup(fresh=False):
    os.makedirs(LAB, exist_ok=True)
    hdd = os.path.join(LAB, "xbox_hdd.qcow2")
    if fresh or not os.path.exists(hdd):
        shutil.copyfile(os.path.join(USER_XEMU, "xbox_hdd.qcow2"), hdd)
    shutil.copyfile(os.path.join(USER_XEMU, "eeprom.bin"), os.path.join(LAB, "eeprom.bin"))
    toml = f"""[general]
show_welcome = false
[display]
renderer = 'VULKAN'
[input.bindings]
port1 = 'keyboard'
[sys.files]
bootrom_path = '{USER_XEMU}/mcpx_1.0.bin'
flashrom_path = '{USER_XEMU}/Complex_4627.bin'
eeprom_path = '{LAB}/eeprom.bin'
hdd_path = '{hdd}'
dvd_path = '{USER_XEMU}/Destroy All Humans (USA).iso'
"""
    open(os.path.join(LAB, "xemu.toml"), "w").write(toml)


def launch(log):
    if subprocess.run(["pgrep", "-x", "xemu"], capture_output=True).returncode == 0:
        sys.exit("another xemu is running; refusing to start the lab (would share its HDD lock)")
    env = dict(os.environ, XDG_RUNTIME_DIR="/run/user/1000", WAYLAND_DISPLAY="wayland-1")
    cmd = ["flatpak", "run", f"--filesystem={LAB}", "app.xemu.xemu",
           "-config_path", os.path.join(LAB, "xemu.toml"),
           "-snapshot",
           "-gdb", f"tcp:127.0.0.1:{GDB_PORT}",
           "-qmp", f"tcp:127.0.0.1:{QMP_PORT},server,nowait"]
    return subprocess.Popen(cmd, env=env, stdout=log, stderr=subprocess.STDOUT)


def wait_port(port, secs=60):
    t0 = time.time()
    while time.time() - t0 < secs:
        try:
            # QMP is safe to probe; the GDB port is NOT (a connect pauses the VM).
            socket.create_connection(("127.0.0.1", port), timeout=1).close()
            return True
        except OSError:
            time.sleep(0.5)
    return False


# ---------------------------------------------------------------- QMP
class Qmp:
    def __init__(self, port=QMP_PORT):
        self.s = socket.create_connection(("127.0.0.1", port), timeout=30)
        self.f = self.s.makefile("rwb")
        json.loads(self.f.readline())                # greeting
        self.cmd("qmp_capabilities")

    def cmd(self, name, **args):
        self.f.write(json.dumps({"execute": name, "arguments": args}).encode() + b"\n")
        self.f.flush()
        while True:
            r = json.loads(self.f.readline())
            if "return" in r or "error" in r:
                return r

    def hmp(self, line):
        return self.cmd("human-monitor-command", **{"command-line": line})


# ---------------------------------------------------------------- GDB remote protocol
class Gdb:
    """Minimal RSP client. NOTE: connecting pauses the VM (xemu gdbstub)."""

    def __init__(self, port=GDB_PORT):
        # Long timeout: the title does not poll the pad during loading screens.
        self.s = socket.create_connection(("127.0.0.1", port), timeout=180)
        self.buf = b""

    def _pkt(self):
        while True:
            st = self.buf.find(b"$")
            if st >= 0:
                e = self.buf.find(b"#", st)
                if e >= 0 and len(self.buf) >= e + 3:
                    data = self.buf[st + 1:e]
                    self.buf = self.buf[e + 3:]
                    self.s.sendall(b"+")
                    return data.decode("latin-1")
            chunk = self.s.recv(65536)
            if not chunk:
                raise EOFError("gdb stub closed")
            self.buf += chunk

    def send(self, c):
        self.s.sendall(f"${c}#{sum(c.encode()) & 0xff:02x}".encode())

    def cmd(self, c):
        self.send(c)
        while True:
            r = self._pkt()
            if r[:1] in ("T", "S") and c not in ("?",) and len(r) < 64 and not c.startswith(("g", "m")):
                continue                                 # stray stop reply
            return r

    def wait_stop(self):
        while True:
            r = self._pkt()
            if r[:1] in ("T", "S"):
                return r

    def regs(self):
        g = self.cmd("g")
        return list(struct.unpack("<16I", bytes.fromhex(g[:128])))

    def set_regs(self, regs):
        g = self.cmd("g")                              # keep the segment/fpu tail as is
        head = struct.pack("<16I", *regs).hex()
        return self.cmd("G" + head + g[128:])

    def read(self, va, n):
        out = b""
        while n:
            k = min(n, 2048)
            r = self.cmd(f"m{va:x},{k:x}")
            if r.startswith("E") or not r:
                raise IOError(f"read {va:#x}: {r}")
            out += bytes.fromhex(r)
            va += k
            n -= k
        return out

    def write(self, va, data):
        return self.cmd(f"M{va:x},{len(data):x}:{data.hex()}")

    def u32(self, va):
        return struct.unpack("<I", self.read(va, 4))[0]


# ---------------------------------------------------------------- routes
def parse_route(path):
    steps = []
    for line in open(path):
        line = line.split("#", 1)[0].split()
        if not line:
            continue
        loops = int(line[0])
        btn = line[1] if len(line) > 1 else "-"
        sticks = [int(x) for x in line[2:6]] + [0] * (4 - len(line[2:6]))
        digital, analog = 0, [0] * 8
        if btn != "-":
            for b in btn.upper().split("+"):
                if b in BUTTONS:
                    digital |= BUTTONS[b]
                elif b in ANALOG:
                    analog[ANALOG[b]] = 255
                else:
                    sys.exit(f"unknown button {b!r} in {path}")
        steps.append((loops, digital, analog, sticks))
    return steps


def pad_bytes(packet, digital, analog, sticks):
    return struct.pack("<IH8B4h", packet, digital, *analog, *sticks)


# XInputGetState replacement, written over the title's own copy (115 bytes long):
#   push esi; push edi; mov edi,[esp+0x10] (pState); mov esi,PAD_BUF; mov ecx,22;
#   rep movsb; pop edi; pop esi; xor eax,eax; ret 8
# The pad state then lives in guest memory at PAD_BUF, and the route driver only
# halts the guest when the state changes -- a breakpoint per poll ran ~30x slower
# than real time (the title polls several times per frame).
PAD_BUF = XINPUT_GETSTATE + 0x40


def stub_bytes():
    return (b"\x56\x57\x8B\x7C\x24\x10\xBE" + struct.pack("<I", PAD_BUF) +
            b"\xB9\x16\x00\x00\x00\xF3\xA4\x5F\x5E\x33\xC0\xC2\x08\x00")


def qmp_u32(qmp, va):
    """Read a guest-virtual dword while the VM runs (HMP 'x', no halt)."""
    r = qmp.hmp(f"x /1wx {va:#x}")["return"]
    return int(r.split(":")[1].split()[0], 16)


def run_route(qmp, gdb, steps, log=print, poll=0.05):
    """Replay `steps`. The guest is halted on entry (GDB just attached).

    Loop 0 is the frame counter at the title's first XInputGetState call -- the
    same origin the recomp's DAH_ROUTE player uses -- so one breakpoint hit
    finds it; then the stub goes in and the breakpoint comes out."""
    gdb.cmd(f"Z0,{XINPUT_GETSTATE:x},1")
    gdb.send("c")
    while True:
        gdb.wait_stop()
        if gdb.regs()[8] == XINPUT_GETSTATE:
            break
        gdb.send("c")
    gdb.cmd(f"z0,{XINPUT_GETSTATE:x},1")
    gdb.write(PAD_BUF, pad_bytes(1, 0, [0] * 8, [0] * 4))
    gdb.write(XINPUT_GETSTATE, stub_bytes())
    loop0 = gdb.u32(LOOP_COUNTER)
    log(f"  first pad poll at frame counter {loop0}")
    gdb.send("c")
    events, at, packet = [], 0, 1
    for i, (loops, digital, analog, sticks) in enumerate(steps):
        gdb.s.sendall(b"\x03")
        gdb.wait_stop()
        packet += 1
        gdb.write(PAD_BUF, pad_bytes(packet, digital, analog, sticks))
        loop = gdb.u32(LOOP_COUNTER)
        gdb.send("c")
        events.append({"step": i, "loop": loop, "rel": loop - loop0, "planned": at,
                       "buttons": digital, "analog": analog, "sticks": sticks})
        log(f"  loop {loop - loop0:6d} (planned {at:6d}): step {i} buttons={digital:#06x} "
            f"analog={analog} sticks={sticks}")
        at += loops
        while qmp_u32(qmp, LOOP_COUNTER) - loop0 < at:
            time.sleep(poll)
    gdb.s.sendall(b"\x03")
    gdb.wait_stop()
    gdb.write(PAD_BUF, pad_bytes(packet + 1, 0, [0] * 8, [0] * 4))
    gdb.send("c")
    return events


PCRTC_START = 0xFD600800          # NV2A scanout base register (physical address of the frame)


def capture_frame(qmp, png, w=640, h=480):
    """The frame being scanned out, read from guest RAM. All over QMP, VM running.

    xemu keeps render targets on the host GPU; `savevm` on a running VM makes it
    download them into guest RAM first (nv2a_vm_state_change). Never savevm a
    paused guest: that path can deadlock. Not an exact frame boundary: the guest
    keeps running between the save and the copy.
    """
    r = qmp.hmp("savevm dahlab")
    reg = qmp.hmp(f"xp /1wx {PCRTC_START:#x}")["return"]
    start = int(reg.split(":")[1].split()[0], 16) & 0x07FFFFFF
    rawp = os.path.join(LAB, "scanout.bgra")
    qmp.cmd("pmemsave", val=start, size=w * h * 4, filename=rawp)
    subprocess.run(["magick", "-size", f"{w}x{h}", "-depth", "8", f"bgra:{rawp}",
                    "-alpha", "off", png], check=True)
    os.remove(rawp)
    return {"png": png, "scanout_phys": hex(start), "savevm": r.get("return", r)}


def dump_memory(qmp, out, ranges):
    for rng in ranges:
        va, n = (int(x, 16) for x in rng.split(":"))
        tmp = os.path.join(LAB, "mem.bin")
        qmp.cmd("memsave", val=va, size=n, filename=tmp)
        shutil.move(tmp, os.path.join(out, f"mem_{va:08x}.bin"))


# ---------------------------------------------------------------- commands
def cmd_run(a):
    os.makedirs(a.out, exist_ok=True)
    setup(fresh=a.fresh)
    log = open(os.path.join(a.out, "xemu.log"), "w")
    p = launch(log)
    qmp = None
    try:
        if not wait_port(QMP_PORT, 90):
            sys.exit("xemu did not open its QMP port")
        qmp = Qmp()
        print("xemu up:", qmp.cmd("query-status").get("return"))
        time.sleep(a.boot)                               # let the title load its code
        gdb = Gdb()
        print("gdb attached (VM paused):", gdb.cmd("?"))
        steps = parse_route(a.route)
        t0 = time.time()
        events = run_route(qmp, gdb, steps)
        print("route done in %.1f s wall" % (time.time() - t0))
        json.dump(events, open(os.path.join(a.out, "input_events.json"), "w"), indent=1)
        gdb.s.close()                                    # guest left running
        loop0 = events[0]["loop"] if events else 0
        for target in a.shot_loop:
            while qmp_u32(qmp, LOOP_COUNTER) - loop0 < target:
                time.sleep(0.02)
            got = qmp_u32(qmp, LOOP_COUNTER) - loop0
            print(f"loop {target} (at +{got}):",
                  capture_frame(qmp, os.path.join(a.out, f"loop{target}.png")))
        time.sleep(a.settle)
        print("frame:", capture_frame(qmp, os.path.join(a.out, "frame.png")))
        loop = qmp_u32(qmp, LOOP_COUNTER)
        dump_memory(qmp, a.out, a.mem)
        json.dump({"loop_at_capture": loop, "route": a.route, "steps": len(steps)},
                  open(os.path.join(a.out, "capture.json"), "w"), indent=1)
        print("done:", a.out, "loop", loop)
        if a.keep:
            print("leaving xemu running (pid %d)" % p.pid)
            return
    finally:
        if not a.keep:
            try:
                (qmp or Qmp()).cmd("quit")
            except Exception:                           # noqa: BLE001
                pass
            try:
                p.wait(timeout=20)
            except subprocess.TimeoutExpired:
                p.kill()



def main():
    ap = argparse.ArgumentParser()
    sub = ap.add_subparsers(dest="cmd", required=True)
    r = sub.add_parser("run")
    r.add_argument("--route", required=True)
    r.add_argument("--out", required=True)
    r.add_argument("--settle", type=float, default=2.0)
    r.add_argument("--boot", type=float, default=20.0, help="seconds before attaching")
    r.add_argument("--shot-loop", type=int, action="append", default=[],
                   help="also capture when the route clock reaches this loop (DAH_SHOT_LOOP)")
    r.add_argument("--mem", action="append", default=[], help="hexva:hexlen to dump")
    r.add_argument("--fresh", action="store_true", help="re-copy the HDD image")
    r.add_argument("--keep", action="store_true", help="leave xemu running")
    s = sub.add_parser("shot")
    s.add_argument("--out", required=True)
    a = ap.parse_args()
    if a.cmd == "run":
        cmd_run(a)
    else:
        os.makedirs(a.out, exist_ok=True)
        print(capture_frame(Qmp(), os.path.join(a.out, "frame.png")))


if __name__ == "__main__":
    main()
