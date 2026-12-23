// Desk buddy for the two-USB 2.8" Cheap Yellow Display (ESP32-2432S028).
// The speaker and motion sensor are optional: without them the buddy just works silently and stays put.
#include <Arduino.h>
#include <Wire.h>
#define LGFX_ESP32_2432S028    // finds out by itself which screen chip the board has
#include <LGFX_AUTODETECT.hpp>
#include <LovyanGFX.hpp>
#include "buddy.h"
#include "config.h"
#include "motion.h"
#include "net.h"

static const int SPEAKER = 26, SENSOR_SDA = 27, SENSOR_SCL = 22;
static const int RGB_LED[] = {4, 16, 17};
static const int STRIP = 60;

static LGFX lcd;
static LGFX_Sprite strip(&lcd);
static buddy::Buddy pal;
static buddy::MotionDetector motion;

// --- sounds: {pitch in Hz (0 = pause), milliseconds}, ending with {0, 0} ---
struct Beep { uint16_t hz, ms; };
static const Beep CHIRP[] = {{1200, 50}, {1700, 70}, {0, 0}};
static const Beep SWEET[] = {{880, 80}, {1175, 80}, {1568, 140}, {0, 0}};
static const Beep LAUGH[] = {{1300, 50}, {1600, 50}, {1300, 50}, {1600, 50}, {1900, 80}, {0, 0}};
static const Beep WOBBLE[] = {{900, 90}, {700, 90}, {850, 90}, {600, 90}, {450, 160}, {0, 0}};
static const Beep MAIL[] = {{1047, 90}, {0, 40}, {1568, 160}, {0, 0}};
static const Beep CHIME[] = {{784, 150}, {988, 150}, {1175, 150}, {1568, 350}, {0, 0}};
static const Beep YAWN[] = {{700, 120}, {560, 160}, {420, 240}, {0, 0}};
static const Beep* const TUNES[] = {nullptr, CHIRP, SWEET, LAUGH, WOBBLE, MAIL, CHIME, YAWN};
static const Beep* beep = nullptr;
static uint32_t beepEnd = 0;

static void startBeep() {
  if (beep && !beep->ms) beep = nullptr;
  if (beep && beep->hz) {
    ledcSetup(0, beep->hz, 10);
    ledcWrite(0, 90);          // a small duty keeps it gentle; 512 is loudest
  } else {
    ledcWrite(0, 0);
  }
  if (beep) beepEnd = millis() + beep->ms;
}

static void playSounds() {
  buddy::Sound s = pal.takeSound();
  if (s != buddy::SILENT && net::soundOn) { beep = TUNES[s]; startBeep(); }
  else if (beep && (int32_t)(millis() - beepEnd) >= 0) { beep++; startBeep(); }
}

// --- optional GY-521 / MPU6050 motion sensor on the CN1 plug ---
static bool hasSensor = false;
static void startSensor() {
  Wire.begin(SENSOR_SDA, SENSOR_SCL, 100000);
  Wire.setTimeOut(20);
  Wire.beginTransmission(0x68);
  Wire.write(0x6B); Wire.write(0);         // wake it up
  hasSensor = Wire.endTransmission() == 0;
  if (!hasSensor) return;
  Wire.beginTransmission(0x68);
  Wire.write(0x1C); Wire.write(0x08);      // +-4 g
  Wire.endTransmission();
}
static void readSensor(uint32_t now) {
  if (!hasSensor) return;
  Wire.beginTransmission(0x68);
  Wire.write(0x3B);
  if (Wire.endTransmission(false) != 0 || Wire.requestFrom(0x68, 6) != 6) return;
  float a[3];
  for (float& v : a) { int hi = Wire.read(), lo = Wire.read(); v = (int16_t)(hi << 8 | lo) / 8192.0f; }
  if (a[0] == 0 && a[1] == 0 && a[2] == 0) return;   // not awake yet
  pal.moved(motion.feed(a[0], a[1], a[2], now), now);
}

void setup() {
  Serial.begin(115200);
  for (int p : RGB_LED) { pinMode(p, OUTPUT); digitalWrite(p, HIGH); }   // HIGH is off
  bool found = lcd.init();
  Serial.printf("Screen: %s\n", found ? "found" : "NOT found");
  lcd.setRotation(SCREEN_ROTATION);
  lcd.setBrightness(BRIGHT_AWAKE);
  strip.setColorDepth(16);
  if (!strip.createSprite(buddy::W, STRIP)) Serial.println("Not enough memory for drawing");
  ledcSetup(0, 1000, 10);
  ledcAttachPin(SPEAKER, 0);
  ledcWrite(0, 0);
  startSensor();
  Serial.printf("Motion sensor: %s\n", hasSensor ? "found" : "none");
  net::begin();
  net::sync(pal, millis());    // the name, before saying hello
  pal.begin(millis());
}

void loop() {
  static float light = BRIGHT_AWAKE;
  static int shown = -1;
  uint32_t now = millis();
  net::sync(pal, now);
  int32_t x = 0, y = 0;
  bool down = lcd.getTouch(&x, &y);
  readSensor(now);
  pal.update(now, down, x, y);
  playSounds();

  light += ((pal.asleep() ? BRIGHT_ASLEEP : BRIGHT_AWAKE) - light) * 0.08f;
  if ((int)light != shown) { shown = (int)light; lcd.setBrightness(shown); }

  for (int oy = 0; oy < buddy::H; oy += STRIP) {
    pal.draw(strip, oy, now);
    strip.pushSprite(0, oy);
  }
  uint32_t used = millis() - now;
  delay(used < 33 ? 33 - used : 1);
}
