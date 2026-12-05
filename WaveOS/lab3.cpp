// WAVE OS - LAB: SLITS, the slit experiment (Young's double slit and friends).
// A ripple tank: a plane wave hits a wall with 1-10 slits, every point of every slit sends out a circular wave
// (Huygens) and where they meet they add up or cancel. The screen on the right shows the light that lands
// there. PARTICLES fires single photons / electrons that land one by one with the same odds, so the stripes
// build up dot by dot; the DETECTOR (which slit?) makes them vanish.
//
// Drawing: the waves are computed on a coarse grid as a slowly changing "envelope" U = field * e^(-ik r0)
// (r0 = distance from the middle of the slits). Every pixel then gets bilinear U times its own exact
// e^(i(k r0 - wt)), so the waves are sharp at full resolution while the grid stays small (5 KB).
#include "common.h"

namespace {
int16_t COS[256];  // 256 steps per turn; sin = COS[(i - 64) & 255]
void initCos() { if (!COS[0]) for (int i = 0; i < 256; i++) COS[i] = (int16_t)lroundf(cosf(i * 2 * PI / 256) * 32767); }

void wlRGB(float nm, float& r, float& g, float& b) {  // rough colour of light (0..1 per channel)
  r = g = b = 0;
  if (nm < 440) { r = (440 - nm) / 60 * 0.6f; b = 1; }
  else if (nm < 490) { g = (nm - 440) / 50; b = 1; }
  else if (nm < 510) { g = 1; b = (510 - nm) / 20; }
  else if (nm < 580) { r = (nm - 510) / 70; g = 1; }
  else if (nm < 645) { r = 1; g = (645 - nm) / 65; }
  else r = 1;
}
inline uint16_t rgb(float r, float g, float b) {
  auto c = [](float v) { return (int)(v < 0 ? 0 : v > 1 ? 255 : v * 255); };
  return RGB(c(r), c(g), c(b));
}
inline uint16_t sw(uint16_t c) { return (uint16_t)((c >> 8) | (c << 8)); }  // the sprite stores RGB565 byte-swapped
}  // namespace

struct SlitApp : App {
  // ---- layout (pixels)
  static constexpr int FY = 24, FH = 101, YC = FY + FH / 2;  // field rows 24..124 (the slim bar above shows the setting)
  static constexpr int BX = 30;                              // the wall (3 px wide)
  static constexpr int X0 = 33, CS = 3;                      // grid right of the wall, a point every 3 px
  static constexpr int PX = 200;                             // right panel: screen band + graph
  static constexpr int GC = (PX - X0) / CS + 2, GR = FH / CS + 2;
  // ---- settings
  enum { S_SLITS, S_WIDTH, S_GAP, S_COLOR, S_SOURCE, S_SCREEN, S_VIEW, S_DET, S_CLOSE, S_PHASE, S_MAP, S_CONTRAST, S_SPEED, S_GRAPH, S_PRESET, S_N };
  enum { V_WAVES, V_BRIGHT, V_PARTICLES };
  enum { M_LIGHT, M_HEAT, M_ICE, M_MONO, M_N };
  int n = 2, a = 5, d = 26, nm = 530, src = 0, scr = 190, view = V_WAVES, closed = 0, phase = 0, cmap = M_LIGHT, contrast = 3, speed = 2, preset = 0;
  bool det = false, graph = true;
  // ---- state
  int8_t* U = nullptr;        // envelope grid: re, im per point (GC x GR each)
  uint8_t I[FH];              // brightness on the screen per row (0..255)
  uint16_t col[FH];           // and its colour
  uint16_t hist[FH], cdf[FH];
  uint32_t hits = 0;
  struct Dot { uint8_t x, y; };
  Dot* dots = nullptr; static constexpr int NDOTS = 700; int nd = 0;
  struct Fly { float x, y, ty; int slit; bool on; } fly[6] = {};
  uint16_t pal[64];           // byte-swapped, dark -> bright
  bool dirty = true, menu = false, paused = false, help = false;
  int sel = 0, top = 0;
  uint32_t changed = 0, last = 0, flash = 0, infoT = 0;
  float t = 0, acc = 0, k256 = 1;
  int detSlit = 0;

