"""Local boot harness for the isolated ARM64 Windows 26100.4349 test image."""

import hashlib
import mmap
import os
import struct
import subprocess
import sys
import time
from pathlib import Path

if (
    not __debug__
    or not os.getcwd().startswith("/home/zl/xnj-lab/run.")
    or not Path("active.qcow2").is_file()
):
    raise SystemExit("Use xnj-win from the installed phone-console directory")
pmu = Path(__file__).with_name("pmu.bin").read_bytes()
if (
    hashlib.sha256(pmu).hexdigest()
    != "9db1194e6e461b436a7ed2ff579483555ec5b92848e58c7702f6ec202a252e7a"
):
    raise SystemExit("Incompatible PMU fallback")
os.mkfifo("in")
fd = os.open("in", os.O_RDWR | os.O_NONBLOCK)
base = "/home/zl/xnj-lab/"
serial = (
    "type=file,path="
    + os.getcwd()
    + "/uart,input="
    + os.getcwd()
    + "/in,hardware=serial,num=1"
)
cpu_count = int(os.getenv("XNJ_CPUS", "1"))
if cpu_count not in (1, 2, 4):
    raise SystemExit("Only 1, 2 and 4 CPUs tested")
args = [
    base + "watch",
    "--extended-status",
    "run",
    "--name",
    "xnjkd",
    "--mem",
    "4096",
    "--cpus",
    str(cpu_count),
    "--cpu-affinity",
    sys.argv[1],
    "--hypervisor",
    "geniezone",
    "--disable-sandbox",
    "--no-pmu",
    "--no-rng",
    "--no-smt",
    "--no-usb",
    "--simplefb",
    "width=1280,height=720,poll-hz=60",
    "--serial",
    serial,
    "--serial",
    "type=stdout,hardware=sbsa,num=1,console,earlycon",
    "--block",
    "active.qcow2,id=esp,bootindex=1,sparse=false",
    base + ("secondary.fd" if cpu_count > 1 else "uart.fd"),
]
open("uart", "wb").close()
log = open("vm.log", "wb")
os.environ.pop("XNJ_TEST_DISPLAY", None)

import selectors
import socket
import threading


def listen(path, kind):
    s = socket.socket(socket.AF_UNIX, kind)
    s.bind(path)
    s.listen(3)
    return s


def prepare(args):
    kb = listen("key.sock", socket.SOCK_STREAM)
    ms = listen("mouse.sock", socket.SOCK_STREAM)
    viewer = listen("viewer.sock", socket.SOCK_SEQPACKET)
    args[-1:-1] = [
        "--input",
        "keyboard[path=key.sock]",
        "--input",
        "absolute-mouse[path=mouse.sock,width=1280,height=720]",
    ]

    def run():
        sockets = [kb.accept()[0], ms.accept()[0]]
        print("Input devices connected", flush=True)
        sel = selectors.DefaultSelector()
        for dev in sockets:
            sel.register(dev, selectors.EVENT_READ, "led")
        sel.register(viewer, selectors.EVENT_READ, "listen")
        held = set()
        while True:
            for key, _ in sel.select():
                s = key.fileobj
                if key.data == "listen":
                    peer, _ = s.accept()
                    sel.register(peer, selectors.EVENT_READ, "input")
                    continue
                if key.data == "led":
                    if not s.recv(1024):
                        return
                    continue
                try:
                    buf = s.recv(32)
                except ConnectionError:
                    buf = b""
                if not buf:
                    sel.unregister(s)
                    s.close()
                    for d, k in held:
                        sockets[d].sendall(struct.pack("<HHi", 1, k, 0) + bytes(8))
                    held.clear()
                    continue
                if len(buf) != 12:
                    continue
                d, t, k, _, v = struct.unpack("<HHHHi", buf)
                if d > 1 or t > 3 or k > 767:
                    continue
                if t == 1:
                    if v:
                        held.add((d, k))
                    else:
                        held.discard((d, k))
                sockets[d].sendall(struct.pack("<HHi", t, k, v))

    threading.Thread(target=run, daemon=True).start()


