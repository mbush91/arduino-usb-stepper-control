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
            if not -120 <= speed <= 120:
                raise ValueError
        except ValueError:
            print("Invalid speed. Stopping.")
            speed = 0
        commands.put(speed)


def send(port, speed):
    port.write(f"{speed}\n".encode("ascii"))
    if port.readline().strip() != b"OK":
        raise SystemExit("No OK from Uno. Check firmware and USB connection.")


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
            print("Enter RPM (-120 to 120), Enter to stop, q to quit.")
            threading.Thread(target=read_commands, args=(commands,), daemon=True).start()
            while True:
                try:
                    speed = commands.get(timeout=0.25)
                    if speed is None:
                        break
                    print(f"Target {speed} RPM")
                except queue.Empty:
                    pass  # Refresh the watchdog while waiting for keyboard input.
                send(port, speed)
        except KeyboardInterrupt:
            pass
        finally:
            port.write(b"0\n")
            port.flush()


if __name__ == "__main__":
    main()
