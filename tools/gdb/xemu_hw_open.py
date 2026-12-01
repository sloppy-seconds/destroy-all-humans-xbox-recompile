# Does hardware open t:\$u\contentmeta.xbx, and does it succeed?
#
# Our run logs:  [FILE] t:\$u\contentmeta.xbx -> 0xC000003A ERROR_PATH_NOT_FOUND
# T: is the title utility drive and contentmeta.xbx is Xbox content metadata -- a registry of
# content items. If our enumeration comes up short, a content list with 3 entries instead of a
# dozen (docs 4l) is exactly what follows. But on a real Xbox with no LIVE content this open
# would ALSO fail, so ours may be completely normal. This decides it.
#
# The title calls the kernel through its import table at 0x00225A20 (107 slots). The open used by
# the title's file wrapper is slot 31 -> VA 0x00225A9C (derived from the translator's indirect call
# at guest 0x000B212E). On hardware that slot holds the real kernel routine, so read it and break
# on the target rather than guessing a kernel address.
#
# At the target, walk the stack for anything shaped like OBJECT_ATTRIBUTES and print the name it
# points at. Names are UNICODE_STRING (Length, MaximumLength, Buffer) and may be ASCII or UTF-16.
import gdb

re = lambda x: int(gdb.parse_and_eval(x))

slot = 0x00225A9C


class OpenBreak(gdb.Breakpoint):
    count = 0

def read_str(addr, n, utf16):
    try:
        inf = gdb.selected_inferior()
        raw = bytes(inf.read_memory(addr, n))
    except Exception:
        return None
    if utf16:
        try:
            return raw.decode("utf-16-le", "replace")
        except Exception:
            return None
    return raw.decode("latin-1", "replace")


class OpenBreak(gdb.Breakpoint):
    count = 0

    def stop(self):
        self.count += 1
        esp = re("$esp")
        # OBJECT_ATTRIBUTES: Length(4) RootDirectory(4) ObjectName(4) Attributes(4)
        # OBJECT_NAME_INFORMATION / UNICODE_STRING: Length(2) MaxLength(2) Buffer(4)
        for i in range(0, 14):
            try:
                cand = re("*((unsigned int*)%d)" % (esp + 4 + 4 * i))
            except Exception:
                continue
            if not (0x00010000 <= cand < 0x80000000):
                continue
            try:
                oa_len = re("*((unsigned int*)%d)" % cand)
                name_pp = re("*((unsigned int*)%d)" % (cand + 8))
            except Exception:
                continue
            if oa_len not in (0x18, 0x10, 0x1C):
                continue
            if not (0x00010000 <= name_pp < 0x80000000):
                continue
            try:
                nlen = re("*((unsigned short*)%d)" % name_pp)
                buf = re("*((unsigned int*)%d)" % (name_pp + 4))
            except Exception:
                continue
            if not (0 < nlen <= 512) or not (0x00010000 <= buf < 0x80000000):
                continue
            s = read_str(buf, nlen, True)
            if s is None or not s.strip():
                s = read_str(buf, nlen, False)
            if s and s.strip():
                print("[HW-OPEN] %2d arg%-2d %s" % (self.count, i, s.replace("\x00", "")))
        return False


class Starter(gdb.Breakpoint):
    """The import table is only filled once the XBE is loaded, so the slot cannot be read at
    attach time -- it still reads 0. Break on the title's own indirect call site first; by the time
    that executes, the table is live."""

    def __init__(self):
        super().__init__("*0x000B212E", internal=True)
        self.done = False

    def stop(self):
        if self.done:
            return False
        self.done = True
        try:
            target = re("*((unsigned int*)%d)" % slot)
        except Exception as e:
            print("[HW-OPEN] cannot read thunk slot 0x%X: %s" % (slot, e))
            return True
        print("[HW-OPEN] thunk slot 0x%X -> kernel routine 0x%08X" % (slot, target))
        if target == 0:
            print("[HW-OPEN] slot still zero -- title not resident yet")
            return True
        try:
            OpenBreak("*%d" % target)
        except Exception as e:
            print("[HW-OPEN] could not set breakpoint on 0x%08X: %s" % (target, e))
        # NOTE: deliberately does NOT delete itself. Deleting a breakpoint from inside its own
        # stop() callback segfaults gdb (observed: fatal SIGSEGV in gdb right after this line).
        # The done flag makes repeat hits a no-op instead.
        return False


Starter()
print("[HW-OPEN] waiting for the title to load, then letting it run")
gdb.execute("continue")
