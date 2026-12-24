# USB speed control for a 17HS08-1004S

Control an Arduino Uno R3 and L298N from a laptop. Type **15** for 15 RPM, **-15** to reverse or **0** to release the motor. Keep the terminal open.

## 1. Wire with all power disconnected

Use a common L298N module with flyback diodes, heatsink and removable regulator jumper. **Remove all three jumpers** (5V-EN, ENA, ENB). Verify the module accepts external 5 V logic with 5V-EN removed. Wire D7 to the ENA signal pin and D6 to the ENB signal pin. **Never connect D6 or D7 to the 5 V pins beside ENA and ENB**. Check the pin markings or use a meter.

**Changing from the earlier wiring:** remove the ENA-ENB tie and its shared 10 kΩ pull-down. Upload this firmware before applying motor power, because the earlier version leaves D6 undriven.

### USB and logic

```mermaid
flowchart LR
    PC[Laptop] -->|USB data cable| U[Uno R3]
    U -->|5V| L[L298N logic 5V]
    U ---|GND| G[Common GND]
    U -->|D7| EA[ENA signal pin]
    U -->|D6| EB[ENB signal pin]
    U -->|D8| A[IN1]
    U -->|D9| B[IN2]
    U -->|D10| C[IN3]
    U -->|D11| D[IN4]
```

> **Supervised bench use only.** This wiring has no enable pull-downs. ENA and ENB float whenever the Uno is unpowered, in reset or in its bootloader, including each time a program opens the USB port. A floating enable can energize a coil and **move the motor unexpectedly**. Firmware cannot prevent this.
>
> - Turn motor power on only after the `control.py` prompt appears.
> - Turn motor power off before resetting, uploading, reconnecting USB or reopening the port.
>
> For reset safety, fit two separate pull-downs: 10 kΩ from ENA to GND and 10 kΩ from ENB to GND. Do not tie the enables together. Keep the same power sequence.

### Motor and external power

```mermaid
flowchart LR
    S[Regulated 5 V DC / 2 A] -->|positive| V[L298N VS marked +12V]
    S ---|negative| G[L298N GND and Uno GND]
    A[OUT1] --- R1[2.2 Ω / 5 W] --- B[Black A+]
    C[OUT2] --- D[Green A-]
    E[OUT3] --- R2[2.2 Ω / 5 W] --- F[Red B+]
    H[OUT4] --- I[Blue B-]
```

- **Use 5 V on VS even if labeled +12V.** Keep motor power separate from Uno 5V. Connect all grounds. Never connect or disconnect motor wires under power.
- The [motor](https://www.omc-stepperonline.com/download/17HS08-1004S.pdf) is rated 1 A per phase, 3.7 Ω nominal. Check each disconnected pair with a meter if colors differ.
- The [L298N](https://www.st.com/resource/en/datasheet/l298.pdf) has no built-in winding current regulation. Include both series resistors (±5% or better). At 5 V nominal, even ignoring bridge losses, 5 / (3.7 + 2.2) ≈ 0.85 A per phase at rest. Expect reduced torque. Keep hot resistors and heatsink clear of wiring.

## 2. Upload once

Turn motor power off and leave it off. Connect USB. In [Arduino IDE](https://www.arduino.cc/en/software/), open **StepperUSB/StepperUSB.ino**, select **Arduino Uno** and its port, then **Upload**. Close Serial Monitor.

## 3. Run from the laptop

On Ubuntu, run from the repository directory. Substitute the port shown in the IDE.

```sh
sudo apt install python3-serial
python3 control.py /dev/ttyACM0
```

On Windows use `py -m pip install pyserial` then `py control.py COM3`. For Ubuntu permission errors run `sudo usermod -aG dialout "$USER"` and log out and back in.

Secure the unloaded motor and keep motor power off while starting the script, because opening the port resets the Uno. Switch on the external supply only when the `Enter RPM` prompt appears. Press Enter after each command.

| Input | Result |
| --- | --- |
| 15 | Start slowly, nominally clockwise viewed from shaft end |
| 45 | Ramp to 45 RPM |
| -15 | Ramp through zero and reverse |
| 0 or blank line | Immediately release both coils and reset the 15-minute limit |
| reset | Needed after the Uno rejects a speed, such as at the 15-minute limit. Stops the motor and allows a new speed |
| q | Stop and exit |

Range is **−360 to +360 whole RPM**, ramped at 100 RPM/s, so 300 RPM takes about 3 seconds. This is the command limit, not a guaranteed speed. Attainable speed depends on the load, supply, driver and motor, and torque falls as speed rises. Speed is commanded, with no encoder feedback, so a stalled motor is not detected. Increase speed gradually. If it buzzes or stalls, stop and check coil pairs, then try a lower speed. If direction is reversed, swap black and green with power off. Stop and turn motor power off before unplugging USB or restarting the script. Released motors have no powered holding torque.

### 15-minute run limit

The Uno releases both coils 15 minutes after the first nonzero command, including ramp time. Refreshes, speed changes and reversals do not extend this. The motor then stays off until the Uno receives a valid `0`.

At the limit `control.py` explains the stop and sends nothing more. Check the motor and driver temperature, type `reset`, then enter a new RPM to start another run. Until you type `reset`, it ignores everything except `q`, including `0`, blank lines and speeds typed before the message.

To start a fresh 15 minutes before the limit, enter `0` and then the new speed. There is no enforced cooling time, and resetting the Uno also clears the limit, so this does not replace watching the temperature.

## Automation and builds

USB serial uses 115200 baud, 8N1. Opening the port resets the Uno, so keep motor power off until it sends `READY`. Send signed decimal RPM followed by LF or CRLF every 250 ms. Expect `OK`. Invalid lines return `ERR` and release the coils. After 1.5 seconds without a valid command the Uno releases both coils. A single Serial Monitor command therefore runs only briefly. At the 15-minute limit the Uno sends nothing by itself, but answers every nonzero command with `ERR` until it receives a valid `0`. Invalid lines and the 1.5-second timeout stop the motor without resetting the 15 minutes. Do not send `0` and restart automatically after `ERR`.

[GitHub Actions](https://github.com/mbush91/arduino-usb-stepper-control/actions/workflows/build.yml) tests and compiles every push and pull request. Download **uno-usb-stepper** from a successful run. To flash the extracted binary with [Arduino CLI](https://arduino.github.io/arduino-cli/), install the AVR core and run from the extracted directory:

```sh
arduino-cli core install arduino:avr
arduino-cli upload -b arduino:avr:uno -p /dev/ttyACM0 --input-file build/StepperUSB.ino.hex
```
