"""Exercise the actual terminal renderer in a disposable PTY without USB."""
import fcntl
import os
import pty
import select
import struct
import subprocess
import termios
import time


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
                resize(36, 10)
            if select.select([master], [], [], 0.15)[0]:
                output.extend(os.read(master, 8192))
            if b"[y] yes" in output and not sent:
                os.write(master, key)
                sent = True
        while select.select([master], [], [], 0)[0]:
            output.extend(os.read(master, 8192))
        assert not proc.returncode
        assert initial == termios.tcgetattr(slave)
        assert b"\x1b[?1049h" in output and b"\x1b[?1049l" in output
        assert "очкаscii".encode() in output
        assert b"Unplug the case" in output and b"NOW plug back in" in output
        assert (b"come on?" if on else b"stay off?") in output
        assert (b"answer=1" if key == b"y" else b"answer=0") in output
        if not on:
            assert b"(  -  )" in output and b"(  o  )" in output
            before, after = output.split(b"Unplug the case", 1)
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
