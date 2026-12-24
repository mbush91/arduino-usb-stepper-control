"""Interactive USB stepper controller. One signed RPM per line."""
import argparse
import queue
import threading
import time

import serial

RESET = "reset"


def read_commands(commands):
    while True:
        try:
            line = input().strip()
        except EOFError:
            line = "q"
        if line.lower() == "q":
            commands.put(None)
            return
        if line.lower() == RESET:
            commands.put(RESET)
            continue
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


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("port", help="e.g. /dev/ttyACM0 or COM3")
    args = parser.parse_args()
    commands = queue.Queue()
    with serial.Serial(args.port, 115200, timeout=0.5, write_timeout=0.5) as port:
        time.sleep(2)  # Uno resets when the serial port opens.
        port.reset_input_buffer()
        speed = 0
        locked = False  # Set by ERR. Send nothing until the user types reset.
        try:
            send(port, speed)
            print("Enter RPM (-360 to 360), Enter to stop, q to quit.")
            threading.Thread(target=read_commands, args=(commands,), daemon=True).start()
            while True:
                try:
                    command = commands.get(timeout=0.25)
                except queue.Empty:
                    if locked:
                        continue
                    command = speed  # Refresh the watchdog.
                else:
                    if command is None:
                        break
                    if command == RESET:
                        speed = 0
                        send(port, speed)
                        locked = False
                        print("Motor stopped. Enter a new RPM to start.")
                        continue
                    if locked:
                        print(f"Ignored {command}. Type reset first, or q to quit.")
                        continue
                    print(f"Target {command} RPM")
                speed = command
                if not send(port, speed):
                    locked = True
                    print(
                        f"Uno rejected {speed} RPM and released the motor. It has "
                        "probably reached the 15-minute run limit.\n"
                        "Check the motor and driver are not too hot. Type reset, "
                        "then a new RPM, to start again, or q to quit."
                    )
        except KeyboardInterrupt:
            pass
        finally:
            if not locked:  # A rejected speed has already released the motor.
                port.write(b"0\n")
                port.flush()


if __name__ == "__main__":
    main()
