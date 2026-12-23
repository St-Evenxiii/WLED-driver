#pragma once
// The buddy itself: moods, pages, touch gestures and drawing.
// Knows nothing about the board or Wi-Fi, so sim/sim.cpp can run it on a computer.
#include <LovyanGFX.hpp>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

namespace buddy {

constexpr int W = 320, H = 240;

// Everything the buddy learns from the outside world.
struct World {
  enum Net { OFFLINE, SETUP, CONNECTING, ONLINE } net = OFFLINE;
  int minutes = -1;            // minutes after midnight, -1 if unknown
  char date[24] = "";
  bool use12h = true;
  bool hasWeather = false;
  int temp = 0;
  char unit = 'F';
  int weatherCode = 0;         // WMO code
  char address[40] = "";       // where the phone page lives
  char apName[24] = "", apPass[16] = "";
  char owner[24] = "";
  int sleepFrom = 0, sleepTo = 0;
};

enum Page { FACE, CLOCK, TIMER, PAGES };
enum Mood { CALM, HAPPY, LOVE, GIGGLE, DIZZY, CHEER };
enum Motion { STILL, LIFTED, SHAKEN };
enum Sound { SILENT, CHIRP, SWEET, LAUGH, WOBBLE, MAIL, CHIME, YAWN };

class Buddy {
 public:
  World world;
  bool wantSetup = false;      // set when the user asks for Wi-Fi setup
  bool wantSkipSetup = false;  // set when the user backs out of it

  void begin(uint32_t now) {
    nextBlink = now + 2500;
    nextLook = now + 1500;
    awakeSince = now;
    setMood(HAPPY, now, 3000);
    greetUntil = now + 4000;
    greeting = true;
    sound = CHIRP;
  }

  // The sound to start playing now, if any. Reading it clears it.
  Sound takeSound() { Sound s = sound; sound = SILENT; return s; }

  Page page() const { return page_; }
  Mood mood() const { return mood_; }
  bool asleep() const { return asleep_; }
  bool timerRunning() const { return running; }
  bool showingNote() const { return note[0] != 0; }

  // A note that arrives while the buddy sleeps waits, silently, until it wakes.
  void showNote(const char* text, uint32_t now) {
    snprintf(note, sizeof note, "%s", text);
    if (asleep_) return;
    awakeSince = now;
    sound = MAIL;
  }

  // From the optional motion sensor.
  void moved(Motion m, uint32_t now) {
    if (m == STILL || asleep_ || ringing || note[0] || world.net == World::SETUP) return;
    awakeSince = now;
    if (page_ != FACE) return;
    if (m == SHAKEN) { setMood(DIZZY, now, 2500); sound = WOBBLE; }
    else if (mood_ != DIZZY) { setMood(GIGGLE, now, 1800); sound = LAUGH; }
  }

  // Call once per frame.
  void update(uint32_t now, bool down, int x, int y) {
    touch(now, down, x, y);

    if (greeting && past(now, greetUntil)) greeting = false;
    if (mood_ != CALM && past(now, moodUntil)) mood_ = CALM;
    if (running && past(now, timerEnd)) {
      running = false;
      remaining = 0;
      ringing = true;
      chimes = 0;
      nextChime = now;
      page_ = FACE;
      wake(now);
    }
    if (ringing) {
      setMood(CHEER, now, 500);
      if (chimes < 5 && past(now, nextChime)) {   // then it waits quietly
        sound = CHIME;
        chimes++;
        nextChime = now + 3000;
      }
    }

    // Bedtime comes from the clock. A tap wakes the buddy for a few minutes.
    if (!asleep_ && inBed() && !running && !ringing && !note[0] &&
        world.net != World::SETUP && now - awakeSince > 5 * 60000UL)
      fallAsleep(false);
    if (asleep_ && !sleptByHand && !inBed()) wake(now);

    if (past(now, nextBlink)) {
      blinkAt = now;
      nextBlink = now + 2200 + rnd(3800);
    }
    if (holding) {             // eyes follow the finger
      lookX = (tx - W / 2) / 9.0f;
      lookY = (ty - H / 2) / 9.0f;
      nextLook = now + 1200;
    } else if (past(now, nextLook)) {
      lookX = (int)rnd(31) - 15;
      lookY = (int)rnd(17) - 8;
      nextLook = now + 1200 + rnd(3000);
    }
    eyeX += (lookX - eyeX) * 0.22f;
    eyeY += (lookY - eyeY) * 0.22f;
  }