  SlitApp() { name = "SLITS"; }
  const char* saveKey() override { return "slits2"; }
  void persist(Persist& p) override {
    p.io(n); p.io(a); p.io(d); p.io(nm); p.io(src); p.io(scr); p.io(view); p.io(closed); p.io(phase); p.io(cmap);
    p.io(contrast); p.io(speed); p.io(preset); p.io(det); p.io(graph);
    if (p.loading) clampAll();
  }
  void enter() override {
    initCos(); help = false; menu = false; dirty = true; last = millis(); infoT = millis();
    if (!U) U = (int8_t*)malloc(GC * GR * 2);
    if (!dots) dots = (Dot*)malloc(NDOTS * sizeof(Dot));
    clearHits();
  }
  void leave() override { free(U); U = nullptr; free(dots); dots = nullptr; }

  // ---- physics helpers
  float lpx(float wl) const { return src == 2 ? 9.f : wl / 42.f; }  // wavelength in pixels (ripple tank scale)
  float waveNm() const { return src == 1 ? 550.f : nm; }
  uint16_t lightCol() const {
    if (src == 2) return RGB(90, 230, 255);
    if (src == 1) return RGB(240, 240, 235);
    float r, g, b; wlRGB(nm, r, g, b); return rgb(r, g, b);
  }
  float slitY(int i) const { return YC + (i - (n - 1) / 2.f) * d; }
  bool open(int s) const { return closed != s + 1; }
  void clampAll() {
    n = constrain(n, 1, 10); a = constrain(a, 2, 30); nm = constrain(nm, 400, 700); src = constrain(src, 0, 2);
    scr = constrain(scr, 110, 194); view = constrain(view, 0, 2); cmap = constrain(cmap, 0, M_N - 1);
    contrast = constrain(contrast, 1, 5); speed = constrain(speed, 0, 4); phase = ((phase % 360) + 360) % 360;
    preset = constrain(preset, 0, NPRESET - 1);
    if (closed > n) closed = 0;
    if (n > 1) {
      int dmax = (FH - 8 - a) / (n - 1);
      if (dmax < a + 2) { a = std::max(2, (FH - 8) / n - 2); dmax = (FH - 8 - a) / (n - 1); }
      d = constrain(d, a + 2, dmax);
    }
  }
  // complex field at (x, y): Huygens points across each open slit
  void field(float x, float y, float wl, int only, int pts, float& re, float& im) const {
    re = im = 0;
    float k = 256.f / wl;
    int ps = phase * 256 / 360;
    for (int s = 0; s < n; s++) {
      if (!open(s) || (only >= 0 && s != only)) continue;
      float c = slitY(s);
      for (int j = 0; j < pts; j++) {
        float sy = c - a / 2.f + (j + 0.5f) * a / pts;
        float dx = x - BX, dy = y - sy, r = sqrtf(dx * dx + dy * dy);
        if (r < 1) r = 1;
        float w = (0.5f + 0.5f * dx / r) / sqrtf(r);
        int ph = ((int)(r * k) + s * ps) & 255;
        re += w * COS[ph]; im += w * COS[(ph - 64) & 255];
      }
    }
    re /= pts * 32767.f; im /= pts * 32767.f;
  }
  int openCount() const { int c = 0; for (int s = 0; s < n; s++) c += open(s); return std::max(1, c); }
  int ptsPer(int maxTerms) const { return constrain(a / 3 + 1, 1, std::max(1, maxTerms / n)); }

