// WAVE OS 2 - new LAB toys: GALAXY (particles around black holes), PENDULUM (double pendulum chaos),
// VISUALIZER (reacts to the music playing on the Cardputer, or to the microphone)
#include "common.h"
#include "audio.h"

void fft(float* re, float* im, int n);  // mic_apps.cpp

static uint16_t hsv2(float h, float s, float v) {
  h -= floorf(h); int i = (int)(h * 6); float f = h * 6 - i;
  float p = v * (1 - s), q = v * (1 - s * f), t = v * (1 - s * (1 - f)), r, g, b;
  switch (i % 6) { case 0: r = v, g = t, b = p; break; case 1: r = q, g = v, b = p; break; case 2: r = p, g = v, b = t; break;
                   case 3: r = p, g = q, b = v; break; case 4: r = t, g = p, b = v; break; default: r = v, g = p, b = q; }
  return RGB((uint8_t)(r * 255), (uint8_t)(g * 255), (uint8_t)(b * 255));
}
static bool heldK(char c) { return std::find(heldKeys.begin(), heldKeys.end(), c) != heldKeys.end(); }

// =====================================================================================================
// GALAXY: 360 stars orbit 1-3 black holes. Keys spawn holes where they sit on the keyboard; tilt pulls.
// =====================================================================================================
struct GalaxyApp : App {
  static constexpr int N = 360;
  struct S { float x, y, vx, vy; };
  S* st = nullptr;
  struct Hole { float x, y, m; };
  std::vector<Hole> holes;
  int pal = 0;
  uint32_t last = 0;
  GalaxyApp() { name = "GALAXY"; }
  bool wantsAllKeys() override { return true; }
  void enter() override { if (!st) st = (S*)malloc(sizeof(S) * N); seed(); last = millis(); }
  void leave() override { free(st); st = nullptr; holes.clear(); }
  void seed() {
    if (!st) return;
    holes = {{120, 72, 1}};
    for (int i = 0; i < N; i++) {
      float a = random(6283) / 1000.f, r = 8 + random(55) * (0.6f + random(40) / 100.f);
      float v = sqrtf(2600 / r);
      st[i] = {120 + cosf(a) * r, 72 + sinf(a) * r * 0.7f, -sinf(a) * v, cosf(a) * v * 0.7f};
    }
  }
  bool key(const KeyEv& e) override {
    if (e.code == K_ESC) return false;
    if (e.code != K_CHAR) { if (e.code == K_ENTER) seed(); return true; }
    char c = tolower(e.ch);
    if (c == ' ') { for (int i = 0; i < N; i++) { float dx = st[i].x - 120, dy = st[i].y - 72, d = sqrtf(dx * dx + dy * dy) + 1; st[i].vx += dx / d * 80; st[i].vy += dy / d * 80; } Fx::flash(T.white, 150); Fx::shake(3, 300); Audio::blip(60, 400, Audio::W_NOISE, 0.4f); return true; }
    if (c == 'c') { pal = (pal + 1) % 4; return true; }
    if (c == 'x') { if (holes.size() > 1) holes.pop_back(); return true; }
    static const char* rows[4] = {"1234567890-=", "qwertyuiop[]", "asdfghjkl;'", "zxcvbnm,./"};
    for (int r = 0; r < 4; r++) for (int i = 0; rows[r][i]; i++) if (rows[r][i] == c) {
      if (holes.size() >= 3) holes.erase(holes.begin() + 1);
      holes.push_back({20.f + i * 18, 30.f + r * 26, 0.7f});
      Fx::ring((int)holes.back().x, (int)holes.back().y, T.purp);
      Audio::blip(200 + r * 80 + i * 20, 80, Audio::W_SINE, 0.3f);
      return true;
    }
    return true;
  }
  void tick() override {
    if (!st) return;
    float dt = std::min(0.04f, (millis() - last) / 1000.f); last = millis();
    float ax = 0, ay = 0, az = 1;
    extern bool imuAccel(float&, float&, float&);
    if (imuAccel(ax, ay, az)) { holes[0].x += (120 + ax * 60 - holes[0].x) * dt * 2; holes[0].y += (72 + ay * 40 - holes[0].y) * dt * 2; }
    for (int i = 0; i < N; i++) {
      S& s = st[i];
      for (auto& h : holes) {
        float dx = h.x - s.x, dy = h.y - s.y, d2 = dx * dx + dy * dy + 30;
        float f = 2600 * h.m / d2 / sqrtf(d2);
        s.vx += dx * f * dt; s.vy += dy * f * dt;
      }
      s.x += s.vx * dt; s.y += s.vy * dt;
      if (s.x < -60 || s.x > 300 || s.y < -60 || s.y > 200) {  // lost stars come back from the rim
        float a = random(6283) / 1000.f, r = 60;
        s = {holes[0].x + cosf(a) * r, holes[0].y + sinf(a) * r * 0.7f, -sinf(a) * 6.6f, cosf(a) * 4.6f};
      }
    }
  }
  void draw() override {
    cv.fillRect(0, 13, 240, 122, RGB(2, 2, 10));
    for (int i = 0; i < 40; i++) cv.drawPixel((i * 97) % 240, 14 + (i * 53) % 120, RGB(40, 40, 70));
    if (st)
      for (int i = 0; i < N; i++) {
        S& s = st[i];
        int x = (int)s.x, y = (int)s.y;
        if (x < 0 || x >= 240 || y < 13 || y >= 135) continue;
        float sp = std::min(1.f, sqrtf(s.vx * s.vx + s.vy * s.vy) / 90.f);
        uint16_t c = pal == 0 ? hsv2(0.55f + sp * 0.4f, 0.7f, 1) : pal == 1 ? hsv2(0.05f + sp * 0.1f, 0.9f, 1) : pal == 2 ? hsv2(i / (float)N, 0.6f, 1) : lerpc(T.dim, T.white, sp);
        cv.drawPixel(x, y, c);
        if (sp > 0.6f) cv.drawPixel(x + 1, y, lerpc(c, T.bg0, 0.5f));
      }
    for (auto& h : holes) { cv.fillCircle((int)h.x, (int)h.y, 3, T.bg0); cv.drawCircle((int)h.x, (int)h.y, 4 + (millis() / 120) % 3, T.purp); }
    statusBar("GALAXY", T.purp);
    hintBar({{"A-Z", "BLACK HOLE"}, {"SPC", "BOOM"}, {"C", "COLOR"}, {"TILT", "PULL"}});
  }
};
App* appGalaxy = new GalaxyApp();

