#pragma once
// Turns accelerometer readings (in g) into "lifted" and "shaken".
#include "buddy.h"

namespace buddy {

class MotionDetector {
 public:
  Motion feed(float x, float y, float z, uint32_t now) {
    if (!started) { rx = x; ry = y; rz = z; started = true; }
    float size = sqrtf(x * x + y * y + z * z);
    float rest = sqrtf(rx * rx + ry * ry + rz * rz);
    Motion found = STILL;

    if (fabsf(size - 1) > 0.7f) {              // a jolt; a shake is several close together
      if (now - lastJolt > 400) jolts = 0;
      lastJolt = now;
      if (++jolts == 6) found = SHAKEN;
    }
    // Tilted about 20 degrees or more from how it was resting, for a few readings in a row.
    float c = size > 0.1f && rest > 0.1f ? (x * rx + y * ry + z * rz) / (size * rest) : 1;
    tilted = (c < 0.94f && fabsf(size - 1) < 0.4f) ? tilted + 1 : 0;
    if (tilted == 5) found = LIFTED;

    rx += (x - rx) * 0.02f;                    // slowly learn the new resting position
    ry += (y - ry) * 0.02f;
    rz += (z - rz) * 0.02f;

    if (found == STILL || now - lastEvent < 2500) return STILL;
    lastEvent = now;
    return found;
  }

 private:
  bool started = false;
  float rx = 0, ry = 0, rz = 1;
  int jolts = 0, tilted = 0;
  uint32_t lastJolt = 0, lastEvent = 0x80000000u;
};

}  // namespace buddy