  void recompute() {
    dirty = false;
    // the screen (white light: seven colours added up)
    int pts = ptsPer(48);
    static float acc3[FH][3];
    memset(acc3, 0, sizeof(acc3));
    static const float WHITE[] = {420, 460, 500, 540, 580, 620, 660};
    int nw = src == 1 ? 7 : 1;
    for (int w = 0; w < nw; w++) {
      float lam = src == 1 ? WHITE[w] : waveNm(), cr = 0.35f, cg = 0.9f, cb = 1;
      if (src != 2) wlRGB(lam, cr, cg, cb);
      for (int y = 0; y < FH; y++) {
        float in = 0, re, im;
        if (det) { for (int s = 0; s < n; s++) if (open(s)) { field(scr, FY + y + 0.5f, lpx(lam), s, pts, re, im); in += re * re + im * im; } }
        else { field(scr, FY + y + 0.5f, lpx(lam), -1, pts, re, im); in = re * re + im * im; }
        acc3[y][0] += in * cr; acc3[y][1] += in * cg; acc3[y][2] += in * cb;
      }
    }
    float mx = 1e-12f;
    for (int y = 0; y < FH; y++) mx = std::max(mx, std::max(acc3[y][0], std::max(acc3[y][1], acc3[y][2])));
    uint32_t sum = 0;
    for (int y = 0; y < FH; y++) {
      float r = acc3[y][0] / mx, g = acc3[y][1] / mx, b = acc3[y][2] / mx;
      I[y] = (uint8_t)(std::max(r, std::max(g, b)) * 255);
      if (src == 1) { float e = 1.3f; col[y] = rgb(sqrtf(r) * e, sqrtf(g) * e, sqrtf(b) * e); }
      else col[y] = lerpc(RGB(5, 6, 9), lightCol(), powf(I[y] / 255.f, 0.7f));
      sum += I[y] + 1;
      cdf[y] = (uint16_t)std::min<uint32_t>(65535, sum);
    }
    for (int y = 0; y < FH; y++) cdf[y] = (uint16_t)((uint32_t)cdf[y] * 65535 / cdf[FH - 1]);
    computeGrid();
    makePalette();
  }
  void computeGrid() {
    if (!U) return;
    float wl = lpx(waveNm());
    k256 = 256.f / wl;
    int pts = ptsPer(14);
    float norm = 1.f / openCount();
    int8_t* R = U; int8_t* M = U + GC * GR;
    for (int gy = 0; gy < GR; gy++)
      for (int gx = 0; gx < GC; gx++) {
        float x = X0 + gx * CS, y = FY + gy * CS, re, im;
        field(x, y, wl, det ? detSlit : -1, pts, re, im);
        // remove the carrier e^(ik r0) and the 1/sqrt(r) fade, so what is left changes slowly
        float dx = x - BX, dy = y - YC, r0 = sqrtf(dx * dx + dy * dy);
        int p = (int)(r0 * k256) & 255;
        float c = COS[p] / 32767.f, s = COS[(p - 64) & 255] / 32767.f;
        float g = sqrtf(r0 + 3) * norm * 120;
        float er = (re * c + im * s) * g, ei = (im * c - re * s) * g;
        R[gy * GC + gx] = (int8_t)constrain((int)er, -127, 127);
        M[gy * GC + gx] = (int8_t)constrain((int)ei, -127, 127);
      }
  }
  void makePalette() {
    uint16_t lc = lightCol();
    for (int i = 0; i < 64; i++) {
      float v = i / 63.f;
      uint16_t c;
      switch (cmap) {
        case M_HEAT: c = v < 0.33f ? lerpc(RGB(4, 2, 6), RGB(170, 20, 10), v * 3) : v < 0.66f ? lerpc(RGB(170, 20, 10), RGB(255, 150, 0), (v - 0.33f) * 3) : lerpc(RGB(255, 150, 0), RGB(255, 255, 220), (v - 0.66f) * 3); break;
        case M_ICE: c = v < 0.5f ? lerpc(RGB(2, 4, 10), RGB(20, 70, 200), v * 2) : lerpc(RGB(20, 70, 200), RGB(210, 250, 255), (v - 0.5f) * 2); break;
        case M_MONO: c = lerpc(RGB(4, 4, 6), RGB(245, 245, 245), v); break;
        default: c = v < 0.8f ? lerpc(RGB(3, 4, 8), lc, powf(v / 0.8f, 1.3f)) : lerpc(lc, RGB(255, 255, 255), (v - 0.8f) / 0.2f * 0.6f); break;
      }
      pal[i] = sw(c);
    }
  }
  void clearHits() { memset(hist, 0, sizeof(hist)); hits = 0; nd = 0; for (auto& f : fly) f.on = false; }
  void touch() { clampAll(); dirty = true; changed = millis(); clearHits(); stateDirty = true; infoT = millis(); }

  // ---- particles
  int pickRow() {
    uint16_t r = random(65536);
    int lo = 0, hi = FH - 1;
    while (lo < hi) { int m = (lo + hi) / 2; if (cdf[m] < r) lo = m + 1; else hi = m; }
    return lo;
  }
  void land(int y) {
    hist[y]++; hits++;
    if (dots) { Dot& p = dots[nd % NDOTS]; nd++; p.x = random(18); p.y = y; }
  }
  void launch() {
    int s = random(n);
    for (int tries = 0; tries < 10 && !open(s); tries++) s = random(n);
    for (auto& f : fly) if (!f.on) { f = {0, (float)YC, (float)pickRow(), s, true}; return; }
  }