// =====================================================================================================
// PENDULUM: a double pendulum. Two of them with a 0.001 rad difference show chaos: they split apart.
// =====================================================================================================
struct PendulumApp : App {
  struct P { double a1, a2, w1, w2; int16_t tx[120], ty[120]; int tn; uint16_t c; };  // trail in screen pixels (int16: half the RAM of floats)
  P p[2];
  bool twin = true, trail = true, paused = false;
  float g = 9.81f;
  uint32_t last = 0;
  PendulumApp() { name = "PENDULUM"; }
  void start() {
    double a = 2.0 + random(100) / 100.0;
    p[0] = {a, a + 0.6, 0, 0, {}, {}, 0, T.cyan};
    p[1] = {a + 0.001, a + 0.6, 0, 0, {}, {}, 0, T.pink};
  }
  void enter() override { start(); last = millis(); }
  bool key(const KeyEv& e) override {
    if (e.code == K_ENTER || (e.code == K_CHAR && e.ch == ' ')) { start(); return true; }
    if (e.code != K_CHAR) return false;
    char c = tolower(e.ch);
    if (c == '2') { twin = !twin; toast(twin ? "TWO PENDULUMS (CHAOS!)" : "ONE PENDULUM", 900); return true; }
    if (c == 't') { trail = !trail; return true; }
    if (c == 'p') { paused = !paused; return true; }
    if (c == 'g') { g = g > 9 ? 3.7f : g > 3 ? 1.6f : 9.81f; toast(g > 9 ? "EARTH" : g > 3 ? "MARS" : "MOON", 700); return true; }
    return false;
  }
  void step(P& q, double dt) {
    const double m1 = 1, m2 = 1, l1 = 1, l2 = 1, G = g;
    double d = q.a1 - q.a2, den = 2 * m1 + m2 - m2 * cos(2 * q.a1 - 2 * q.a2);
    double al1 = (-G * (2 * m1 + m2) * sin(q.a1) - m2 * G * sin(q.a1 - 2 * q.a2) - 2 * sin(d) * m2 * (q.w2 * q.w2 * l2 + q.w1 * q.w1 * l1 * cos(d))) / (l1 * den);
    double al2 = (2 * sin(d) * (q.w1 * q.w1 * l1 * (m1 + m2) + G * (m1 + m2) * cos(q.a1) + q.w2 * q.w2 * l2 * m2 * cos(d))) / (l2 * den);
    q.w1 += al1 * dt; q.w2 += al2 * dt;
    q.w1 *= 0.99995; q.w2 *= 0.99995;
    q.a1 += q.w1 * dt; q.a2 += q.w2 * dt;
  }
  void tick() override {
    float dt = std::min(0.04f, (millis() - last) / 1000.f); last = millis();
    if (paused) return;
    for (int k = 0; k < (twin ? 2 : 1); k++) {
      for (int i = 0; i < 8; i++) step(p[k], dt / 8);
      float x1 = 120 + sin(p[k].a1) * 26, y1 = 60 + cos(p[k].a1) * 26;
      float x2 = x1 + sin(p[k].a2) * 26, y2 = y1 + cos(p[k].a2) * 26;
      int n = p[k].tn % 120;
      p[k].tx[n] = (int16_t)x2; p[k].ty[n] = (int16_t)y2; p[k].tn++;
    }
  }
  void draw() override {
    background(true);
    statusBar("PENDULUM", T.cyan);
    cv.fillCircle(120, 60, 2, T.white);
    for (int k = 0; k < (twin ? 2 : 1); k++) {
      P& q = p[k];
      if (trail) {
        int n = std::min(q.tn, 120);
        for (int i = 1; i < n; i++) {
          int a = (q.tn - n + i - 1) % 120, b = (q.tn - n + i) % 120;
          cv.drawLine((int)q.tx[a], (int)q.ty[a], (int)q.tx[b], (int)q.ty[b], lerpc(T.bg0, q.c, i / (float)n));
        }
      }
      float x1 = 120 + sin(q.a1) * 26, y1 = 60 + cos(q.a1) * 26;
      float x2 = x1 + sin(q.a2) * 26, y2 = y1 + cos(q.a2) * 26;
      cv.drawWideLine(120, 60, x1, y1, 1.5f, T.grey);
      cv.drawWideLine(x1, y1, x2, y2, 1.5f, T.grey);
      cv.fillCircle((int)x1, (int)y1, 4, q.c);
      cv.fillCircle((int)x2, (int)y2, 5, q.c);
    }
    if (twin) {
      double dif = fabs(p[0].a2 - p[1].a2);
      char b[32]; snprintf(b, sizeof(b), "APART %.3f", dif);
      text(6, 16, b, dif > 0.5 ? T.pink : T.grey, 1, false);
    }
    text(234 - textW(g > 9 ? "EARTH" : g > 3 ? "MARS" : "MOON"), 16, g > 9 ? "EARTH" : g > 3 ? "MARS" : "MOON", T.dim, 1, false);
    hintBar({{"SPC", "RESTART"}, {"2", "TWIN"}, {"G", "GRAVITY"}, {"T", "TRAIL"}});
  }
};
App* appPendulum = new PendulumApp();