def show(p):
    time.sleep(2)
    if p.poll() is None and "XNJ_ANDROID_UID" in os.environ:
        with open("android.log", "wb") as fp:
            subprocess.Popen(
                [
                    sys.executable,
                    "/home/zl/xnj-lab/android_bridge.py",
                    os.environ["XNJ_ANDROID_UID"],
                ],
                stdout=fp,
                stderr=fp,
            )
        return
    if p.poll() is None:
        with open("viewer.log", "wb") as fp:
            subprocess.Popen(
                ["/home/zl/xnj-lab/xnj-view", str(p.pid)],
                stdout=fp,
                stderr=fp,
                env=dict(os.environ, DISPLAY=os.getenv("DISPLAY", ":1")),
            )


prepare(args)
p = subprocess.Popen(args, stdout=log, stderr=log)
threading.Thread(target=show, args=(p,), daemon=True).start()
Path("vm.pid").write_text(str(p.pid))
f = open("uart", "rb", buffering=0)
buf = bytearray()
t = time.monotonic()


def send(k, i, b=b""):
    os.write(
        fd,
        struct.pack("<IHHII", 0x30303030 if b else 0x69696969, k, len(b), i, sum(b))
        + b
        + (b"\xaa" if b else b""),
    )


last = 0
pid = 0x80800000
seen = False
base = 0


def q(b, o=0):
    return struct.unpack_from("<Q", b, o)[0]


def advance():
    ctx = yield 0x3132, b"", b""
    assert len(ctx) == 912 and q(ctx, 264) == base + 0x201370
    print("RETURN", hex(q(ctx, 248) - base), flush=True)
    data = ctx[:264] + struct.pack("<Q", base + 0x201374) + ctx[272:]
    for i in range(0, 912, 32):
        part = data[i : i + 32]
        yield 0x3160, struct.pack("<III", i, len(part), 912), part
    check = yield 0x315F, struct.pack("<III", 0, 912, 0), b""
    assert check == data
    print("RESUMED debugger break", flush=True)


CPU_ON = 0x4A3DFC
started_cpus = set()
cpu_handle = None
handle = None


def handoff():
    # The child guest's simplefb precedes DRAM in this crosvm layout.
    proc = Path("/proc") / str(p.pid)
    assert (proc / "exe").samefile("/home/zl/xnj-lab/watch") and (
        proc / "cwd"
    ).samefile(".")
    mapped = []
    for f in (proc / "fd").iterdir():
        try:
            if (
                "memfd:crosvm_guest" in str(f.readlink())
                and f.stat().st_size == 0x100400000
            ):
                mapped.append(f)
        except FileNotFoundError:
            continue
    assert mapped and p.poll() is None
    with mapped[0].open("r+b", buffering=0) as stream:
        region = mmap.mmap(
            stream.fileno(), 32768, offset=0x400000 + 0xFEE00000 - 0x80000000
        )
    assert region[:8] == b"GZPSCI01", region[:8]
    return region


