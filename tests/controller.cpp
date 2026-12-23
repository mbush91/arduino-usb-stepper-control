#include <cassert>
#include <cstdint>
#include <cstdlib>
#include <string>
using byte = uint8_t;
enum {LOW, HIGH, OUTPUT};
#define F(x) x
int pins[14];
uint32_t clockMs;
uint32_t millis() { return clockMs; }
uint32_t micros() { return clockMs * 1000; }
void pinMode(byte, int) {}
void digitalWrite(byte pin, int level) { pins[pin] = level; }
struct {
  std::string data, reply;
  void begin(int) {}
  bool available() { return !data.empty(); }
  char read() { char c = data.front(); data.erase(0,1); return c; }
  void println(const char *s) { reply = s; }
} Serial;
#include "../StepperUSB/StepperUSB.ino"

void input(std::string s) {
  Serial.data = s + "\n";
  while (Serial.available()) loop();
}
void tick(int ms) {
  while (ms--) { ++clockMs; loop(); }
}
int pattern() {
  return pins[8] + 2*pins[9] + 4*pins[10] + 8*pins[11];
}
int main() {
  setup();
  assert(!pins[7]);
  input("+60\r");
  tick(600);
  assert(rpm == 60 && pins[7]);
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
  assert(!pins[7] && target == 0);
  for (auto bad : {"121", "-121", "9x", "", "-", "0000001"}) {
    input("120");
    tick(100);
    assert(pins[7]);
    input(bad);
    assert(!pins[7] && Serial.reply == "ERR");
  }
  input("-120");
  tick(500);
  input("0");
  assert(!pins[7] && Serial.reply == "OK");
}
