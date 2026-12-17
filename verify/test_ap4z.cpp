#include <cassert>
#include <cstdio>
#include "ESP8266WiFi.h"
#include "Servo.h"

unsigned long g_mock_millis = 0;
MockSerial Serial;
MockWiFi WiFi;

// Include the actual sketch directly!
#include "../ap4z/ap4z.ino"

static void stepTime(unsigned long totalMs, unsigned long tickMs = 5) {
  unsigned long end = g_mock_millis + totalMs;
  while (g_mock_millis < end) {
    loop();
    g_mock_millis += tickMs;
  }
  loop();
}

int main() {
  // 1. Setup initializes all 8 servos to standby pose (servoPrg01)
  setup();
  const int standby[8] = {70, 90, 90, 110, 110, 90, 90, 70};
  const int expectedPins[8] = {5, 4, 0, 2, 14, 12, 13, 15};
  for (int i = 0; i < 8; i++) {
    assert(servo[i].attached);
    assert(servo[i].pin == expectedPins[i]);
    assert(servo[i].lastAngle == standby[i]);
    assert(motion.currentPos[i] == standby[i]);
  }
  printf("[PASS] 1. Setup pins and initial standby angles\n");

  // 2. Voice command 'j' (躺/趴下) without '\n': responds immediately and HOLDS pose!
  Serial.feed("j");
  loop(); // 0ms delay!
  assert(motion.running);
  assert(motion.action->cmd == 'j');
  // Mid-way through 200ms step -> smooth interpolation should be between 70 and 110 for servo[0]
  g_mock_millis += 100;
  loop();
  assert(servo[0].lastAngle > 70 && servo[0].lastAngle < 110);
  // After 250ms, should reach final lying pose and STOP running (HOLD pose, NOT snap back to standby!)
  stepTime(150);
  assert(!motion.running);
  const int liePose[8] = {110, 90, 90, 70, 70, 90, 90, 110};
  for (int i = 0; i < 8; i++) {
    assert(servo[i].lastAngle == liePose[i]);
  }
  // Wait 2 more seconds: MUST STILL HOLD lying pose
  stepTime(2000);
  for (int i = 0; i < 8; i++) {
    assert(servo[i].lastAngle == liePose[i]);
  }
  printf("[PASS] 2. Static pose ('j' lie) responds with 0ms delay, interpolates smoothly, and HOLDS pose\n");

  // 3. Static pose 'p' (零位) holds zero pose for calibration
  Serial.feed("p");
  stepTime(400);
  assert(!motion.running);
  const int zeroPose[8] = {135, 45, 135, 45, 45, 135, 45, 135};
  for (int i = 0; i < 8; i++) {
    assert(servo[i].lastAngle == zeroPose[i]);
  }
  printf("[PASS] 3. Zero calibration pose ('p') holds pose\n");

  // 4. Cyclic action 'b' (前进) runs 5 repeats and then smoothly returns to standby
  Serial.feed("b");
  loop();
  assert(motion.running && motion.action->cmd == 'b');
  // 11 steps * 30ms * 5 repeats = 1650ms + 300ms return to standby
  stepTime(2500);
  assert(!motion.running);
  for (int i = 0; i < 8; i++) {
    assert(servo[i].lastAngle == standby[i]);
  }
  printf("[PASS] 4. Cyclic action ('b' forward) runs 5 repeats and smoothly returns to standby\n");

  // 5. Mid-action interruption! Start 'i' (push-up ~7.2s), shout 'g' (停下) after 200ms
  Serial.feed("i");
  stepTime(200);
  assert(motion.running && motion.action->cmd == 'i');
  Serial.feed("g");
  loop(); // Immediately switches to standby!
  assert(motion.action->cmd == 'g');
  stepTime(400);
  assert(!motion.running);
  for (int i = 0; i < 8; i++) {
    assert(servo[i].lastAngle == standby[i]);
  }
  printf("[PASS] 5. Mid-action interruption ('i' -> 'g' stop) works immediately\n");

  // 6. WiFi connected IDLE does NOT block Serial voice commands!
  MockClientState wifiCli;
  wifiCli.connected = true;
  server.pending.push(&wifiCli);
  loop();
  assert(activeClient.connected());
  Serial.feed("l"); // 睡觉 via voice while WiFi client is connected!
  stepTime(300);
  assert(!motion.running);
  const int sleepPose[8] = {30, 45, 135, 150, 150, 135, 45, 30};
  for (int i = 0; i < 8; i++) {
    assert(servo[i].lastAngle == sleepPose[i]);
  }
  printf("[PASS] 6. Connected WiFi client does not block Serial voice control\n");

  // 7. Fragmented TCP single-servo command 's' + "0" + "4" + "5" across multiple loop() ticks
  wifiCli.rx.push('s');
  loop();
  g_mock_millis += 20;
  wifiCli.rx.push('0');
  loop();
  g_mock_millis += 20;
  wifiCli.rx.push('4');
  wifiCli.rx.push('5');
  loop();
  assert(servo[0].lastAngle == 45);
  assert(motion.currentPos[0] == 45);
  printf("[PASS] 7. Fragmented TCP single-servo command 's045' parsed cleanly\n");

  // 8. Out-of-range single-servo command 't999' clamped safely to 180; malformed 'u' + 'g' aborts and runs 'g'
  wifiCli.rx.push('t'); wifiCli.rx.push('9'); wifiCli.rx.push('9'); wifiCli.rx.push('9');
  loop();
  assert(servo[1].lastAngle == 180);
  wifiCli.rx.push('u'); wifiCli.rx.push('g');
  loop();
  assert(pendingServoIdx == -1);
  assert(motion.action->cmd == 'g');
  stepTime(400);
  for (int i = 0; i < 8; i++) {
    assert(servo[i].lastAngle == standby[i]);
  }
  printf("[PASS] 8. Single-servo clamping & malformed recovery verified\n");

  // 9. Short-lived WiFi client (sends 'p' and disconnects before loop()) still processed
  wifiCli.connected = false;
  loop();
  MockClientState quickCli;
  quickCli.connected = false; // already closed after sending 1 byte
  quickCli.rx.push('p');
  server.pending.push(&quickCli);
  stepTime(400);
  for (int i = 0; i < 8; i++) {
    assert(servo[i].lastAngle == zeroPose[i]);
  }
  printf("[PASS] 9. Short-lived WiFi packet drained even after disconnect\n");

  printf("ALL 9 VERIFICATION TESTS PASSED!\n");
  return 0;
}
