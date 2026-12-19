"""Host-side smoke tests. No VM, live sockets or guest disk required."""

import ast
import struct
import unittest
from pathlib import Path

import android_bridge as bridge


class Sink:
    def __init__(self):
        self.events = []

    def sendall(self, packet):
        dev, kind, code, reserved, value = struct.unpack("<HHHHi", packet)
        assert reserved == 0
        self.events.append((dev, kind, code, value))


class InputTest(unittest.TestCase):
    def setUp(self):
        self.sink = Sink()

    def test_drag(self):
        for event in [(1, 0, 0), (2, 1279, 719), (3, 0, 0)]:
            bridge.translate(self.sink, *event)
        self.assertEqual(
            self.sink.events,
            [
                (1, 3, 0, 0),
                (1, 3, 1, 0),
                (1, 1, 272, 1),
                (1, 0, 0, 0),
                (1, 3, 0, 1279),
                (1, 3, 1, 719),
                (1, 0, 0, 0),
                (1, 1, 272, 0),
                (1, 0, 0, 0),
            ],
        )

    def test_invalid_input(self):
        for event in [
            (1, -1, 0),
            (1, 1280, 1),
            (1, 0, 720),
            (4, 0, 1),
            (4, 248, 0),
            (4, 1, 3),
            (6, -9, 0),
            (0, 0, 0),
        ]:
            bridge.translate(self.sink, *event)
        self.assertFalse(self.sink.events)

    def test_right_click_and_win(self):
        for event in [(5, 0, 0), (4, 125, 1), (4, 125, 0)]:
            bridge.translate(self.sink, *event)
        self.assertEqual(
            self.sink.events[::2],
            [(1, 1, 273, 1), (1, 1, 273, 0), (0, 1, 125, 1), (0, 1, 125, 0)],
        )


class TimerTest(unittest.TestCase):
    def test_native_ack(self):
        # Cross-check the embedded AArch64 instructions against assembler output.
        import subprocess
        import tempfile

        with tempfile.TemporaryDirectory() as temp:
            obj = Path(temp) / "timer.o"
            raw = Path(temp) / "timer.bin"
            subprocess.run(
                ["aarch64-linux-gnu-as", "timer-ack.S", "-o", obj], check=True
            )
            subprocess.run(
                ["aarch64-linux-gnu-objcopy", "-O", "binary", "-j", ".text", obj, raw],
                check=True,
            )
            source = ast.parse(Path("local.py").read_text())
            args = next(
                node.value.args
                for node in ast.walk(source)
                if isinstance(node, ast.Assign)
                and isinstance(node.targets[0], ast.Name)
                and node.targets[0].id == "ctl"
            )
            self.assertEqual(
                raw.read_bytes(), struct.pack("<5I", *[arg.value for arg in args[1:6]])
            )


if __name__ == "__main__":
    unittest.main()