  // Draws the picture shifted up by oy, so it can be drawn in strips.
  void draw(LovyanGFX& g, int oy, uint32_t now) {
    g_ = &g;
    oy_ = oy;
    if (world.net == World::SETUP) { g.fillScreen(CREAM()); drawSetup(); return; }
    g.fillScreen(asleep_ ? NIGHT() : BG());
    if (asleep_) { drawAsleep(now); return; }
    if (note[0]) { drawNote(now); return; }
    switch (page_) {
      case CLOCK: drawClock(); break;
      case TIMER: drawTimer(now); break;
      default:    drawFace(now);
    }
    for (int i = 0; i < PAGES; i++)
      dot(W / 2 + (i - 1) * 16, 229, i == page_ ? 4 : 3, i == page_ ? INK() : FAINT());
  }

 private:
  // --- colours ---
  static uint32_t rgb(int r, int g, int b) { return lgfx::color888(r, g, b); }
  static uint32_t BG() { return rgb(16, 38, 50); }
  static uint32_t NIGHT() { return rgb(5, 12, 18); }
  static uint32_t INK() { return rgb(255, 243, 220); }
  static uint32_t CREAM() { return rgb(255, 250, 240); }
  static uint32_t DIM() { return rgb(150, 172, 180); }
  static uint32_t FAINT() { return rgb(60, 88, 100); }
  static uint32_t PINK() { return rgb(255, 128, 112); }
  static uint32_t GOLD() { return rgb(255, 200, 87); }

  LovyanGFX* g_ = nullptr;
  int oy_ = 0;

  Page page_ = FACE;
  Mood mood_ = CALM;
  uint32_t moodUntil = 0;
  bool asleep_ = false, sleptByHand = false;
  uint32_t awakeSince = 0;
  bool greeting = false;
  uint32_t greetUntil = 0;
  char note[161] = "";

  uint32_t nextBlink = 0, blinkAt = 0, nextLook = 0;
  float lookX = 0, lookY = 0, eyeX = 0, eyeY = 0;

  bool holding = false, holdUsed = false;
  uint32_t downAt = 0, lastTap = 0;
  int sx = 0, sy = 0, tx = 0, ty = 0, turnX = 0, dir = 0, turns = 0, taps = 0;

  bool running = false, ringing = false;
  uint32_t timerEnd = 0, nextChime = 0;
  int chimes = 0;
  Sound sound = SILENT;
  uint32_t length = 25 * 60000UL, remaining = 25 * 60000UL;

  uint32_t seed = 2463534242u;
  uint32_t rnd(uint32_t n) { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return seed % n; }
  static bool past(uint32_t now, uint32_t t) { return (int32_t)(now - t) >= 0; }

  void setMood(Mood m, uint32_t now, uint32_t ms) { mood_ = m; moodUntil = now + ms; }
  void wake(uint32_t now) { asleep_ = sleptByHand = false; awakeSince = now; }
  void fallAsleep(bool byHand) { asleep_ = true; sleptByHand = byHand; page_ = FACE; }
  bool inBed() const {
    int m = world.minutes, a = world.sleepFrom, b = world.sleepTo;
    if (m < 0 || a == b) return false;
    return a < b ? (m >= a && m < b) : (m >= a || m < b);
  }

