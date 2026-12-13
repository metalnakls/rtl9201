"""Exercise the actual terminal renderer in a disposable PTY without USB."""
import fcntl
import os
import pty
import select
import struct
import subprocess
import termios
import time
import sys
sys.path.insert(0, "tools")
from steps import read_steps

labels = read_steps("steps.md")
def found(key, output):
    import re
    flat = re.sub(rb"\x1b\[[0-9;?]*[a-zA-Z]", b" ", output)
    return b" ".join(labels[key].encode().split()) in b" ".join(flat.split())


def exercise(key, on):
    master, slave = pty.openpty()
    initial = termios.tcgetattr(slave)

    def resize(width, height):
        fcntl.ioctl(slave, termios.TIOCSWINSZ, struct.pack("HHHH", height, width, 0, 0))

    resize(80, 24)
    proc = subprocess.Popen(["build/wizard-test"] + (["on"] if on else []),
                            stdin=slave, stdout=slave, stderr=slave)
    start = time.monotonic()
    output = bytearray()
    sent = False
    try:
        while proc.poll() is None:
            elapsed = time.monotonic() - start
            assert elapsed < 9
            if on and elapsed > 0.6:
                resize(36, 10) if elapsed > 2 else resize(52, 18)
            if select.select([master], [], [], 0.15)[0]:
                output.extend(os.read(master, 8192))
            if found("answers", output) and not sent:
                os.write(master, key)
                sent = True
        while select.select([master], [], [], 0)[0]:
            output.extend(os.read(master, 8192))
        assert not proc.returncode
        assert initial == termios.tcgetattr(slave)
        assert b"\x1b[?1049h" in output and b"\x1b[?1049l" in output
        assert "очкаscii".encode() not in output
        assert found("already_set" if on else "unplug",output) and found("reconnect",output)
        assert found("confirm_on" if on else "confirm_off",output)
        assert (b"answer=1" if key == b"y" else b"answer=0") in output
        if on:
            assert b"(o)@(o)" in output and b"/_______/" in output
        if not on:
            assert b"    --    " in output and b"    @@" in output
            before, after = output.split(labels["unplug"].splitlines()[0].encode(), 1)
            assert b"*" in before and b"*" not in after
        print("PASS  terminal", key.decode(), "on" if on else "off")
    finally:
        if proc.poll() is None:
            proc.kill()
            proc.wait()
        os.close(slave)
        os.close(master)


exercise(b"y", False)
exercise(b"n", True)
