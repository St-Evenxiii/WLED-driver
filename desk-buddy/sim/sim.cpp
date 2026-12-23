// Runs the real buddy code on a computer: checks its behaviour and saves pictures of each screen.
#include "../src/buddy.h"
#include "../src/motion.h"
#include <cstdlib>
using namespace buddy;

static LGFX_Sprite strip;
static uint8_t frame[H][W][3];
static uint32_t now_ = 1000;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)

static void run(Buddy& b, uint32_t ms, bool down = false, int x = 0, int y = 0) {
  for (uint32_t t = 0; t < ms; t += 33) { now_ += 33; b.update(now_, down, x, y); }
}
static void tap(Buddy& b, int x, int y) { run(b, 100, true, x, y); run(b, 66); }
static void swipe(Buddy& b, int from, int to) {
  for (int i = 0; i <= 6; i++) run(b, 33, true, from + (to - from) * i / 6, 120);
  run(b, 66);
}
static void shot(Buddy& b, const char* name) {
  for (int oy = 0; oy < H; oy += 60) {     // same strips as the board
    b.draw(strip, oy, now_);
    for (int y = 0; y < 60; y++) for (int x = 0; x < W; x++) {
      auto c = strip.readPixelRGB(x, y);
      frame[oy + y][x][0] = c.r; frame[oy + y][x][1] = c.g; frame[oy + y][x][2] = c.b;
    }
  }
  char p[99]; snprintf(p, sizeof p, "sim/out/%s.ppm", name);
  FILE* f = fopen(p, "wb"); if (!f) { perror(p); exit(2); }
  fprintf(f, "P6 %d %d 255\n", W, H); fwrite(frame, 1, sizeof frame, f); fclose(f);
}

int main() {
  strip.setColorDepth(16);
  if (!strip.createSprite(W, 60)) return 2;
  Buddy b;
  strcpy(b.world.owner, "JJ");
  b.world.sleepFrom = 22 * 60 + 30; b.world.sleepTo = 7 * 60;
  b.begin(now_);
  run(b, 500); shot(b, "01-hello");
  run(b, 5000); CHECK(b.mood() == CALM); run(b, 400); shot(b, "02-calm");
  tap(b, 160, 100); CHECK(b.mood() == HAPPY || b.mood() == LOVE);
  while (b.mood() != LOVE) { run(b, 2000); tap(b, 160, 100); } shot(b, "03-love");
  run(b, 3000);
  for (int i = 0; i < 5; i++) tap(b, 160, 100);
  CHECK(b.mood() == DIZZY); shot(b, "04-dizzy"); run(b, 3000);
  for (int i = 0; i < 4; i++) { run(b, 66, true, 100, 90); run(b, 66, true, 200, 90); }
  CHECK(b.mood() == GIGGLE); shot(b, "05-petted"); run(b, 3000);
  CHECK(b.page() == FACE);
  b.takeSound(); b.moved(SHAKEN, now_); CHECK(b.mood() == DIZZY); CHECK(b.takeSound() == WOBBLE); CHECK(b.takeSound() == SILENT);
  run(b, 3000); b.moved(LIFTED, now_); CHECK(b.mood() == GIGGLE); run(b, 3000);
  { // motion sensor: resting and desk bumps do nothing; tilting and shaking do
    MotionDetector m; uint32_t t = 0; int lifted = 0, shaken = 0;
    auto feed = [&](float x, float y, float z) { t += 33; Motion r = m.feed(x, y, z, t); lifted += r == LIFTED; shaken += r == SHAKEN; };
    for (int i = 0; i < 200; i++) feed(0.01f * (i % 3), 0.2f, 0.97f);
    feed(0, 0.2f, 1.7f); for (int i = 0; i < 60; i++) feed(0, 0.2f, 0.97f);
    CHECK(!lifted && !shaken);
    for (int i = 0; i < 20; i++) feed(0.1f, 0.75f, 0.65f);
    CHECK(lifted == 1 && !shaken);
    for (int i = 0; i < 150; i++) feed(0, 0.2f, 0.97f);
    lifted = 0;
    for (int i = 0; i < 20; i++) feed(i % 4 < 2 ? 2.2f : -2.2f, 0.2f, 0.97f);
    CHECK(shaken == 1);
  }

  swipe(b, 250, 80); CHECK(b.page() == CLOCK); shot(b, "06-clock-offline");
  tap(b, 160, 150); CHECK(b.wantSetup);
  b.world.net = World::SETUP; strcpy(b.world.apName, "Buddy-setup"); strcpy(b.world.apPass, "48213977");
  shot(b, "07-setup");
  tap(b, 160, 100); CHECK(!b.wantSkipSetup); tap(b, 160, 215); CHECK(b.wantSkipSetup);
  b.world.net = World::ONLINE; b.world.minutes = 14 * 60 + 5; strcpy(b.world.date, "Wednesday 23 Dec");
  b.world.hasWeather = true; b.world.temp = 68; b.world.weatherCode = 2; strcpy(b.world.address, "192.168.100.100");
  shot(b, "08-clock");
  b.world.weatherCode = 61; b.world.temp = -12; shot(b, "09-rain");

  swipe(b, 250, 80); CHECK(b.page() == TIMER); shot(b, "10-timer");
  tap(b, 50, 190); tap(b, 160, 80); CHECK(b.timerRunning()); run(b, 100000); shot(b, "11-timer-running");
  tap(b, 160, 80); CHECK(!b.timerRunning()); run(b, 60000); tap(b, 160, 80);
  run(b, 195000); CHECK(b.timerRunning());
  run(b, 10000); CHECK(!b.timerRunning()); CHECK(b.page() == FACE); CHECK(b.mood() == CHEER); shot(b, "12-times-up");
  tap(b, 160, 100); CHECK(b.mood() == HAPPY); run(b, 3000); CHECK(b.mood() == CALM);

  b.showNote("Good luck today! I'm so proud of you", now_); shot(b, "13-note");
  tap(b, 160, 100); CHECK(!b.showingNote()); CHECK(b.mood() == LOVE);
  char big[161]; memset(big, 'W', 160); big[160] = 0; b.showNote(big, now_); shot(b, "14-note-wide"); tap(b, 9, 9);
  b.showNote("This is a much longer note, to check that it still fits inside the speech bubble when somebody has quite a lot of nice things to say about you, all at once, ok", now_);
  shot(b, "15-note-long"); tap(b, 9, 9);

  run(b, 1500, true, 160, 100); CHECK(b.asleep()); run(b, 66); CHECK(b.asleep()); shot(b, "16-asleep");
  b.takeSound(); b.showNote("Hi", now_); CHECK(b.asleep()); CHECK(b.takeSound() == SILENT);
  tap(b, 160, 100); CHECK(!b.asleep()); CHECK(b.showingNote()); CHECK(b.takeSound() == MAIL); tap(b, 160, 100);
  b.world.minutes = 23 * 60; run(b, 6 * 60000); CHECK(b.asleep());
  tap(b, 160, 100); CHECK(!b.asleep()); run(b, 60000); CHECK(!b.asleep()); run(b, 5 * 60000); CHECK(b.asleep());
  b.world.minutes = 7 * 60; run(b, 66); CHECK(!b.asleep());
  now_ = 0xFFFFFFFFu - 3000; Buddy w; strcpy(w.world.owner, "JJ"); w.begin(now_); run(w, 10000); CHECK(w.mood() == CALM);  // clock wrap
  printf(fails ? "%d checks failed\n" : "all checks passed\n", fails);
  return fails != 0;
}