  // --- touch: tap, swipe, stroke, press and hold ---
  void touch(uint32_t now, bool down, int x, int y) {
    if (down && !holding) {
      holding = true;
      holdUsed = false;
      downAt = now;
      sx = tx = turnX = x;
      sy = ty = y;
      dir = turns = 0;
      return;
    }
    if (down) {
      tx = x; ty = y;
      int d = x - turnX;
      if (abs(d) > 25) {
        int nd = d > 0 ? 1 : -1;
        if (dir && nd != dir) turns++;
        dir = nd;
        turnX = x;
      }
      if (holdUsed || world.net == World::SETUP) return;
      if (turns >= 2 && page_ == FACE && !asleep_ && !note[0]) {
        if (mood_ != GIGGLE) sound = LAUGH;
        setMood(GIGGLE, now, 1800);      // being petted
        awakeSince = now;
      } else if (now - downAt > 1200 && turns == 0 && abs(tx - sx) < 20 && abs(ty - sy) < 20 && !ringing) {
        holdUsed = true;
        if (asleep_) wake(now);
        else if (!running) { note[0] = 0; fallAsleep(true); sound = YAWN; }
      }
      return;
    }
    if (!holding) return;
    holding = false;
    if (holdUsed || turns >= 2) return;
    if (asleep_) { wake(now); setMood(HAPPY, now, 1500); sound = note[0] ? MAIL : CHIRP; return; }
    awakeSince = now;
    int dx = tx - sx;
    if (abs(dx) > 60 && abs(dx) > abs(ty - sy)) {
      if (world.net != World::SETUP && !note[0] && !ringing)
        page_ = (Page)((page_ + (dx < 0 ? 1 : PAGES - 1)) % PAGES);
      return;
    }
    tap(now, tx, ty);
  }

  void tap(uint32_t now, int x, int y) {
    if (world.net == World::SETUP) {
      if (y > 196) wantSkipSetup = true;
      return;
    }
    if (ringing) { ringing = false; remaining = length; setMood(HAPPY, now, 2000); return; }
    if (note[0]) { note[0] = 0; page_ = FACE; setMood(LOVE, now, 2500); sound = SWEET; return; }
    if (page_ == CLOCK) {
      if (world.net == World::OFFLINE) wantSetup = true;
      return;
    }
    if (page_ == TIMER) { tapTimer(now, x, y); return; }
    greeting = false;
    taps = now - lastTap < 900 ? taps + 1 : 1;
    lastTap = now;
    if (taps >= 5) { setMood(DIZZY, now, 2500); sound = WOBBLE; taps = 0; }
    else if (rnd(3)) { setMood(HAPPY, now, 1800); sound = CHIRP; }
    else { setMood(LOVE, now, 1800); sound = SWEET; }
  }

  void tapTimer(uint32_t now, int x, int y) {
    if (y > 165 && !running) {
      static const int mins[3] = {5, 15, 25};
      int i = x < 107 ? 0 : x < 213 ? 1 : 2;
      length = remaining = mins[i] * 60000UL;
    } else if (running) {
      remaining = timerEnd - now;
      running = false;
    } else {
      timerEnd = now + remaining;
      running = true;
    }
  }

  // --- small drawing helpers ---
  void dot(int x, int y, int r, uint32_t c) { g_->fillSmoothCircle(x, y - oy_, r, c); }
  void pill(int x, int y, int w, int h, int r, uint32_t c) { g_->fillSmoothRoundRect(x, y - oy_, w, h, r, c); }
  void arc(int x, int y, int r, int t, float a, float b, uint32_t c) {
    g_->fillArc(x, y - oy_, r, r - t, a, b, c);
    for (float d : {a, b}) {           // round ends
      float m = r - t / 2.0f, q = d * (float)M_PI / 180;
      dot(lroundf(x + m * cosf(q)), lroundf(y + m * sinf(q)), t / 2, c);
    }
  }
  void text(const char* s, int x, int y, const lgfx::IFont* f, uint32_t c, lgfx::textdatum_t d = lgfx::middle_center) {
    g_->setFont(f);
    g_->setTextSize(1);
    g_->setTextDatum(d);
    g_->setTextColor(c);
    g_->drawString(s, x, y - oy_);
  }
  void heart(int x, int y, int r, uint32_t c) {
    dot(x - r + 1, y, r, c);
    dot(x + r - 1, y, r, c);
    int k = r * 7 / 10, by = y - oy_;
    g_->fillTriangle(x - r - k, by + k, x + r + k, by + k, x, by + r * 5 / 2, c);
    g_->fillTriangle(x - r, by, x + r, by, x, by + r * 2, c);
  }

