#include <cassert>
#include <cstdint>
#include <cstdlib>
#include <string>
using byte = uint8_t;
enum {LOW, HIGH, OUTPUT};
#define F(x) x
const int unset = -1;
int pins[14];
int modes[14];
uint32_t clockMs;
uint32_t millis() { return clockMs; }
uint32_t micros() { return clockMs * 1000; }
void pinMode(byte pin, int mode) {
  // Each enable must be driven LOW before it becomes an output.
  if (pin == 6 || pin == 7) assert(pins[pin] == LOW);
  modes[pin] = mode;
}
void digitalWrite(byte pin, int level) { pins[pin] = level; }
struct {
  std::string data, reply;
  void begin(int) {}
  bool available() { return !data.empty(); }
  char read() { char c = data.front(); data.erase(0,1); return c; }
  void println(const char *s) { reply = s; }
} Serial;
#include "../StepperUSB/StepperUSB.ino"

bool enabled() { return pins[7] == HIGH && pins[6] == HIGH; }
bool crossedZero;
bool released() { return pins[7] == LOW && pins[6] == LOW; }
void step() {
  loop();
  assert(enabled() || released());  // Never only one bridge
  if (target && !rpm && enabled()) crossedZero = true;
}
void input(std::string s) {
  Serial.data = s + "\n";
  while (Serial.available()) step();
}
void tick(int ms) {
  while (ms--) { ++clockMs; step(); }
}
int pattern() {
  return pins[8] + 2*pins[9] + 4*pins[10] + 8*pins[11];
}
// Refresh 300 RPM every 250 ms, as control.py does, while ramping from rest.
void rampTo300() {
  for (int i = 1; i <= 12; ++i) {
    input("300");
    tick(250);
    if (i % 4 == 0) assert(rpm == 25 * i && enabled());
  }
}
void send(const char *s, const char *reply) {
  Serial.reply.clear();
  input(s);
  assert(Serial.reply == reply);
}
// Refresh every 250 ms, changing speed and direction every 5 s, and check the
// motor runs until exactly 15 minutes after start.
void runToLimit(uint32_t start) {
  const char *speeds[] = {"300", "-300", "45", "-15"};
  uint32_t left;
  crossedZero = false;
  while ((left = 900000 - (clockMs - start)) > 250) {
    send(speeds[(clockMs - start) / 5000 % 4], "OK");
    tick(250);
    assert(enabled());
  }
  send("300", "OK");
  Serial.reply.clear();
  tick(left - 1);
  assert(clockMs - start == 899999 && enabled() && target && crossedZero);
  tick(1);
  assert(released() && !target && !rpm);
  assert(Serial.reply.empty());  // No unsolicited output
}
void testRunLimit() {
  send("0", "OK");
  send("300", "OK");
  uint32_t start = clockMs;
  runToLimit(start);
  // Continued, invalid and missing commands all leave the motor latched off.
  for (int i = 0; i < 40; ++i) {
    send(i % 2 ? "300" : "-15", "ERR");
    tick(250);
    assert(released());
  }
  for (auto bad : {"9x", "", "361", "0x"}) {
    send(bad, "ERR");
    send("300", "ERR");
  }
  tick(2000);
  send("300", "ERR");
  clockMs = start + 1;  // One full millis() rollover later
  send("300", "ERR");
  assert(released());

  // Zero rearms without starting. Then a stop mid-run gives a full new run.
  send("0", "OK");
  tick(1000);
  assert(released());
  send("300", "OK");
  tick(1000);
  assert(enabled());
  send("0", "OK");
  assert(released());
  tick(5000);
  send("-300", "OK");
  runToLimit(clockMs);

  // An invalid line or watchdog stop does not restart the 15 minutes.
  send("0", "OK");
  send("300", "OK");
  start = clockMs;
  tick(100);
  send("9x", "ERR");
  assert(released());
  send("300", "OK");
  tick(1500);
  assert(released());
  send("300", "OK");
  runToLimit(start);

  // The limit also passes while stopped by the watchdog.
  send("0", "OK");
  send("300", "OK");
  tick(900000);
  send("300", "ERR");

  // millis() rolls over halfway through the run.
  send("0", "OK");
  clockMs = UINT32_MAX - 450000;
  send("300", "OK");
  start = clockMs;
  runToLimit(start);
  assert(clockMs < start);
  send("300", "ERR");
  send("0", "OK");
  send("300", "OK");
}
int main() {
  for (int &pin : pins) pin = unset;
  for (int &mode : modes) mode = unset;
  setup();
  assert(released());
  for (int pin = 0; pin < 14; ++pin)
    assert(modes[pin] == (pin >= 6 && pin <= 11 ? OUTPUT : unset));
  input("+60\r");
  tick(600);
  assert(rpm == 60 && enabled());
  int p = phase;
  tick(5);
  assert(phase == (p+1)%4 && pattern() == patterns[phase]);
  input("-60");
  tick(600);
  assert(rpm == 0);
  tick(600);
  assert(rpm == -60);
  p = phase;
  tick(5);
  assert(phase == (p+3)%4 && pattern() == patterns[phase]);
  tick(295);
  assert(released() && target == 0);
  for (auto bad : {"361", "-361", "9x", "", "-", "0000001"}) {
    input("120");
    tick(100);
    assert(enabled());
    input(bad);
    assert(released() && Serial.reply == "ERR");
  }
  input("-120");
  tick(500);
  assert(enabled());
  input("0");
  assert(released() && Serial.reply == "OK");
  input("360");
  assert(target == 360 && Serial.reply == "OK");
  input("-360\r");
  assert(target == -360 && Serial.reply == "OK");
  input("0");
  rampTo300();
  p = phase;
  tick(1);  // 300 RPM is one step per millisecond
  assert(phase == (p+1)%4 && pattern() == patterns[phase]);
  input("0");
  assert(released() && rpm == 0 && Serial.reply == "OK");
  rampTo300();
  input("300");
  tick(1499);
  assert(rpm == 300 && enabled());
  tick(1);
  assert(released() && rpm == 0 && target == 0);
  testRunLimit();
}
