// WAVE OS 2 - shared "juice" for every app: particles, floating text, screen shake, flashes.
// Drawn on top of the app each frame (after draw(), before the toast). Fixed pools, no allocation
// while playing, and a hard cap so a big explosion can't slow the frame down.
#include "common.h"

namespace Fx {
struct P { float x, y, vx, vy; uint16_t c; uint16_t life, age; uint8_t kind; };  // kind 0 spark, 1 square, 2 ring
struct Txt { float x, y; char s[14]; uint16_t c; uint16_t age; uint8_t big; };
static constexpr int NP = 160, NT = 8;
static P ps[NP];
static int np = 0;
static Txt ts[NT];
static int nt = 0;
static uint32_t shakeUntil = 0, flashUntil = 0, lastT = 0;
static float shakeAmp = 0;
static uint16_t flashC = 0;

void burst(int x, int y, uint16_t c, int n, float speed, int kind) {
  for (int i = 0; i < n; i++) {
    if (np >= NP) {  // reuse the oldest
      int o = 0;
      for (int k = 1; k < np; k++) if (ps[k].age > ps[o].age) o = k;
      ps[o] = ps[--np];
    }
    float a = random(6283) / 1000.f, sp = speed * (0.3f + random(700) / 1000.f);
    P& p = ps[np++];
    p.x = x; p.y = y; p.vx = cosf(a) * sp; p.vy = sinf(a) * sp - speed * 0.2f;
    p.c = (i % 3 == 0) ? lerpc(c, T.white, 0.5f) : c;
    p.life = 350 + random(450); p.age = 0; p.kind = kind;
  }
}
void ring(int x, int y, uint16_t c) {
  if (np >= NP) return;
  P& p = ps[np++];
  p.x = x; p.y = y; p.vx = p.vy = 0; p.c = c; p.life = 380; p.age = 0; p.kind = 2;
}
void text(int x, int y, const char* s, uint16_t c, bool big) {
  if (nt >= NT) { memmove(ts, ts + 1, sizeof(Txt) * (NT - 1)); nt--; }
  Txt& t = ts[nt++];
  t.x = x; t.y = y; strlcpy(t.s, s, sizeof(t.s)); t.c = c; t.age = 0; t.big = big;
}
void shake(float amp, uint32_t ms) { shakeAmp = std::max(shakeAmp, amp); shakeUntil = std::max(shakeUntil, millis() + ms); }
void flash(uint16_t c, uint32_t ms) { flashC = c; flashUntil = millis() + ms; }
void clear() { np = nt = 0; shakeUntil = flashUntil = 0; shakeAmp = 0; }
bool busy() { return np || nt || millis() < shakeUntil || millis() < flashUntil; }

void draw() {
  uint32_t now = millis();
  int dt = lastT ? std::min<int>(now - lastT, 60) : 16;
  lastT = now;
  if (!np && !nt && now >= shakeUntil && now >= flashUntil) return;
  float s = dt / 1000.f;
  // particles
  for (int i = 0; i < np;) {
    P& p = ps[i];
    p.age += dt;
    if (p.age >= p.life) { p = ps[--np]; continue; }
    float k = 1 - p.age / (float)p.life;
    if (p.kind == 2) {
      int r = 2 + (int)(p.age / (float)p.life * 22);
      cv.drawCircle((int)p.x, (int)p.y, r, lerpc(T.bg0, p.c, k));
    } else {
      p.vy += 160 * s;
      p.vx *= 0.985f;
      p.x += p.vx * s; p.y += p.vy * s;
      uint16_t c = lerpc(T.bg0, p.c, std::min(1.f, k * 1.6f));
      if (p.x >= 0 && p.x < 240 && p.y >= 13 && p.y < 135) {
        if (p.kind == 1 && k > 0.4f) cv.fillRect((int)p.x, (int)p.y, 2, 2, c);
        else cv.drawPixel((int)p.x, (int)p.y, c);
      }
    }
    i++;
  }
  // floating text
  for (int i = 0; i < nt;) {
    Txt& t = ts[i];
    t.age += dt;
    if (t.age > 900) { memmove(ts + i, ts + i + 1, sizeof(Txt) * (nt - i - 1)); nt--; continue; }
    float k = t.age / 900.f;
    int y = (int)(t.y - k * 16);
    uint16_t c = k < 0.6f ? t.c : lerpc(t.c, T.bg0, (k - 0.6f) / 0.4f);
    textC((int)t.x, y, t.s, c, t.big ? 2 : 1, true);
    i++;
  }
  // flash: a fading frame around the screen
  if (now < flashUntil) {
    for (int i = 0; i < 3; i++) cv.drawRect(i, 13 + i, 240 - 2 * i, 122 - 2 * i, flashC);
  }
  // shake: move the picture (the status bar stays put)
  if (now < shakeUntil) {
    float k = (shakeUntil - now) / 300.f;
    int dx = (int)(random(-100, 101) / 100.f * shakeAmp * std::min(1.f, k));
    int dy = (int)(random(-100, 101) / 100.f * shakeAmp * std::min(1.f, k) * 0.6f);
    if (dx || dy) {
      cv.setClipRect(0, 13, 240, 122);
      cv.scroll(dx, dy);
      cv.clearClipRect();
    }
  } else shakeAmp = 0;
}
}  // namespace Fx