  // --- pages ---
  void eyes(uint32_t now, int cy) {
    int ex = lroundf(eyeX), ey = lroundf(eyeY);
    for (int s = -1; s <= 1; s += 2) {
      int cx = W / 2 + s * 66;
      switch (mood_) {
        case HAPPY: case GIGGLE: case CHEER:
          arc(cx, cy + 16, 32, 11, 200, 340, INK());
          break;
        case LOVE: {
          int r = 15 + lroundf(2 * sinf(now / 130.0f));
          heart(cx, cy - 10, r, PINK());
          break;
        }
        case DIZZY: {
          float a = fmodf(now * 0.45f * s, 360);
          if (a < 0) a += 360;
          arc(cx, cy, 30, 8, a, a + 250, INK());
          arc(cx, cy, 14, 7, a + 180, a + 400, INK());
          break;
        }
        default: {
          uint32_t b = now - blinkAt;
          float open = b < 160 ? fabsf(1 - b / 80.0f) : 1;
          int h = 8 + lroundf(64 * open);
          pill(cx + ex - 24, cy + ey - h / 2, 48, h, h < 48 ? h / 2 : 23, INK());
          if (open > 0.7f) dot(cx + ex + 9, cy + ey - 15, 7, BG());
        }
      }
    }
  }

  void drawFace(uint32_t now) {
    int bounce = 0;
    if (mood_ == CHEER) bounce = -lroundf(12 * fabsf(sinf(now / 140.0f)));
    if (mood_ == GIGGLE) bounce = lroundf(3 * sinf(now / 35.0f));
    int cy = 96 + bounce;
    eyes(now, cy);
    dot(48, cy + 48, 12, PINK());
    dot(W - 48, cy + 48, 12, PINK());
    int mx = W / 2 + (mood_ == CALM ? lroundf(eyeX / 3) : 0), my = cy + 48;
    if (mood_ == GIGGLE || mood_ == CHEER) {
      g_->fillArc(mx, my - oy_, 22, 0, 0, 180, INK());
      g_->fillArc(mx, my + 9 - oy_, 11, 0, 0, 180, PINK());
    } else if (mood_ == DIZZY) {
      arc(mx, my + 10, 11, 6, 0, 359, INK());
    } else {
      arc(mx, my - 4, mood_ == CALM ? 17 : 22, 6, 25, 155, INK());
    }
    char s[48] = "";
    if (ringing) snprintf(s, sizeof s, "Time's up! Tap me");
    else if (greeting) snprintf(s, sizeof s, "Hi %s!", world.owner);
    else if (running) timeLeft(s, sizeof s, now);
    if (s[0]) text(s, W / 2, 200, &lgfx::fonts::FreeSansBold12pt7b, GOLD());
  }

  void drawAsleep(uint32_t now) {
    uint32_t c = FAINT();
    int b = lroundf(3 * sinf(now / 900.0f));
    arc(W / 2 - 66, 92 + b, 28, 8, 25, 155, c);
    arc(W / 2 + 66, 92 + b, 28, 8, 25, 155, c);
    dot(W / 2, 152 + b, 7, c);
    for (int i = 0; i < 3; i++) {
      uint32_t p = (now / 12 + i * 90) % 270;
      if (p < 180) text("z", 236 + i * 10 + p / 9, 78 - p / 3,
                        i == 1 ? &lgfx::fonts::FreeSansBold12pt7b : &lgfx::fonts::FreeSansBold9pt7b, c);
    }
  }