// =====================================================================================================
// VISUALIZER: BARS, RING, TUNNEL, WAVE. Source: the music player (if playing), else the microphone.
// =====================================================================================================
struct VisualizerApp : App {
  static constexpr int FN = 256, NB = 24;
  float* buf = nullptr;
  float bands[NB] = {}, pk[NB] = {}, bass = 0, energy = 0, hue = 0;
  int16_t s16[FN];
  int mode = 0;
  bool useMic = false;
  VisualizerApp() { name = "VISUALIZER"; }
  bool wantsAllKeys() override { return false; }
  void enter() override {
    buf = (float*)malloc(FN * 2 * sizeof(float));
    useMic = !(Music::active() && !Music::paused());
    if (useMic) Mic::start(16000);
  }
  void leave() override { if (useMic) Mic::stop(); free(buf); buf = nullptr; }
  bool key(const KeyEv& e) override {
    KeyCode k = e.nav();
    if (e.code == K_TAB || k == K_RIGHT || k == K_LEFT) { mode = (mode + (k == K_LEFT ? 3 : 1)) % 4; return true; }
    if (e.code == K_CHAR && tolower(e.ch) == 'm') {
      useMic = !useMic;
      if (useMic) { if (!Mic::start(16000)) useMic = false; } else Mic::stop();
      toast(useMic ? "SOURCE: MICROPHONE" : "SOURCE: MUSIC PLAYER", 900);
      return true;
    }
    if (e.code == K_CHAR && e.ch == ' ' && !useMic && Music::active()) { Music::pause(!Music::paused()); return true; }
    return false;
  }
  void tick() override {
    if (!buf) return;
    if (useMic) Mic::latest(s16, FN); else Audio::getScope(s16, FN, true);
    float* re = buf; float* im = buf + FN;
    for (int i = 0; i < FN; i++) { float w = 0.5f - 0.5f * cosf(2 * PI * i / (FN - 1)); re[i] = s16[i] * w / 32768.f; im[i] = 0; }
    fft(re, im, FN);
    float e = 0;
    for (int b = 0; b < NB; b++) {
      int k0 = std::max(1, (int)(powf(FN / 2, b / (float)NB))), k1 = std::max(k0 + 1, (int)(powf(FN / 2, (b + 1) / (float)NB)));
      float s = 0;
      for (int k = k0; k < k1 && k < FN / 2; k++) s += re[k] * re[k] + im[k] * im[k];
      float v = constrain((10 * log10f(s / (k1 - k0) + 1e-9f) + 55) / 50.f, 0.f, 1.f);
      bands[b] = std::max(v, bands[b] * 0.82f);
      pk[b] = std::max(v, pk[b] - 0.012f);
      e += v;
    }
    energy = e / NB;
    bass += ((bands[0] + bands[1] + bands[2]) / 3 - bass) * 0.5f;
    hue += 0.002f + energy * 0.01f;
  }
  void draw() override {
    cv.fillRect(0, 13, 240, 122, RGB(3, 3, 12));
    uint32_t t = millis();
    if (mode == 0) {  // BARS with mirrored glow
      int bw = 240 / NB;
      for (int b = 0; b < NB; b++) {
        int h = (int)(bands[b] * 70);
        uint16_t c = hsv2(hue + b / (float)NB * 0.6f, 0.8f, 1);
        for (int y = 0; y < h; y += 3) cv.fillRect(b * bw + 1, 95 - y, bw - 2, 2, lerpc(c, T.white, y / 140.f));
        for (int y = 0; y < h / 3; y += 3) cv.fillRect(b * bw + 1, 98 + y, bw - 2, 1, lerpc(c, T.bg0, 0.6f + y / 60.f));
        cv.drawFastHLine(b * bw + 1, 95 - (int)(pk[b] * 70), bw - 2, T.white);
      }
    } else if (mode == 1) {  // RING
      int cx = 120, cy = 74;
      float r0 = 18 + bass * 18;
      for (int b = 0; b < NB * 2; b++) {
        float a = b / (float)(NB * 2) * 2 * PI + t / 3000.f;
        float v = bands[b < NB ? b : NB * 2 - 1 - b];
        float r1 = r0 + v * 38;
        cv.drawLine(cx + cosf(a) * r0, cy + sinf(a) * r0, cx + cosf(a) * r1, cy + sinf(a) * r1, hsv2(hue + b / (float)(NB * 2), 0.8f, 1));
      }
      cv.fillCircle(cx, cy, (int)(r0 - 4), lerpc(T.bg0, hsv2(hue + 0.5f, 0.7f, 1), 0.3f + bass * 0.5f));
    } else if (mode == 2) {  // TUNNEL: rings rush at you, faster with the beat
      static float z = 0; z += 0.02f + bass * 0.12f;
      for (int i = 8; i >= 1; i--) {
        float d = i - fmodf(z, 1.f);
        int r = (int)(120 / d);
        if (r > 160) continue;
        int ox = (int)(sinf(t / 900.f + i) * 12 * bass), oy = (int)(cosf(t / 700.f + i) * 8 * bass);
        uint16_t c = hsv2(hue + i * 0.08f, 0.8f, std::min(1.f, 1.6f / d));
        cv.drawRect(120 - r + ox, 74 - r * 2 / 3 + oy, r * 2, r * 4 / 3, c);
        cv.drawRect(121 - r + ox, 75 - r * 2 / 3 + oy, r * 2 - 2, r * 4 / 3 - 2, c);
      }
    } else {  // WAVE: oscilloscope with afterglow layers
      for (int l = 2; l >= 0; l--) {
        int py = 74;
        for (int x = 0; x < 240; x++) {
          int y = 74 + s16[(x + l * 7) % FN] * 50 / 32768;
          y = constrain(y, 14, 134);
          if (x) cv.drawLine(x - 1, py, x, y, l ? lerpc(T.bg0, hsv2(hue, 0.8f, 1), 0.3f / l) : hsv2(hue, 0.6f, 1));
          py = y;
        }
      }
    }
    static const char* MN[4] = {"BARS", "RING", "TUNNEL", "WAVE"};
    char b[40]; snprintf(b, sizeof(b), "VISUALIZER  %s", MN[mode]);
    statusBar(b, T.pink);
    if (useMic && !Mic::active()) textC(120, 60, "NO MICROPHONE", T.red, 1, false);
    if (!useMic && !Music::active()) textC(120, 60, "PLAY A SONG IN MUSIC (OR M = MIC)", T.grey, 1, true);
    hintBar({{"<>", "STYLE"}, {"M", useMic ? "USE MUSIC" : "USE MIC"}, {"ESC", "BACK"}});
  }
};
App* appVisualizer = new VisualizerApp();
