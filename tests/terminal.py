"""Exercise the actual terminal renderer in a disposable PTY without USB."""
import fcntl
import os
import pty
import select
import struct
import subprocess
import termios
import time
import json
import re
from pathlib import Path

labels = {
    key.lower(): json.loads(value)
    for key, value in re.findall(r"^#define STEP_(\w+) (.+)$",
                                 Path("src/messages.h").read_text(), re.M)
}


def found(key, output):
    flat = re.sub(rb"\x1b\[[0-9;?]*[a-zA-Z]", b" ", output)
    return b" ".join(labels[key].encode().split()) in b" ".join(flat.split())


def exercise(key, on, mouse=False):
    master, slave = pty.openpty()
    initial = termios.tcgetattr(slave)

    def resize(width, height):
        fcntl.ioctl(slave, termios.TIOCSWINSZ, struct.pack("HHHH", height, width, 0, 0))

    resize(80, 24)
    env = os.environ.copy()
    env.pop("NO_COLOR",None)
    if on and not mouse: env["NO_COLOR"]="1"
    proc = subprocess.Popen(["build/wizard-test"] + (["on"] if on else []),
                            env=env, stdin=slave, stdout=slave, stderr=slave)
    start = time.monotonic()
    output = bytearray()
    sent = False
    try:
        while proc.poll() is None:
            elapsed = time.monotonic() - start
            assert elapsed < 9
            if on and not mouse and elapsed > 0.6:
                resize(36, 10) if elapsed > 2 else resize(52, 18)
            if select.select([master], [], [], 0.15)[0]:
                output.extend(os.read(master, 8192))
            if b"[n]" in output and not sent:
                if mouse:
                    match=re.search(rb"\x1b\[(\d+);(\d+)H\[y\]",output)
                    row,x=map(int,match.groups())
                    row-=4
                    x=17 if key==b"y" else 50
                    os.write(master,b"\x1b[<0;1;1m")
                    os.write(master,f"\x1b[<0;{x};{row}M\x1b[<0;{x};{row}m".encode())
                else:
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
        assert b"\x1b[?1000h" in output and b"\x1b[?1000l" in output
        assert found("bye",output.split(b"\x1b[?1000l")[-1])
        assert b"rtl9201" not in output
        assert b";2H.---------'" in output
        assert b";54H'" + b"-"*26 + b"\x1b" in output
        assert b"X-----'" in output
        if on and not mouse:
            assert b";35H'" + b"-"*17 + b"\x1b" in output
        else:
            assert b";2H.------]=" in output
        if mouse:
            prompt=output.split(b"\x1b[?1000h")[1].split(b"\x1b[?1000l")[0]
            assert (prompt.index("●".encode()) < prompt.index("○".encode())) == on
        if on and not mouse:
            assert b"38;5;" not in output
            assert b"(o)@(o)" in output and b"/_______/" in output
        if not on:
            flat=re.sub(rb"\x1b\[[0-9;]*m", b"",output)
            assert b"--" in flat and b"@@" in flat
            before, after = output.split(labels["unplug"].splitlines()[0].encode(), 1)
            assert "●".encode() in before and "●".encode() not in after.split(b"\x1b[?1000h")[0]
        print("PASS  terminal", key.decode(), "on" if on else "off")
    finally:
        if proc.poll() is None:
            proc.kill()
            proc.wait()
        os.close(slave)
        os.close(master)


exercise(b"y", False)
exercise(b"n", True)
exercise(b"y",False,True)
exercise(b"n",True,True)