  // ---- settings
  static constexpr int NPRESET = 8;
  const char* setName(int s) const {
    static const char* N[S_N] = {"SLITS", "SLIT WIDTH", "GAP", "COLOR", "SOURCE", "SCREEN AT", "VIEW", "DETECTOR", "CLOSE SLIT",
                                 "PHASE STEP", "COLOR MAP", "CONTRAST", "SPEED", "GRAPH", "PRESET"};
    return N[s];
  }
  static const char* presetName(int i) {
    static const char* P[NPRESET] = {"YOUNG", "SINGLE SLIT", "GRATING", "WHITE LIGHT", "ELECTRONS", "WHICH PATH", "BEAM STEER", "ONE CLOSED"};
    return P[i];
  }
  void setValue(int s, char* b, int sz) const {
    static const char* SRC[] = {"LASER", "WHITE", "ELECTRON"};
    static const char* VW[] = {"WAVES", "BRIGHT", "PARTICLES"};
    static const char* MP[] = {"LIGHT", "HEAT", "ICE", "MONO"};
    switch (s) {
      case S_SLITS: snprintf(b, sz, "%d", n); break;
      case S_WIDTH: snprintf(b, sz, "%d", a); break;
      case S_GAP: if (n > 1) snprintf(b, sz, "%d", d); else snprintf(b, sz, "-"); break;
      case S_COLOR: if (src == 0) snprintf(b, sz, "%d NM", nm); else snprintf(b, sz, "-"); break;
      case S_SOURCE: snprintf(b, sz, "%s", SRC[src]); break;
      case S_SCREEN: snprintf(b, sz, "%d", scr - BX); break;
      case S_VIEW: snprintf(b, sz, "%s", VW[view]); break;
      case S_DET: snprintf(b, sz, "%s", det ? "ON" : "OFF"); break;
      case S_CLOSE: if (closed) snprintf(b, sz, "#%d", closed); else snprintf(b, sz, "NONE"); break;
      case S_PHASE: snprintf(b, sz, "%d DEG", phase); break;
      case S_MAP: snprintf(b, sz, "%s", MP[cmap]); break;
      case S_CONTRAST: snprintf(b, sz, "%d", contrast); break;
      case S_SPEED: snprintf(b, sz, "%d", speed + 1); break;
      case S_GRAPH: snprintf(b, sz, "%s", graph ? "ON" : "OFF"); break;
      default: snprintf(b, sz, "%s", presetName(preset)); break;
    }
  }
  void change(int s, int dir) {
    sel = s; infoT = millis();
    switch (s) {
      case S_SLITS: n += dir; break;
      case S_WIDTH: a += dir; break;
      case S_GAP: d += dir * 2; break;
      case S_COLOR: nm += dir * 10; src = 0; break;
      case S_SOURCE: src = (src + 3 + dir) % 3; break;
      case S_SCREEN: scr += dir * 6; break;
      case S_VIEW: view = (view + 3 + dir) % 3; break;
      case S_DET: det = !det; if (det) Trophy::unlock("WAVE OR PARTICLE"); break;
      case S_CLOSE: closed = (closed + n + 1 + dir) % (n + 1); break;
      case S_PHASE: phase += dir * 15; break;
      case S_MAP: cmap = (cmap + M_N + dir) % M_N; makePalette(); stateDirty = true; return;   // no new physics
      case S_CONTRAST: contrast += dir; clampAll(); stateDirty = true; return;
      case S_SPEED: speed += dir; clampAll(); stateDirty = true; return;
      case S_GRAPH: graph = !graph; stateDirty = true; return;
      default: preset = (preset + NPRESET + dir) % NPRESET; applyPreset(); return;
    }
    touch();
  }
  void applyPreset() {
    det = false; closed = 0; phase = 0; view = V_WAVES; scr = 190; src = 0;
    switch (preset) {
      case 0: n = 2; a = 4; d = 24; nm = 530; break;
      case 1: n = 1; a = 26; nm = 640; break;
      case 2: n = 8; a = 3; d = 12; nm = 470; break;
      case 3: n = 2; a = 4; d = 22; src = 1; break;
      case 4: n = 2; a = 4; d = 24; src = 2; view = V_PARTICLES; break;
      case 5: n = 2; a = 4; d = 24; src = 2; view = V_PARTICLES; det = true; Trophy::unlock("WAVE OR PARTICLE"); break;
      case 6: n = 6; a = 3; d = 14; nm = 600; phase = 90; break;
      case 7: n = 2; a = 4; d = 24; nm = 530; closed = 2; break;
    }
    touch();
    toast(presetName(preset), 900);
  }
  bool key(const KeyEv& e) override {
    if (help) { help = false; return true; }
    KeyCode k = e.nav();
    if (e.code == K_TAB) { menu = !menu; return true; }
    if (menu) {
      if (e.code == K_ESC || e.code == K_ENTER) { menu = false; return true; }
      if (k == K_UP) { sel = (sel + S_N - 1) % S_N; return true; }
      if (k == K_DOWN) { sel = (sel + 1) % S_N; return true; }
      if (k == K_LEFT || k == K_RIGHT) { change(sel, k == K_RIGHT ? 1 : -1); return true; }
    } else {
      if (k == K_LEFT || k == K_RIGHT) { change(sel, k == K_RIGHT ? 1 : -1); return true; }   // the last setting
      if (k == K_UP || k == K_DOWN) { sel = (sel + (k == K_DOWN ? 1 : S_N - 1)) % S_N; infoT = millis(); return true; }
      if (e.code == K_ENTER) { change(S_PRESET, 1); return true; }
    }
    if (e.code != K_CHAR) return menu;
    char c = tolower(e.ch);
    if (c >= '0' && c <= '9') { n = c == '0' ? 10 : c - '0'; sel = S_SLITS; touch(); return true; }
    if (c == 'v') { change(S_VIEW, 1); return true; }
    if (c == 'd') { change(S_DET, 1); return true; }
    if (c == 'w') { change(S_SOURCE, 1); return true; }
    if (c == 'c') { change(S_MAP, 1); return true; }
    if (c == 'x') { change(S_CLOSE, 1); return true; }
    if (c == 'g') { change(S_GRAPH, 1); return true; }
    if (c == 'p') { change(S_PRESET, 1); return true; }
    if (c == ' ') { if (view == V_PARTICLES) clearHits(); else paused = !paused; return true; }
    if (c == '?') { help = true; return true; }
    return menu;
  }

