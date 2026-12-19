"""Read-only framebuffer and scoped input for the paired Android viewer."""

import mmap
import select
import socket
import struct
import sys
import time
from pathlib import Path

WIDTH, HEIGHT = 1280, 720
FRAME_SIZE = WIDTH * HEIGHT * 4
BASE = Path("/home/zl/xnj-lab")


def valid(pid):
    proc = Path("/proc") / str(pid)
    return (proc / "exe").samefile(BASE / "watch") and (proc / "cwd").samefile(".")


def framebuffer(pid):
    if not valid(pid):
        raise RuntimeError("Unexpected VM")
    for fd in (Path("/proc") / str(pid) / "fd").iterdir():
        try:
            if (
                "memfd:crosvm_guest" in str(fd.readlink())
                and fd.stat().st_size == 0x100400000
            ):
                with fd.open("rb") as f:
                    return mmap.mmap(f.fileno(), FRAME_SIZE, access=mmap.ACCESS_READ)
        except FileNotFoundError:
            continue
    raise RuntimeError("No matching simplefb")


def translate(ctrl, kind, a, b):
    def emit(device, event, code, value):
        ctrl.sendall(struct.pack("<HHHHi", device, event, code, 0, value))

    if kind in (1, 2) and 0 <= a < WIDTH and 0 <= b < HEIGHT:
        emit(1, 3, 0, a)
        emit(1, 3, 1, b)
        if kind == 1:
            emit(1, 1, 272, 1)
    elif kind == 3:
        emit(1, 1, 272, 0)
    elif kind == 4 and 0 < a < 248 and b in (0, 1):
        emit(0, 1, a, b)
        emit(0, 0, 0, 0)
        return
    elif kind == 5:
        emit(1, 1, 273, 1)
        emit(1, 0, 0, 0)
        emit(1, 1, 273, 0)
    elif kind == 6 and a in (-1, 1):
        emit(1, 2, 8, a)
    else:
        return
    emit(1, 0, 0, 0)


def session(pid, uid, fb):
    with (
        socket.socket(socket.AF_UNIX) as app,
        socket.socket(socket.AF_UNIX, socket.SOCK_SEQPACKET) as ctrl,
    ):
        app.settimeout(3)
        app.connect("\0org.xnj.console.v1")
        _, peer, _ = struct.unpack(
            "3i", app.getsockopt(socket.SOL_SOCKET, socket.SO_PEERCRED, 12)
        )
        if peer != uid or uid < 10000:
            raise RuntimeError("Unexpected APK uid")
        ctrl.connect("viewer.sock")
        app.sendall(b"XNJ1")
        print("Android attached", peer, flush=True)
        previous = None
        heartbeat = 0
        deadline = 0
        partial = bytearray()
        while valid(pid):
            wait = max(0, deadline - time.monotonic())
            if select.select([app], [], [], wait)[0]:
                data = app.recv(4096)
                if not data:
                    return
                partial.extend(data)
                while len(partial) >= 12:
                    translate(ctrl, *struct.unpack_from(">iii", partial))
                    del partial[:12]
            if time.monotonic() >= deadline:
                deadline = time.monotonic() + 0.05
                frame = fb[:]
                if previous != frame or deadline > heartbeat:
                    heartbeat = deadline + 1
                    app.sendall(frame)
                    previous = frame


if __name__ == "__main__":
    pid = int(Path("vm.pid").read_text())
    uid = int(sys.argv[1])
    with framebuffer(pid) as fb:
        while Path(f"/proc/{pid}/exe").exists() and valid(pid):
            try:
                session(pid, uid, fb)
            except (ConnectionError, TimeoutError):
                pass
            time.sleep(1)