def cpu_on():
    global cpu_handle
    ctx = yield 0x3132, b"", b""
    assert len(ctx) == 912 and q(ctx, 264) == base + CPU_ON
    func, core, entry, context = struct.unpack_from("<4Q", ctx, 8)
    target = q(ctx, 8 + 15 * 8)
    print("CPU_ON", hex(func), core, hex(entry), hex(context), hex(target - base))
    assert (
        target == base + 0x4936F0 and func == 0xC4000003 and 1 <= core < cpu_count <= 8
    )
    assert (
        core not in started_cpus and 0x80000000 <= entry < 0x180000000 and not entry % 4
    )
    assert not 0xFEE00000 <= entry < 0xFEE08000
    if not started_cpus:
        # Route all-but-self IPIs through the guest's explicit GIC affinity
        # path. Broadcast IRM never completed the boot rendezvous here.
        assert (yield (base + 0x47DA28, 8)) == bytes.fromhex("09f540b9c9002836")
        ctrl = q((yield (base + 0xC100F8, 8)))
        flags = yield (ctrl + 0xF4, 4)
        print("GIC flags", flags.hex())
        assert flags == struct.pack("<I", 0x82B)
        yield 0x3131, struct.pack("<QII", ctrl + 0xF4, 4, 0), struct.pack("<I", 0x80B)
        assert (yield (ctrl + 0xF4, 4)) == struct.pack("<I", 0x80B)
    idx = core * 4096
    with handoff() as mailbox:
        assert mailbox[idx : idx + 36] == struct.pack(
            "<9I",
            0x10000009,
            0xA9444120,
            0xB40000B0,
            0xD280002A,
            0xF900292A,
            0xD5033F9F,
            0xD61F0200,
            0xD503205F,
            0x17FFFFFF,
        )
        assert not any(mailbox[idx + 64 : idx + 88])
        mailbox[idx + 64 : idx + 80] = struct.pack("<QQ", context, entry)
        mailbox.flush()
        assert struct.unpack_from("<QQ", mailbox, idx + 64) == (context, entry)
    started_cpus.add(core)
    yield 0x3135, struct.pack("<I", cpu_handle), b""
    if len(started_cpus) < cpu_count - 1:
        assert (yield (base + CPU_ON, 4)) == bytes.fromhex("e0013fd6")
        yield 0x3134, struct.pack("<Q", base + CPU_ON), b""
        cpu_handle = handle
    # Resume at the validated HVC handler with the original BLR return address.
    data = bytearray(ctx)
    struct.pack_into("<QQ", data, 24, 0xFEE00000 + idx, 0)
    struct.pack_into("<Q", data, 248, base + CPU_ON + 4)
    struct.pack_into("<Q", data, 264, target)
    for index in range(0, 912, 32):
        part = data[index : index + 32]
        yield 0x3160, struct.pack("<III", index, len(part), 912), part
    assert (yield 0x315F, struct.pack("<III", 0, 912, 0), b"") == data
    print("PSCI handoff", core)


def probe_smp():
    with handoff() as mailbox:
        print("AP markers", [q(mailbox, i * 4096 + 80) for i in range(1, cpu_count)])
    count = int.from_bytes((yield (base + 0xE08A80, 4)), "little")
    barrier = int.from_bytes((yield (base + 0xE08C4C, 4)), "little")
    print("KeNumberProcessors", count, "KiBarrierWait", barrier)
    if count != cpu_count or barrier:
        print("SMP not confirmed")