  // ---- frame
  void tick() override {
    float dt = std::min(0.05f, (millis() - last) / 1000.f); last = millis();
    if (dirty && millis() - changed > 80) recompute();
    if (!paused) t += dt * (50 + speed * 45);  // 256 = one wavelength
    if (det && view != V_PARTICLES && millis() - flash > 1400) {  // waves + detector: one slit at a time
      flash = millis(); int s = random(n); for (int i = 0; i < 10 && !open(s); i++) s = random(n); detSlit = s; computeGrid();
    }
    if (view == V_PARTICLES && !dirty) {
      float v = 110 + speed * 45;
      for (auto& f : fly) {
        if (!f.on) continue;
        float ox = f.x;
        f.x += v * dt;
        if (f.x < BX) f.y += (slitY(f.slit) - f.y) * std::min(1.f, v * dt / std::max(1.f, BX - f.x));
        if (ox < BX && f.x >= BX) { f.y = slitY(f.slit); if (det) { flash = millis(); detSlit = f.slit; } }
        if (f.x >= BX) f.y += (FY + f.ty - f.y) * std::min(1.f, v * dt / std::max(1.f, scr - f.x));
        if (f.x >= scr) { land((int)f.ty); f.on = false; }
      }
      acc += dt * (3 + speed * speed * 8);
      while (acc >= 1) { acc -= 1; if (random(4) == 0) launch(); else land(pickRow()); }
    }
  }
  void drawField(uint16_t* fb) {
    int it = (int)t & 255;
    bool waves = view == V_WAVES;
    int gq = (int)((0.55f + contrast * 0.22f) * 256);
    const int8_t* R = U; const int8_t* M = U + GC * GR;
    // incoming plane wave (dimmer, so the slits' waves are the main thing)
    for (int x = 0; x < BX - 1; x++) {
      int v = view == V_PARTICLES ? 1 : waves ? 5 + (COS[((int)(x * k256) - it) & 255] + 32767) * 20 / 65534 : 14;
      uint16_t c = pal[v];
      for (int y = FY; y < FY + FH; y++) fb[y * 240 + x] = c;
    }
    // behind the wall: bilinear envelope x the exact carrier, per pixel
    int x1 = std::min(scr, PX - 4);
    for (int y = FY; y < FY + FH; y++) {
      int fy = (y - FY) * 256 / CS, gy = fy >> 8, wy = fy & 255;
      float dy = y - YC, dy2 = dy * dy;
      uint16_t* row = fb + y * 240;
      const int8_t *r0 = R + gy * GC, *r1 = r0 + GC, *m0 = M + gy * GC, *m1 = m0 + GC;
      for (int x = X0; x < x1; x++) {
        int fx = (x - X0) * 256 / CS, gx = fx >> 8, wx = fx & 255;
        int ra = r0[gx] * (256 - wx) + r0[gx + 1] * wx, rb = r1[gx] * (256 - wx) + r1[gx + 1] * wx;
        int ma = m0[gx] * (256 - wx) + m0[gx + 1] * wx, mb = m1[gx] * (256 - wx) + m1[gx + 1] * wx;
        int re = (ra * (256 - wy) + rb * wy) >> 16, im = (ma * (256 - wy) + mb * wy) >> 16;  // -127..127
        int v;
        if (waves) {
          float dx = x - BX;
          int p = ((int)(sqrtf(dx * dx + dy2) * k256) - it) & 255;
          int val = (re * COS[p] - im * COS[(p - 64) & 255]) >> 15;               // Re(U e^ip)
          int ar = abs(re), ai = abs(im);
          int mag = std::max(ar, ai) + (std::min(ar, ai) * 3 >> 3);             // |U| (close enough)
          v = ((mag + val) * gq) >> 10;                                         // envelope x crest: nodes stay dark
        } else {
          int ar = abs(re), ai = abs(im);
          int mag = std::max(ar, ai) + (std::min(ar, ai) * 3 >> 3);
          v = (mag * mag / 127 + mag) * gq >> (view == V_PARTICLES ? 12 : 10);   // brightness (time average), weak fringes still show
        }
        row[x] = pal[v > 63 ? 63 : v < 0 ? 0 : v];
      }
      for (int x = x1; x < PX - 3; x++) row[x] = pal[0];
    }
  }
  void draw() override {
    cv.fillScreen(T.bg0);
    statusBar("SLITS", T.pink);
    uint16_t* fb = (uint16_t*)cv.getBuffer();
    if (!U || !dots || !fb) { textC(120, 60, "NOT ENOUGH MEMORY", T.red, 1, false); hintBar({{"ESC", "BACK"}}); return; }
    if (dirty) recompute();
    drawField(fb);
    uint16_t lc = lightCol();
    // particles in flight
    if (view == V_PARTICLES) {
      cv.fillRoundRect(0, YC - 6, 8, 12, 2, T.grey);
      for (auto& f : fly) if (f.on) {
        cv.drawFastHLine((int)f.x - 8, (int)f.y, 6, lerpc(T.bg0, lc, 0.35f));
        cv.fillCircle((int)f.x, (int)f.y, 2, lc);
      }
    }
    // the wall
    uint16_t wall = RGB(150, 155, 170);
    cv.fillRect(BX - 1, FY, 3, FH, wall);
    for (int s = 0; s < n; s++) {
      int y0 = (int)lroundf(slitY(s) - a / 2.f);
      if (!open(s)) { cv.fillRect(BX - 2, y0, 5, a, T.red); continue; }      // a closed slit (red cover)
      cv.fillRect(BX - 1, y0, 3, a, lerpc(T.bg0, lc, 0.5f));
      if (det) cv.fillRoundRect(BX + 3, y0 - 4, 5, 4, 1, s == detSlit && millis() - flash < 250 ? T.yel : T.pink);
    }
    // the screen line
    if (scr < PX - 4) cv.fillRect(scr, FY, 2, FH, RGB(225, 225, 230));
    // right panel: the light on the screen, and (GRAPH) how bright, as a curve
    cv.fillRect(PX - 3, FY, 240 - PX + 3, FH, T.bg0);
    int bw = graph ? 14 : 38;
    if (view != V_PARTICLES) {
      for (int y = 0; y < FH; y++) cv.drawFastHLine(PX, FY + y, bw, col[y]);
    } else {
      int m = std::min(nd, NDOTS);
      for (int i = 0; i < m; i++) cv.drawPixel(PX + dots[i].x * bw / 18, FY + dots[i].y, lc);
    }
    if (graph) {
      int gx = PX + bw + 2, gw = 239 - gx;
      cv.drawFastVLine(gx - 1, FY, FH, T.edge);
      uint16_t hm = 1;
      if (view == V_PARTICLES) for (int y = 0; y < FH; y++) hm = std::max(hm, hist[y]);
      int prev = -1;
      for (int y = 0; y < FH; y++) {
        int w = view == V_PARTICLES ? hist[y] * gw / hm : I[y] * gw / 255;
        if (w) cv.drawFastHLine(gx, FY + y, w, lerpc(T.bg0, src == 1 ? col[y] : lc, view == V_PARTICLES ? 0.75f : 0.35f));
        if (prev >= 0 && view != V_PARTICLES) cv.drawFastHLine(gx + std::min(w, prev), FY + y, abs(w - prev) + 1, T.white);
        prev = w;
      }
    }
    // the slim bar on top (y 12..23): which setting the arrows change, all normal-size text inside the bar
    {
      cv.fillRect(0, 12, 240, FY - 12, T.bg1);
      cv.drawFastHLine(0, FY - 1, 240, T.pink);
      char v[20]; setValue(sel, v, sizeof(v));
      const char* VW[] = {"WAVES", "BRIGHT", "PARTICLES"};
      char r[24];
      if (view == V_PARTICLES) snprintf(r, sizeof(r), "%lu HITS", (unsigned long)hits);
      else snprintf(r, sizeof(r), "%s%s", paused ? "PAUSED" : VW[view], det ? " +DET" : "");
      int y = 14;                                                // 8 px text in the 11 px bar
      int x = text(4, y, setName(sel), T.white, 1, false) + 5;
      cv.fillTriangle(x, y + 3, x + 3, y, x + 3, y + 6, T.yel);
      x = text(x + 6, y, v, T.yel, 1, false) + 2;
      cv.fillTriangle(x + 3, y + 3, x, y, x, y + 6, T.yel);
      int right = 236 - textW(r);
      if (x + 10 <= right) text(right, y, r, det ? T.pink : T.cyan, 1, false);
    }
    if (menu) { drawMenu(); hintBar({{"^v", "PICK"}, {"<>", "CHANGE"}, {"TAB", "CLOSE"}}); }
    else hintBar({{"TAB", "MENU"}, {"^v", "SETTING"}, {"<>", "CHANGE"}, {"?", "KEYS"}});
    if (help) helpOverlay("SLITS", {"TAB  ALL SETTINGS (15)", "^v PICK A SETTING, <> CHANGE IT", "0-9  NUMBER OF SLITS (0 = 10)",
                                    "V VIEW  W SOURCE  C COLORS", "D DETECTOR  X CLOSE A SLIT  G GRAPH", "OK/P PRESETS  SPACE PAUSE / CLEAR"});
  }
  void drawMenu() {  // full width, solid, one setting per row
    const int ROWH = 12, VIS = 9, Y0 = 13;
    if (sel < top) top = sel;
    if (sel >= top + VIS) top = sel - VIS + 1;
    cv.fillRect(0, 12, 240, 113, T.bg0);
    for (int i = 0; i < VIS && top + i < S_N; i++) {
      int s = top + i, y = Y0 + i * ROWH;
      bool on = s == sel;
      char v[20]; setValue(s, v, sizeof(v));
      if (on) {
        cv.fillRect(0, y, 240, ROWH - 1, T.yel);
        text(8, y + 2, setName(s), T.bg0, 1, false);
        char b[28]; snprintf(b, sizeof(b), "< %s >", v);
        text(232 - textW(b), y + 2, b, T.bg0, 1, false);
      } else {
        text(8, y + 2, setName(s), T.white, 1, false);
        text(232 - textW(v), y + 2, v, T.yel, 1, false);
        cv.drawFastHLine(4, y + ROWH - 1, 232, T.bg1);
      }
    }
    char b[12]; snprintf(b, sizeof(b), "%d/%d", sel + 1, (int)S_N);
    if (top > 0) cv.fillTriangle(120, 12, 116, 15, 124, 15, T.white);
    if (top + VIS < S_N) cv.fillTriangle(120, 124, 116, 121, 124, 121, T.white);
  }
};
App* appSlits = new SlitApp();
