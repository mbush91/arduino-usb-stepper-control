// Uno R3, dual L298N bridge, 200 full steps per revolution.
const byte enablePins[] = {7, 6};  // ENA, ENB. Always switched together
const byte inputs[] = {8, 9, 10, 11};
const byte patterns[] = {0x5, 0x6, 0xA, 0x9};  // Bit 0 is IN1
const int maxRpm = 360;
const uint32_t timeoutMs = 1500;
const uint32_t maxRunMs = 900000;  // 15 minutes, including ramps
int target = 0, rpm = 0;
byte phase = 0;
uint32_t lastCommand, lastRamp, lastStep, runStart;
bool runTiming = false, runExpired = false;  // Only a valid 0 clears these

void setEnables(byte level) {
  for (byte pin : enablePins) digitalWrite(pin, level);
}

void releaseMotor() {
  setEnables(LOW);
  rpm = target = 0;
}

// Latch, so the result stays correct when millis() rolls over.
void enforceRunLimit() {
  if (!runTiming || runExpired || millis() - runStart < maxRunMs) return;
  runExpired = true;
  releaseMotor();
}

void setup() {
  setEnables(LOW);  // Before OUTPUT, so neither enable pulses HIGH
  for (byte pin : enablePins) pinMode(pin, OUTPUT);
  for (byte pin : inputs) pinMode(pin, OUTPUT);
  Serial.begin(115200);
  Serial.println(F("READY"));
}

// Accept only a signed integer. Any rejected line releases the motor.
bool command(const char *s) {
  int sign = 1;
  if (*s == '-' || *s == '+') {
    if (*s++ == '-') sign = -1;
  }
  if (!*s) return false;
  int value = 0;
  while (*s) {
    if (*s < '0' || *s > '9') return false;
    value = value * 10 + (*s++ - '0');
    if (value > maxRpm) return false;
  }
  if (value && runExpired) return false;
  lastCommand = millis();
  target = sign * value;
  if (!target) {
    releaseMotor();
    runTiming = runExpired = false;
  } else if (!runTiming) {
    runTiming = true;
    runStart = lastCommand;
  }
  return true;
}

void receiveLine() {
  static char line[6];
  static byte used = 0;
  static bool invalid = false;
  char c = Serial.read();
  if (c == '\n') {
    if (used && line[used - 1] == '\r') --used;
    line[used] = 0;
    if (invalid || !command(line)) {
      releaseMotor();
      Serial.println(F("ERR"));
    } else {
      Serial.println(F("OK"));
    }
    used = 0;
    invalid = false;
  } else if (!c || used >= sizeof(line) - 1) {
    invalid = true;
  } else {
    line[used++] = c;
  }
}

void loop() {
  enforceRunLimit();
  if (Serial.available()) receiveLine();
  uint32_t now = millis();
  if (!target) return;
  if (now - lastCommand >= timeoutMs) {
    releaseMotor();
    return;
  }
  // Ramp at 100 RPM/s. Cross zero before reversing.
  if (now - lastRamp >= 10) {
    lastRamp = now;
    rpm += (target > rpm) - (target < rpm);
  }
  if (!rpm) return;
  uint32_t us = micros();
  if (us - lastStep < 300000UL / abs(rpm)) return;
  lastStep = us;
  phase = (phase + (rpm > 0 ? 1 : 3)) & 3;
  for (byte i = 0; i < 4; ++i)
    digitalWrite(inputs[i], (patterns[phase] >> i) & 1);
  setEnables(HIGH);
}