  void drawClock() {
    char s[48];
    if (world.minutes >= 0) {
      int h = world.minutes / 60, m = world.minutes % 60;
      if (world.use12h) h = h % 12 ? h % 12 : 12;
      snprintf(s, sizeof s, world.use12h ? "%d:%02d" : "%02d:%02d", h, m);
      text(s, W / 2, 62, &lgfx::fonts::FreeSansBold24pt7b, INK());
      text(world.date, W / 2, 106, &lgfx::fonts::FreeSans12pt7b, DIM());
    } else {
      text("--:--", W / 2, 62, &lgfx::fonts::FreeSansBold24pt7b, FAINT());
    }
    if (world.net == World::OFFLINE) {
      text("Tap to set up Wi-Fi", W / 2, 158, &lgfx::fonts::FreeSansBold12pt7b, GOLD());
      return;
    }
    if (world.net == World::CONNECTING) {
      text("Looking for Wi-Fi...", W / 2, 158, &lgfx::fonts::FreeSans12pt7b, DIM());
      return;
    }
    if (world.hasWeather) {
      weatherIcon(104, 156);
      snprintf(s, sizeof s, "%d %c", world.temp, world.unit);
      text(s, 146, 146, &lgfx::fonts::FreeSansBold18pt7b, INK(), lgfx::middle_left);
      text(weatherName(), 146, 176, &lgfx::fonts::FreeSans9pt7b, DIM(), lgfx::middle_left);
    }
    snprintf(s, sizeof s, "Notes: %s", world.address);
    text(s, W / 2, 207, &lgfx::fonts::FreeSans9pt7b, DIM());
  }

  const char* weatherName() const {
    int c = world.weatherCode;
    if (c == 0) return "Clear";
    if (c <= 2) return "Partly cloudy";
    if (c == 3) return "Cloudy";
    if (c <= 48) return "Foggy";
    if (c <= 57) return "Drizzle";
    if (c <= 67) return "Rain";
    if (c <= 77) return "Snow";
    if (c <= 82) return "Showers";
    if (c <= 86) return "Snow showers";
    return "Thunderstorm";
  }

  void weatherIcon(int x, int y) {
    int c = world.weatherCode;
    if (c <= 2) dot(x - (c ? 10 : 0), y - (c ? 10 : 0), c ? 14 : 19, GOLD());
    if (c == 0) return;
    uint32_t k = INK();
    dot(x - 12, y + 3, 10, k);
    dot(x + 2, y - 3, 14, k);
    dot(x + 15, y + 4, 9, k);
    pill(x - 14, y + 2, 32, 12, 5, k);
    bool snow = (c >= 71 && c <= 77) || c == 85 || c == 86;
    if (c >= 51)
      for (int i = -1; i <= 1; i++)
        dot(x + 2 + i * 11, y + 22 + (i ? 0 : 4), 3, snow ? k : c >= 95 ? GOLD() : rgb(110, 190, 255));
  }

  void timeLeft(char* s, size_t n, uint32_t now) {
    uint32_t ms = running ? (past(now, timerEnd) ? 0 : timerEnd - now) : remaining;
    uint32_t sec = (ms + 999) / 1000;
    snprintf(s, n, "%u:%02u", (unsigned)(sec / 60), (unsigned)(sec % 60));
  }

  void drawTimer(uint32_t now) {
    char s[16];
    timeLeft(s, sizeof s, now);
    text("Focus time", W / 2, 26, &lgfx::fonts::FreeSans12pt7b, DIM());
    text(s, W / 2, 82, &lgfx::fonts::FreeSansBold24pt7b, INK());
    uint32_t left = running ? (past(now, timerEnd) ? 0 : timerEnd - now) : remaining;
    int full = 240, w = (int)((uint64_t)full * left / length);
    pill(40, 118, full, 10, 5, FAINT());
    if (w >= 10) pill(40, 118, w, 10, 5, GOLD());
    text(running ? "Tap to pause" : left < length ? "Tap to carry on" : "Tap to start",
         W / 2, 148, &lgfx::fonts::FreeSansBold12pt7b, GOLD());
    if (running) return;
    static const char* names[3] = {"5 min", "15 min", "25 min"};
    static const uint32_t mins[3] = {5, 15, 25};
    for (int i = 0; i < 3; i++) {
      bool on = length == mins[i] * 60000UL;
      int x = 14 + i * 100;
      pill(x, 172, 92, 42, 12, on ? INK() : FAINT());
      text(names[i], x + 46, 192, &lgfx::fonts::FreeSansBold9pt7b, on ? BG() : INK());
    }
  }

