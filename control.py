"""Interactive USB stepper controller. One signed RPM per line."""
import argparse
import queue
import threading
import time

import serial


def read_commands(commands):
    while True:
        try:
            line = input().strip()
        except EOFError:
            line = "q"
        if line.lower() == "q":
            commands.put(None)
            return
        try:
            speed = int(line or "0")
            if not -360 <= speed <= 360:
                raise ValueError
        except ValueError:
            print("Invalid speed. Stopping.")
            speed = 0
        commands.put(speed)


def send(port, speed):
    """Return True if the Uno accepted the speed, False if it rejected it."""
    port.write(f"{speed}\n".encode("ascii"))
    reply = port.readline().strip()
    if reply == b"ERR" and speed:
        return False
    if reply != b"OK":
        raise SystemExit("No OK from Uno. Check firmware and USB connection.")
    return True


def recover(port, commands, speed):
    """Stop after a rejected speed. Return False if the user already quit."""
    send(port, 0)  # Also rearms the Uno after its run limit.
    # Drop input typed before the notice so it cannot restart the motor.
    while True:
        try:
            if commands.get_nowait() is None:
                return False
        except queue.Empty:
            break
    print(
        f"Uno rejected {speed} RPM and released the motor. It has probably "
        "reached the 15-minute run limit.\n"
        "It will stay stopped. Check the motor and driver are not too hot, "
        "then enter a new RPM to start again, or q to quit."
    )
    return True


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("port", help="e.g. /dev/ttyACM0 or COM3")
    args = parser.parse_args()
    commands = queue.Queue()
    with serial.Serial(args.port, 115200, timeout=0.5, write_timeout=0.5) as port:
        time.sleep(2)  # Uno resets when the serial port opens.
        port.reset_input_buffer()
        try:
            speed = 0
            send(port, speed)
            print("Enter RPM (-360 to 360), Enter to stop, q to quit.")
            threading.Thread(target=read_commands, args=(commands,), daemon=True).start()
            while True:
                try:
                    speed = commands.get(timeout=0.25)
                    if speed is None:
                        break
                    print(f"Target {speed} RPM")
                except queue.Empty:
                    pass  # Refresh the watchdog while waiting for keyboard input.
                if not send(port, speed):
                    if not recover(port, commands, speed):
                        break
                    speed = 0
        except KeyboardInterrupt:
            pass
        finally:
            port.write(b"0\n")
            port.flush()


if __name__ == "__main__":
    main()
