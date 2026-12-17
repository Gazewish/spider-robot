#pragma once
#include <cstdint>

class Servo {
public:
  int pin = -1;
  int lastAngle = -1;
  bool attached = false;
  int writeCount = 0;

  void attach(int p) {
    pin = p;
    attached = true;
  }
  void write(int angle) {
    lastAngle = angle;
    writeCount++;
  }
};
