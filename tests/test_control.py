"""Check control.py against a fake Uno. Needs no hardware or pyserial."""
import contextlib
import io
import itertools
import pathlib
import sys
import threading
import time
import types
import unittest
from unittest import mock

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent))
sys.modules["serial"] = types.ModuleType("serial")
import control  # noqa: E402

pause = threading.Event().wait  # Real delay, as time.sleep is patched


class FakeUno:
    """Accept two nonzero speeds, then return ERR until it receives 0."""

    def __init__(self, silent=False):
        self.sent = []
        self.silent = silent
        self.accepted = 0
        self.expired = False

    def __enter__(self):
        return self

    def __exit__(self, *args):
        pass

    def reset_input_buffer(self):
        pass

    def flush(self):
        pass

    def write(self, data):
        speed = int(data)
        self.sent.append(speed)
        self.reply = b"OK\r\n"
        if not speed:
            self.accepted = 0
            self.expired = False
        elif self.silent:
            self.reply = b""
        elif self.accepted == 2:
            self.expired = True
            self.reply = b"ERR\r\n"
        else:
            self.accepted += 1

    def readline(self):
        return self.reply


def run(uno, script):
    """Run main() with the real input thread. script yields typed lines."""
    output = io.StringIO()
    lines = script(output)
    errors = []

    def fake_input():
        try:
            return next(lines, "q")
        except AssertionError as exc:
            errors.append(exc)
            return "q"

    with mock.patch.object(control.serial, "Serial", lambda *a, **k: uno, create=True), \
            mock.patch.object(control.time, "sleep"), \
            mock.patch("builtins.input", fake_input), \
            mock.patch.object(sys, "argv", ["control.py", "port"]), \
            contextlib.redirect_stdout(output):
        try:
            control.main()
            error = None
        except SystemExit as exc:
            error = str(exc)
    if errors:
        raise errors[0]
    return output.getvalue(), error


def wait_for(condition):
    deadline = time.monotonic() + 5
    while not condition():
        assert time.monotonic() < deadline, "timed out"
        pause(0.005)


class ControlTest(unittest.TestCase):
    def test_limit_stays_latched_until_reset(self):
        uno = FakeUno()

        def script(output):
            yield "300"
            wait_for(lambda: uno.expired)
            yield "30"  # Queued around the time of the notice
            wait_for(lambda: "Type reset" in output.getvalue())
            pause(0.3)
            # Read before the notice but delivered late, then stops and typos.
            for line in ("45", "0", "", "999", "abc"):
                yield line
            wait_for(lambda: output.getvalue().count("Ignored") == 6)
            pause(0.6)  # Longer than two refresh intervals
            assert uno.sent == [0, 300, 300, 300], uno.sent
            assert uno.expired
            yield "reset"
            wait_for(lambda: "Enter a new RPM" in output.getvalue())
            pause(0.6)
            assert uno.sent[:5] == [0, 300, 300, 300, 0], uno.sent
            assert not any(uno.sent[4:]), uno.sent
            yield "15"
            wait_for(lambda: 15 in uno.sent)

        output, error = run(uno, script)
        self.assertIsNone(error)
        self.assertEqual([k for k, _ in itertools.groupby(uno.sent)], [0, 300, 0, 15, 0])
        self.assertEqual(output.count("15-minute run limit"), 1)

    def test_quit_at_limit_leaves_uno_latched(self):
        uno = FakeUno()

        def script(output):
            yield "300"
            wait_for(lambda: "Type reset" in output.getvalue())
            yield "45"
            yield "q"

        _, error = run(uno, script)
        self.assertIsNone(error)
        self.assertEqual(uno.sent, [0, 300, 300, 300])
        self.assertTrue(uno.expired)

    def test_quit_while_running_stops_motor(self):
        uno = FakeUno()
        _, error = run(uno, lambda output: iter(["300", "q"]))
        self.assertIsNone(error)
        self.assertEqual(uno.sent, [0, 300, 0])

    def test_missing_reply_stops_and_exits(self):
        uno = FakeUno(silent=True)
        _, error = run(uno, lambda output: iter(["300"]))
        self.assertEqual(uno.sent, [0, 300, 0])
        self.assertIn("No OK from Uno", error)


if __name__ == "__main__":
    unittest.main()
