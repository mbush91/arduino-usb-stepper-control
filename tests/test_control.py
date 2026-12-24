"""Check control.py against a fake Uno. Needs no hardware or pyserial."""
import contextlib
import io
import pathlib
import sys
import types
import unittest
from unittest import mock

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent))
sys.modules["serial"] = types.ModuleType("serial")
import control  # noqa: E402


class FakeUno:
    """Reply to each line, running on_write(uno, speed) first."""

    def __init__(self, on_write):
        self.on_write = on_write
        self.sent = []
        self.commands = None

    def __enter__(self):
        return self

    def __exit__(self, *args):
        pass

    def reset_input_buffer(self):
        pass

    def flush(self):
        pass

    def write(self, data):
        self.sent.append(int(data))
        self.reply = self.on_write(self, self.sent[-1])

    def readline(self):
        return self.reply


def run(on_write, first):
    uno = FakeUno(on_write)

    def read_commands(commands):
        uno.commands = commands
        commands.put(first)

    output = io.StringIO()
    with mock.patch.object(control.serial, "Serial", lambda *a, **k: uno, create=True), \
            mock.patch.object(control.time, "sleep"), \
            mock.patch.object(control, "read_commands", read_commands), \
            mock.patch.object(sys, "argv", ["control.py", "port"]), \
            contextlib.redirect_stdout(output):
        try:
            control.main()
            error = None
        except SystemExit as exc:
            error = str(exc)
    return uno.sent, output.getvalue(), error


class ControlTest(unittest.TestCase):
    def test_limit_stops_until_new_input(self):
        def uno(port, speed):
            if port.sent == [0, 300, 300]:
                port.commands.put(45)  # Typed before the notice, so discarded
                return b"ERR\r\n"
            if port.sent == [0, 300, 300, 0, 0, 0]:
                port.commands.put(15)  # Deliberate restart
            if speed == 15:
                port.commands.put(None)
            return b"OK\r\n"

        sent, output, error = run(uno, 300)
        self.assertEqual(sent, [0, 300, 300, 0, 0, 0, 15, 0])
        self.assertEqual(output.count("15-minute run limit"), 1)
        self.assertIsNone(error)

    def test_quit_typed_at_limit_is_kept(self):
        def uno(port, speed):
            if speed:
                port.commands.put(45)
                port.commands.put(None)
                return b"ERR\r\n"
            return b"OK\r\n"

        sent, _, error = run(uno, 300)
        self.assertEqual(sent, [0, 300, 0, 0])
        self.assertIsNone(error)

    def test_missing_reply_stops_and_exits(self):
        sent, _, error = run(lambda port, speed: b"" if speed else b"OK\r\n", 300)
        self.assertEqual(sent, [0, 300, 0])
        self.assertIn("No OK from Uno", error)


if __name__ == "__main__":
    unittest.main()