  void drawNote(uint32_t now) {
    pill(12, 12, W - 24, 146, 18, INK());
    g_->fillTriangle(140, 156 - oy_, 180, 156 - oy_, 160, 174 - oy_, INK());
    // Large text if it fits, small if not.
    if (!wrap(&lgfx::fonts::FreeSansBold12pt7b, 28, 5, false)) {
      wrap(&lgfx::fonts::FreeSansBold9pt7b, 21, 6, true);
    } else {
      wrap(&lgfx::fonts::FreeSansBold12pt7b, 28, 5, true);
    }
    int b = lroundf(2 * sinf(now / 300.0f));
    arc(124, 205 + b, 17, 7, 200, 340, INK());
    arc(196, 205 + b, 17, 7, 200, 340, INK());
    arc(160, 200 + b, 12, 5, 25, 155, INK());
    dot(96, 212 + b, 7, PINK());
    dot(224, 212 + b, 7, PINK());
  }

  // Word-wraps the note, centred in the bubble. Returns false if it doesn't fit.
  bool wrap(const lgfx::IFont* f, int lh, int maxLines, bool paint) {
    char lines[8][64];
    int n = 0;
    lines[0][0] = 0;
    g_->setFont(f);
    g_->setTextSize(1);
    const char* p = note;
    while (*p) {
      while (*p == ' ') p++;
      char word[64];
      int k = 0;
      // Break very long words so they can't run off the bubble.
      while (*p && *p != ' ' && k < 62) {
        word[k++] = *p;
        word[k] = 0;
        if (g_->textWidth(word) > W - 60) { word[--k] = 0; break; }
        p++;
      }
      if (!k) break;
      char trial[64];
      bool fits = strlen(lines[n]) + k + 2 < sizeof trial;
      if (fits) {
        snprintf(trial, sizeof trial, "%s%s%.62s", lines[n], lines[n][0] ? " " : "", word);
        fits = g_->textWidth(trial) <= W - 50;
      }
      if (fits) memcpy(lines[n], trial, sizeof trial);
      else {
        if (++n >= maxLines) { n = maxLines - 1; if (!paint) return false; break; }
        memcpy(lines[n], word, k + 1);
      }
    }
    if (paint)
      for (int i = 0; i <= n; i++)
        text(lines[i], W / 2, 85 + (2 * i - n) * lh / 2, f, BG());
    return true;
  }

  void drawSetup() {
    uint32_t c = BG();
    char q[80];
    snprintf(q, sizeof q, "WIFI:T:WPA;S:%s;P:%s;;", world.apName, world.apPass);
    g_->qrcode(q, 14, 24 - oy_, 156, 3);
    text("Hello!", 182, 36, &lgfx::fonts::FreeSansBold18pt7b, c, lgfx::middle_left);
    text("Scan me with", 182, 70, &lgfx::fonts::FreeSans9pt7b, c, lgfx::middle_left);
    text("your phone", 182, 90, &lgfx::fonts::FreeSans9pt7b, c, lgfx::middle_left);
    text("or join Wi-Fi", 182, 122, &lgfx::fonts::FreeSans9pt7b, c, lgfx::middle_left);
    text(world.apName, 182, 142, &lgfx::fonts::FreeSansBold9pt7b, c, lgfx::middle_left);
    text(world.apPass, 182, 164, &lgfx::fonts::FreeSansBold9pt7b, c, lgfx::middle_left);
    pill(60, 200, 200, 34, 12, c);
    text("Skip for now", W / 2, 216, &lgfx::fonts::FreeSansBold9pt7b, INK());
  }
};

}  // namespace buddy
