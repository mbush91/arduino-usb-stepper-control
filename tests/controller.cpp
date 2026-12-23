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
bool released() { return pins[7] == LOW && pins[6] == LOW; }
void step() {
  loop();
  assert(enabled() || released());  // Never only one bridge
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
}
