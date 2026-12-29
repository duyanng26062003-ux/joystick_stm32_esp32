#pragma once
#include <Arduino.h>

struct ControlState {
  int roll = 0;
  int pitch = 0;
  int yaw = 0;
  int throttle = 0;
  int sw1 = 1;
  int sw2 = 1;
  bool valid = false;
};