def timer():
    assert (yield (base + 296, 12)) == bytes.fromhex("5045000064aa22002564e9eb")
    assert (yield (base + 376, 12)) == bytes.fromhex("00a02401000800002a2baf00")
    # Exact build 26100.4349. Keep each processor's comparator and frequency.
    # After the periodic CNTV_CVAL_EL0 write, clear IMASK only if ENABLE is set.
    # The disabled timer path and compare values remain guest-controlled.
    src, dst, end = 0x213428, 0x665C00, 0x2133D0

    def branch(a, b):
        return 0x14000000 | (((b - a) // 4) & 0x3FFFFFF)

    assert (yield (base + src - 4, 8)) == struct.pack(
        "<II", 0xD51BE34A, branch(src, end)
    )
    assert (yield (base + end, 8)) == struct.pack("<II", 0xA8C27BFD, 0xA8C153F3)
    assert (yield (base + dst, 24)) == bytes(24)
    # MRS x16,CNTV_CTL_EL0 / TBZ x16,#0,done / BIC x16,x16,#2
    # MSR CNTV_CTL_EL0,x16 / ISB / done: B original epilogue
    ctl = struct.pack(
        "<6I",
        0xD53BE330,
        0x36000090,
        0x927EFA10,
        0xD51BE330,
        0xD5033FDF,
        branch(dst + 20, end),
    )
    for r, data in [(dst, ctl), (src, struct.pack("<I", branch(src, dst)))]:
        yield 0x3131, struct.pack("<QII", base + r, len(data), 0), data
        assert (yield (base + r, len(data))) == data
    print("TIMER confirmed", flush=True)

    # U-AVF's pmu-counter-emulation.S built with AArch64 as, for this Windows VM only.

    src, dst, read = 0x2B9260, 0x665C40, 0x61B0D0
    assert (yield (base + src, 8)) == bytes.fromhex("7f2303d5f353bba9")
    assert (yield (base + read, 8)) == bytes.fromhex("230080d2845582d2")
    pbuf = bytearray(pmu)
    assert len(pbuf) == 244 and (yield (base + dst, len(pbuf))) == bytes(len(pbuf))
    struct.pack_into("<I", pbuf, 0x48, branch(dst + 0x48, read) | 0x80000000)
    struct.pack_into("<I", pbuf, 0xF0, branch(dst + 0xF0, src + 4))
    for r, data in [
        (dst + j, bytes(pbuf[j : j + 32])) for j in range(0, len(pbuf), 32)
    ] + [(src, struct.pack("<I", branch(src, dst)))]:
        yield 0x3131, struct.pack("<QII", base + r, len(data), 0), data
        assert (yield (base + r, len(data))) == data
    print("CNTVCT fallback confirmed", flush=True)

    global cpu_handle
    if cpu_count > 1:
        assert (yield (base + CPU_ON, 4)) == bytes.fromhex("e0013fd6")
        yield 0x3134, struct.pack("<Q", base + CPU_ON), b""
        cpu_handle = handle
        print("PSCI ready", cpu_handle)


def scan():
    proc = q((yield (base + 0xE08AA8, 8)))
    print("PROC", hex(proc), flush=True)
    head = proc + 56
    li = q((yield (head, 8)))
    for count in range(32):
        if li == head:
            break
        th = li - 792
        info = yield (th, 808)
        if len(info) < 808:
            break
        top = q(info, 56)
        sp = q(info, 88)
        print("THREAD", count, hex(th), info[380], info[675], top - sp, flush=True)
        if 0 < top - sp < 0x10000 and sp > 0xFFFF000000000000:
            mem = yield (sp, min(3072, top - sp))
            print(
                "FRAMES",
                *[
                    hex(x - base)
                    for (x,) in struct.iter_unpack("<Q", mem[: len(mem) // 8 * 8])
                    if base <= x < base + 0x1000000 and not x % 4
                ],
                flush=True,
            )
        li = q(info, 792)


def readreq(a):
    global pid
    if len(a) == 3:
        op, args, extra = a
        send(2, pid, struct.pack("<I", op) + bytes(12) + args.ljust(40, b"\0") + extra)
        pid ^= 1
        return
    addr, n = a
    assert addr > 0xFFFF000000000000
    send(
        2,
        pid,
        struct.pack("<I", 0x3130)
        + bytes(12)
        + struct.pack("<QII", addr, n, 0)
        + bytes(24),
    )
    pid ^= 1


limit = int(os.environ.get("XNJ_LIMIT", "0"))
prev = None
task = None
resuming = False
try:
    while p.poll() is None and (not limit or time.monotonic() - t < limit):
        if os.statvfs(".").f_bavail * os.statvfs(".").f_frsize < 1800000000:
            break
        data = f.read()
        if not seen and time.monotonic() - t > 75:
            break
        if not data:
            time.sleep(0.005)
        buf.extend(data)
        if time.monotonic() - t > 16 and not seen and time.monotonic() - last > 5:
            send(6, 0)
            last = time.monotonic()
        while len(buf) >= 16:
            if buf[:4] not in (b"0000", b"iiii"):
                del buf[0]
                continue
            leader, k, n, i, s = struct.unpack_from("<IHHII", buf)
            if n > 16384:
                del buf[0]
                continue
            l = 16 if leader == 0x69696969 else 17 + n
            if len(buf) < l:
                break
            b = bytes(buf[16 : 16 + n])
            if l > 16 and (sum(b) != s or buf[l - 1] != 170):
                del buf[0]
                continue
            del buf[:l]
            print(
                round(time.monotonic() - t, 2), k, n, hex(i), b[:32].hex(), flush=True
            )
            if l == 16:
                continue
            last = time.monotonic() + 15
            send(4, i & ~0x800)
            if prev == i:
                continue
            prev = i
            if k == 11:
                assert b[:4] == struct.pack("<I", 0x3430)
                print(
                    "DISK",
                    b[64:].decode("utf-16le", "replace").strip(chr(0)),
                    flush=True,
                )
                send(11, pid, b[:4] + struct.pack("<I", 0xC000000F) + b[8:64])
                pid ^= 1
                continue
            if k == 3:
                print("MSG", repr(b[16:]), flush=True)
                continue
            if k == 2:
                op = struct.unpack_from("<I", b)[0]
                if op == 0x3134:
                    handle = struct.unpack_from("<I", b, 24)[0]
                    assert not any(b[8:12]), (op, b[:32].hex())
                try:
                    readreq(task.send(b[56:]))
                except StopIteration:
                    if not resuming:
                        time.sleep(45)
                        sys.exit()
                    task = None
                    send(
                        2,
                        pid,
                        struct.pack("<IHHI", 0x3136, 0, 0, 0)
                        + bytes(4)
                        + struct.pack("<I", 0x10002)
                        + bytes(36),
                    )
                    pid ^= 1
                continue
            elif k != 7:
                continue
            seen = True
            state = struct.unpack_from("<I", b)[0]
            if state == 0x3031:
                size = struct.unpack_from("<I", b, 32)[0]
                if not base and size and b"ntoskrnl.exe" in b.lower():
                    base = q(b, 40)
                if b"viostor.sys" in b.lower():
                    print("Storage driver loaded")
                print(
                    "LOAD",
                    hex(struct.unpack_from("<Q", b, 40)[0]),
                    repr(b[-size:] if size else b""),
                    flush=True,
                )
                if (
                    cpu_count > 1
                    and len(started_cpus) == cpu_count - 1
                    and not globals().get("checked")
                    and size
                ):
                    checked = True
                    resuming = True
                    task = probe_smp()
                    readreq(next(task))
                    continue
                if base and b"\\disk.sys" in b.lower() and "fixed" not in globals():
                    fixed = True
                    resuming = True
                    task = timer()
                    readreq(next(task))
                    continue
            else:
                print("STATE", hex(state), b[32:120].hex(), flush=True)
                if not base:
                    raise RuntimeError("No verified kernel loaded during resume")
                resuming = (
                    q(b, 24) == base + 0x201370
                    and struct.unpack_from("<I", b, 32)[0] == 0x80000003
                )
                if (
                    0 < q(b, 24) < (1 << 48)
                    and struct.unpack_from("<I", b, 32)[0] == 0x80000003
                ):
                    print(
                        "Forwarding user-mode breakpoint to guest exception handling",
                        hex(q(b, 24)),
                    )
                    send(
                        2,
                        pid,
                        struct.pack("<IHHI", 0x3136, 0, 0, 0)
                        + bytes(4)
                        + struct.pack("<I", 0x80010001)
                        + bytes(36),
                    )
                    pid ^= 1
                    continue
                off = q(b, 24) - base
                print("STOP", hex(off), flush=True)
                if (
                    cpu_count > 1
                    and cpu_handle
                    and off == CPU_ON
                    and struct.unpack_from("<I", b, 32)[0] == 0x80000003
                ):
                    resuming = True
                    task = cpu_on()
                else:
                    task = advance() if resuming else scan()
                readreq(next(task))
                continue
            send(
                2,
                pid,
                struct.pack("<IHHI", 0x3136, 0, 0, 0)
                + bytes(4)
                + struct.pack("<I", 0x10002)
                + bytes(36),
            )
            pid ^= 1
finally:
    if p.poll() is None:
        p.terminate()
        try:
            p.wait(4)
        except subprocess.TimeoutExpired:
            p.kill()
            p.wait()
    print("size", f.tell(), "status", p.returncode, flush=True)
    log.close()
    f.close()
    os.close(fd)
