// WAVE OS - LAB: interactive visual toys
//   FIREWORKS  every key launches a rocket from its spot on the keyboard; SPACE = big finale
//   SAND       falling-sand physics: sand, water, stone, fire, plants; tilt the Cardputer to change gravity
//   FRACTAL    Mandelbrot / Julia explorer: move, zoom, change colours
//   LAVA       a lava lamp (metaballs) in the theme colours, relaxing to watch
//   SHAPES     3D wireframe shapes; spin them with the arrows or by tilting the Cardputer
#include "common.h"
#include "audio.h"

// solid block straight into the frame buffer (thousands of small fillRect calls were the slow part)
static inline void blk(int x, int y, int w, int h, uint16_t c) {
  uint16_t* b = (uint16_t*)cv.getBuffer();
  if (!b) { cv.fillRect(x, y, w, h, c); return; }
  if (x < 0) { w += x; x = 0; } if (y < 0) { h += y; y = 0; }
  if (x + w > 240) w = 240 - x; if (y + h > 135) h = 135 - y;
  if (w <= 0 || h <= 0) return;
  uint16_t sc = (uint16_t)((c >> 8) | (c << 8));  // the sprite stores RGB565 byte-swapped
  for (int j = 0; j < h; j++) { uint16_t* r = b + (y + j) * 240 + x; for (int i = 0; i < w; i++) r[i] = sc; }
}
static inline uint16_t hsv(float h, float s, float v) {  // h 0..1
  h -= floorf(h); int i = (int)(h * 6); float f = h * 6 - i;
  float p = v * (1 - s), q = v * (1 - s * f), t = v * (1 - s * (1 - f)), r, g, b;
  switch (i % 6) { case 0: r = v, g = t, b = p; break; case 1: r = q, g = v, b = p; break; case 2: r = p, g = v, b = t; break;
                   case 3: r = p, g = q, b = v; break; case 4: r = t, g = p, b = v; break; default: r = v, g = p, b = q; }
  return RGB((uint8_t)(r * 255), (uint8_t)(g * 255), (uint8_t)(b * 255));
}

// =====================================================================================================
struct FireworksApp : App {
  struct P { float x, y, vx, vy; uint16_t c; int16_t life, max; uint8_t kind; };  // kind 0 spark, 1 rocket
  std::vector<P> ps;
  uint32_t lastT = 0, autoT = 0; bool autoOn = true; int launched = 0;
  FireworksApp() { name = "FIREWORKS"; }
  void enter() override { lastT = millis(); ps.reserve(400); }
  void leave() override { ps.clear(); ps.shrink_to_fit(); }
  bool wantsAllKeys() override { return true; }
  void rocket(float x, float hue) {
    if (ps.size() > 380) return;
    ps.push_back({x, 125, (float)random(-20, 20), -(float)(150 + random(60)), hsv(hue, 0.8f, 1), 0, (int16_t)(700 + random(400)), 1});
    launched++;
    if (launched >= 100) Trophy::unlock("PYROTECHNIC");
    Audio::blip(300 + random(200), 40, Audio::W_TRI, 0.12f);
  }
  void burst(const P& r) {
    int n = 40 + random(30), style = random(3);
    float hue = random(1000) / 1000.f;
    Audio::blip(90 + random(60), 120, Audio::W_SQUARE, 0.25f);
    for (int i = 0; i < n && ps.size() < 400; i++) {
      float a = random(6283) / 1000.f, sp = style == 0 ? 40 + random(60) : style == 1 ? 80 : 30 + random(90);
      uint16_t c = style == 2 ? hsv(hue + i * 0.02f, 0.7f, 1) : r.c;
      ps.push_back({r.x, r.y, cosf(a) * sp, sinf(a) * sp, c, 0, (int16_t)(900 + random(700)), 0});
    }
  }
  bool key(const KeyEv& e) override {
    if (e.code == K_ESC) return false;
    if (e.code == K_ENTER) { autoOn = !autoOn; toast(autoOn ? "AUTO SHOW ON" : "AUTO SHOW OFF", 800); return true; }
    if (e.code == K_CHAR && e.ch == ' ') { for (int i = 0; i < 8; i++) rocket(20 + i * 28, i / 8.f); return true; }
    if (e.code == K_CHAR) {  // where the key is on the keyboard = where the rocket starts
      static const char* rows[4] = {"1234567890-=", "qwertyuiop[]", "asdfghjkl;'", "zxcvbnm,./"};
      char c = tolower(e.ch);
      for (int r = 0; r < 4; r++) { const char* p = strchr(rows[r], c); if (p) { int i = p - rows[r], n = strlen(rows[r]); rocket(12 + i * 216.f / (n - 1), (r * 12 + i) / 48.f); return true; } }
      rocket(20 + random(200), random(100) / 100.f);
    }
    return true;
  }
  void tick() override {
    float dt = std::min(0.05f, (millis() - lastT) / 1000.f); lastT = millis();
    if (autoOn && millis() - autoT > 900) { autoT = millis(); rocket(30 + random(180), random(100) / 100.f); }
    for (size_t i = 0; i < ps.size(); i++) {
      P& p = ps[i];
      p.life += dt * 1000;
      p.vy += (p.kind ? 40 : 60) * dt; p.vx *= p.kind ? 1 : 0.985f; p.vy *= p.kind ? 1 : 0.985f;
      p.x += p.vx * dt; p.y += p.vy * dt;
      if (p.kind && (p.vy > -20 || p.life > p.max)) { P r = p; p.life = 32000; burst(r); }
    }
    ps.erase(std::remove_if(ps.begin(), ps.end(), [](const P& p) { return p.life >= p.max || p.y > 140; }), ps.end());
  }
  void draw() override {
    cv.fillSprite(T.bg0);
    for (int i = 0; i < 30; i++) cv.drawPixel((i * 97) % 240, 14 + (i * 53) % 90, T.dim);  // a few stars
    for (int x = 0; x < 240; x += 12) cv.fillRect(x, 125 - (x * 7 % 13), 12, 10 + (x * 7 % 13), T.bg1);  // city
    for (auto& p : ps) {
      float f = 1 - (float)p.life / p.max;
      int x = (int)p.x, y = (int)p.y;
      if (p.kind) { cv.drawFastVLine(x, y, 5, lerpc(T.bg0, T.yel, 0.7f)); cv.fillRect(x, y - 1, 2, 2, TFT_WHITE); continue; }
      uint16_t c = f > 0.85f ? lerpc(p.c, TFT_WHITE, (f - 0.85f) * 5) : lerpc(T.bg0, p.c, std::min(1.f, f * 2.2f));
      // a short trail behind each spark, then the spark itself
      int tx = x - (int)(p.vx * 0.03f), ty = y - (int)(p.vy * 0.03f);
      cv.drawLine(tx, ty, x, y, lerpc(T.bg0, p.c, f * 0.6f));
      if (f > 0.35f) cv.fillRect(x, y, 2, 2, c); else cv.drawPixel(x, y, c);
    }
    statusBar("FIREWORKS", T.pink);
    hintBar({{"A-Z", "LAUNCH"}, {"SPC", "FINALE"}, {"OK", autoOn ? "AUTO OFF" : "AUTO ON"}});
  }
};

// =====================================================================================================
struct SandApp : App {
  static constexpr int W = 120, H = 54, CS = 2, OY = 13;
  enum { EMPTY, SAND, WATER, STONE, FIRE, PLANT, SMOKE, NMAT };
  uint8_t* g = nullptr;
  int cx = 60, cy = 10, mat = SAND, brush = 2; bool pouring = false, tilt = false;
  uint32_t frame = 0;
  SandApp() { name = "SAND"; }
  void enter() override { if (!g) { g = (uint8_t*)calloc(W * H, 1); for (int x = 0; x < W; x++) g[(H - 1) * W + x] = STONE; } }
  void leave() override { free(g); g = nullptr; }  // 6.5 KB back for music
  bool wantsAllKeys() override { return false; }
  uint8_t& at(int x, int y) { return g[y * W + x]; }
  bool in(int x, int y) { return x >= 0 && x < W && y >= 0 && y < H; }
  void paint() {
    for (int dy = -brush; dy <= brush; dy++) for (int dx = -brush; dx <= brush; dx++) {
      int x = cx + dx, y = cy + dy;
      if (!in(x, y) || dx * dx + dy * dy > brush * brush) continue;
      if (mat == EMPTY || mat == STONE || !random(3)) at(x, y) = mat;
    }
  }
  bool key(const KeyEv& e) override {
    if (!g) return false;
    KeyCode k = e.nav();
    int st = e.rep ? 2 : 1;
    if (k == K_UP) { cy = std::max(0, cy - st); if (pouring) paint(); return true; }
    if (k == K_DOWN) { cy = std::min(H - 1, cy + st); if (pouring) paint(); return true; }
    if (k == K_LEFT) { cx = std::max(0, cx - st); if (pouring) paint(); return true; }
    if (k == K_RIGHT) { cx = std::min(W - 1, cx + st); if (pouring) paint(); return true; }
    if (e.code == K_ENTER || (e.code == K_CHAR && e.ch == ' ')) { paint(); return true; }
    if (e.code == K_TAB) { pouring = !pouring; toast(pouring ? "DRAW AS YOU MOVE" : "DRAW WITH SPACE", 800); return true; }
    if (e.code == K_BACK && e.fn) { memset(g, 0, W * H); for (int x = 0; x < W; x++) at(x, H - 1) = STONE; toast("CLEARED", 600); return true; }
    if (e.code != K_CHAR || e.fn) return false;
    if (e.ch >= '1' && e.ch <= '6') { static const int M[6] = {SAND, WATER, STONE, FIRE, PLANT, EMPTY}; mat = M[e.ch - '1']; return true; }
    if (e.is('t')) { float a, b, c; tilt = !tilt && imuAccel(a, b, c); toast(tilt ? "TILT GRAVITY ON" : "GRAVITY DOWN", 800); return true; }
    if (e.ch == '[') { brush = std::max(0, brush - 1); return true; }
    if (e.ch == ']') { brush = std::min(6, brush + 1); return true; }
    return false;
  }
  bool tryMove(int x, int y, int nx, int ny, bool swapLiquid) {
    if (!in(nx, ny)) return false;
    uint8_t& d = at(nx, ny);
    if (d == EMPTY || d == SMOKE || (swapLiquid && d == WATER)) { std::swap(at(x, y), d); at(nx, ny) |= 0x80; return true; }
    return false;
  }
  void tick() override {
    if (!g) return;
    frame++;
    int gx = 0, gy = 1;  // gravity direction
    if (tilt) { float ax, ay, az; if (imuAccel(ax, ay, az)) { float sx = cfg.rot == 3 ? -ax : ax; if (fabsf(sx) > 0.35f) gx = sx > 0 ? 1 : -1; gy = ay < -0.3f ? -1 : 1; } }
    for (int i = 0; i < W * H; i++) g[i] &= 0x7F;
    bool flip = frame & 1;
    for (int yy = 0; yy < H; yy++) {
      int y = gy > 0 ? H - 1 - yy : yy;
      for (int xx = 0; xx < W; xx++) {
        int x = flip ? xx : W - 1 - xx;
        uint8_t c = at(x, y);
        if (c & 0x80) continue;
        switch (c) {
          case SAND: {
            if (tryMove(x, y, x + gx, y + gy, true)) break;
            int s = random(2) ? 1 : -1;
            if (gx == 0) { if (!tryMove(x, y, x + s, y + gy, true)) tryMove(x, y, x - s, y + gy, true); }
            else { if (!tryMove(x, y, x + gx, y + s, true)) tryMove(x, y, x + gx, y - s, true); }
            break;
          }
          case WATER: {
            if (tryMove(x, y, x + gx, y + gy, false)) break;
            int s = random(2) ? 1 : -1;
            if (gx == 0) { if (tryMove(x, y, x + s, y + gy, false) || tryMove(x, y, x - s, y + gy, false)) break; if (!tryMove(x, y, x + s, y, false)) tryMove(x, y, x - s, y, false); }
            else { if (tryMove(x, y, x + gx, y + s, false) || tryMove(x, y, x + gx, y - s, false)) break; if (!tryMove(x, y, x, y + s, false)) tryMove(x, y, x, y - s, false); }
            break;
          }
          case FIRE: {
            for (int k = 0; k < 4; k++) { static const int D[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}}; int nx = x + D[k][0], ny = y + D[k][1];
              if (in(nx, ny) && (at(nx, ny) & 0x7F) == PLANT && random(3) == 0) at(nx, ny) = FIRE | 0x80;
              if (in(nx, ny) && (at(nx, ny) & 0x7F) == WATER) { at(x, y) = SMOKE | 0x80; break; } }
            if ((at(x, y) & 0x7F) == FIRE) { if (random(8) == 0) at(x, y) = SMOKE | 0x80; else tryMove(x, y, x + random(-1, 2), y - 1, false); }
            break;
          }
          case SMOKE: if (random(12) == 0) at(x, y) = EMPTY; else tryMove(x, y, x + random(-1, 2), y - 1, false); break;
          case PLANT:  // grows into touching water
            if (random(30) == 0) { int nx = x + random(-1, 2), ny = y - random(0, 2); if (in(nx, ny) && (at(nx, ny) & 0x7F) == WATER) at(nx, ny) = PLANT | 0x80; }
            break;
        }
      }
    }
  }
  uint16_t col(uint8_t c, int x, int y) {
    switch (c & 0x7F) {
      case SAND: return ((x * 7 + y * 13) % 5) ? RGB(230, 190, 100) : RGB(200, 160, 80);
      case WATER: return ((x + y + frame / 4) % 7) ? RGB(50, 120, 230) : RGB(90, 160, 255);
      case STONE: return ((x * 3 + y * 5) % 4) ? RGB(110, 110, 120) : RGB(90, 90, 100);
      case FIRE: return random(2) ? RGB(255, 140, 40) : RGB(255, 220, 80);
      case PLANT: return RGB(60, 200, 90);
      case SMOKE: return RGB(70, 70, 80);
    }
    return T.bg0;
  }
  void draw() override {
    cv.fillSprite(T.bg0);
    if (g) for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) { uint8_t c = g[y * W + x]; if (c) blk(x * CS, OY + y * CS, CS, CS, col(c, x, y)); }
    bool bl = (millis() / 250) % 2;
    cv.drawCircle(cx * CS, OY + cy * CS, std::max(2, brush * CS), bl ? T.white : T.grey);
    statusBar("SAND", T.yel);
    static const char* MN[6] = {"SAND", "WATER", "STONE", "FIRE", "PLANT", "ERASE"};
    static const int MI[6] = {SAND, WATER, STONE, FIRE, PLANT, EMPTY};
    for (int i = 0; i < 6; i++) {
      int x = 44 + i * 18; bool s = MI[i] == mat;
      cv.fillRect(x, 2, 6, 7, MI[i] == EMPTY ? T.dim : col(MI[i], 1, 1));
      if (s) frame_(x - 1, 1, 8, 9);
      char b[2] = {(char)('1' + i), 0}; text(x + 8, 2, b, s ? T.white : T.dim, 1, false);
    }
    hintBar({{"SPC", "POUR"}, {"1-6", MN[mat == EMPTY ? 5 : mat - 1]}, {"TAB", "DRAW"}, {"T", "TILT"}, {"[ ]", "SIZE"}});
  }
  void frame_(int x, int y, int w, int h) { ::frame(x, y, w, h, T.white); }
};

// =====================================================================================================
struct FractalApp : App {
  static constexpr int W = 120, H = 56;  // drawn as 2x2 blocks
  uint8_t* it = nullptr;
  double cx = -0.6, cy = 0, span = 3.2;   // width of the view in the complex plane
  bool julia = false; double jr = -0.8, ji = 0.156;
  int row = 0, pal = 0, maxIt = 64;
  FractalApp() { name = "FRACTAL"; }
  void enter() override { if (!it) it = (uint8_t*)calloc(W * H, 1); row = 0; }
  void leave() override { free(it); it = nullptr; }
  void restart() { row = 0; maxIt = std::min(250, 48 + (int)(-log2(span / 3.2) * 18)); }
  bool key(const KeyEv& e) override {
    KeyCode k = e.nav();
    double step = span / 8;
    if (k == K_LEFT) { cx -= step; restart(); return true; }
    if (k == K_RIGHT) { cx += step; restart(); return true; }
    if (k == K_UP) { cy -= step; restart(); return true; }
    if (k == K_DOWN) { cy += step; restart(); return true; }
    if (e.code != K_CHAR) return false;
    switch (tolower(e.ch)) {
      case '=': case '+': span /= 1.6; restart(); return true;
      case '-': case '_': span = std::min(6.0, span * 1.6); restart(); return true;
      case 'c': pal = (pal + 1) % 4; return true;
      case 'j': julia = !julia; if (julia) { jr = cx; ji = cy; cx = 0; cy = 0; span = 3.2; } else { cx = -0.6; cy = 0; span = 3.2; } restart(); toast(julia ? "JULIA OF THIS SPOT" : "MANDELBROT", 900); return true;
      case '0': if (julia) { cx = 0; cy = 0; } else { cx = -0.6; cy = 0; } span = 3.2; restart(); return true;
    }
    return false;
  }
  bool ownsPlusMinus() override { return true; }
  void tick() override {
    if (!it || row >= H) return;
    uint32_t t0 = millis();
    while (row < H && millis() - t0 < 12) {  // a few rows per frame: the screen stays responsive
      double y0 = cy + (row - H / 2) * span / W;
      for (int x = 0; x < W; x++) {
        double x0 = cx + (x - W / 2) * span / W;
        double zr = julia ? x0 : 0, zi = julia ? y0 : 0, cr = julia ? jr : x0, ci = julia ? ji : y0;
        int n = 0;
        while (n < maxIt && zr * zr + zi * zi < 4) { double t = zr * zr - zi * zi + cr; zi = 2 * zr * zi + ci; zr = t; n++; }
        it[row * W + x] = n >= maxIt ? 0 : 1 + n % 255;
      }
      row++;
    }
  }
  uint16_t color(uint8_t n) {
    if (!n) return T.bg0;
    float t = n / 32.f;
    switch (pal) {
      case 0: return hsv(0.55f + t * 0.5f, 0.75f, 1);
      case 1: return lerpc(lerpc(T.purpD, T.cyan, fmodf(t, 1)), T.white, fmodf(t * 3, 1) > 0.9f ? 0.5f : 0);
      case 2: { float f = fmodf(t, 1); return RGB((uint8_t)(255 * std::min(1.f, f * 3)), (uint8_t)(255 * std::max(0.f, f * 3 - 1) / 2), (uint8_t)(255 * std::max(0.f, f * 3 - 2))); }
      default: { int g = (int)(fmodf(t, 1) * 255); return RGB(g, g, g); }
    }
  }
  void draw() override {
    cv.fillSprite(T.bg0);
    if (it) {
      uint16_t lut[256]; for (int i = 0; i < 256; i++) lut[i] = color(i);  // colour per iteration count, once per frame
      for (int y = 0; y < std::min(row, H); y++) for (int x = 0; x < W; x++) blk(x * 2, 13 + y * 2, 2, 2, lut[it[y * W + x]]);
    }
    cv.drawFastHLine(116, 13 + H, 8, T.white); cv.drawFastVLine(120, 9 + H, 8, T.white);  // centre (zoom target)
    statusBar(julia ? "JULIA" : "FRACTAL", T.purp);
    char b[24]; snprintf(b, sizeof(b), "ZOOM X%.0f", 3.2 / span); text(4, 116, b, T.white, 1, true);
    if (row < H) cv.fillRect(0, 12, row * 240 / H, 1, T.cyan);
    hintBar({{"<>^v", "MOVE"}, {"=-", "ZOOM"}, {"C", "COLOUR"}, {"J", "JULIA"}, {"0", "RESET"}});
  }
};

// =====================================================================================================
struct LavaApp : App {
  struct B { float x, y, vx, vy, r; } b[7];
  int pal = 0; uint32_t lastT = 0;
  LavaApp() { name = "LAVA"; for (int i = 0; i < 7; i++) b[i] = {(float)random(20, 220), (float)random(20, 120), (float)random(-15, 15), (float)random(-20, 20), (float)random(14, 24)}; }
  void enter() override { lastT = millis(); }
  bool key(const KeyEv& e) override {
    if (e.is('c') || e.code == K_ENTER) { pal = (pal + 1) % 4; return true; }
    if (e.code == K_CHAR && e.ch == ' ') { for (auto& o : b) { o.vx += random(-30, 30); o.vy += random(-40, 40); } return true; }
    return false;
  }
  void tick() override {
    float dt = std::min(0.05f, (millis() - lastT) / 1000.f); lastT = millis();
    float ax = 0, ay = 0, az; imuAccel(ax, ay, az);
    for (auto& o : b) {
      o.vy += ((o.y > 70 ? -8 : 8) + (cfg.rot == 3 ? -ax : ax) * 0) * dt;  // warm wax rises, cool wax sinks
      o.vx += (cfg.rot == 3 ? -ax : ax) * 30 * dt;
      o.vx *= 0.995f; o.vy *= 0.995f;
      o.x += o.vx * dt; o.y += o.vy * dt;
      if (o.x < 10 || o.x > 230) { o.vx = -o.vx; o.x = constrain(o.x, 10.f, 230.f); }
      if (o.y < 18 || o.y > 128) { o.vy = -o.vy * 0.8f; o.y = constrain(o.y, 18.f, 128.f); }
    }
  }
  void draw() override {
    static const uint16_t PAL[4][3] = {{RGB(40, 0, 30), RGB(255, 60, 90), RGB(255, 200, 80)}, {RGB(0, 20, 40), RGB(40, 160, 255), RGB(160, 255, 240)},
                                       {RGB(10, 30, 10), RGB(80, 220, 80), RGB(240, 255, 120)}, {RGB(20, 0, 40), RGB(160, 80, 255), RGB(255, 140, 230)}};
    const uint16_t* P = PAL[pal];
    uint16_t ramp[32];  // field strength -> colour, built once per frame
    for (int i = 0; i < 32; i++) { float v = i / 10.f; ramp[i] = v < 0.6f ? lerpc(T.bg0, P[0], v / 0.6f) : v < 1 ? lerpc(P[0], P[1], (v - 0.6f) / 0.4f) : lerpc(P[1], P[2], std::min(1.f, (v - 1) / 1.5f)); }
    float r2[7]; for (int i = 0; i < 7; i++) r2[i] = b[i].r * b[i].r;
    for (int y = 13; y < 135; y += 3) for (int x = 0; x < 240; x += 3) {
      float s = 0;
      for (int i = 0; i < 7; i++) { float dx = x - b[i].x, dy = y - b[i].y; s += r2[i] / (dx * dx + dy * dy + 1); }
      blk(x, y, 3, 3, ramp[std::min(31, (int)(s * 10))]);
    }
    statusBar("LAVA", T.pink);
    hintBar({{"OK", "COLOUR"}, {"SPC", "STIR"}, {"TILT", "FLOW"}});
  }
};

// =====================================================================================================
struct ShapesApp : App {
  float ax = 0.5f, ay = 0.6f, az = 0, vx = 0.4f, vy = 0.7f; int shape = 0; bool tiltMode = false, spin = true;
  uint32_t lastT = 0;
  ShapesApp() { name = "SHAPES"; }
  void enter() override { lastT = millis(); }
  bool key(const KeyEv& e) override {
    KeyCode k = e.nav();
    if (k == K_LEFT) { vy -= 0.5f; return true; } if (k == K_RIGHT) { vy += 0.5f; return true; }
    if (k == K_UP) { vx -= 0.5f; return true; } if (k == K_DOWN) { vx += 0.5f; return true; }
    if (e.code == K_ENTER || e.code == K_TAB) { shape = (shape + 1) % 5; return true; }
    if (e.code == K_CHAR && e.ch == ' ') { spin = !spin; if (!spin) vx = vy = 0; else { vx = 0.4f; vy = 0.7f; } return true; }
    if (e.is('t')) { float a, b, c; tiltMode = !tiltMode && imuAccel(a, b, c); toast(tiltMode ? "TILT TO TURN IT" : "TILT OFF", 800); return true; }
    return false;
  }
  void tick() override {
    float dt = std::min(0.05f, (millis() - lastT) / 1000.f); lastT = millis();
    if (tiltMode) { float x, y, z; if (imuAccel(x, y, z)) { ax += ((cfg.rot == 3 ? -y : y) * 2.5f - ax) * 0.1f; ay += ((cfg.rot == 3 ? -x : x) * 2.5f - ay) * 0.1f; } }
    else { ax += vx * dt; ay += vy * dt; az += 0.15f * dt * (spin ? 1 : 0); }
  }
  void draw() override {
    background(true);
    static const float CUBE[8][3] = {{-1, -1, -1}, {1, -1, -1}, {1, 1, -1}, {-1, 1, -1}, {-1, -1, 1}, {1, -1, 1}, {1, 1, 1}, {-1, 1, 1}};
    static const uint8_t CE[12][2] = {{0, 1}, {1, 2}, {2, 3}, {3, 0}, {4, 5}, {5, 6}, {6, 7}, {7, 4}, {0, 4}, {1, 5}, {2, 6}, {3, 7}};
    static const float PYR[5][3] = {{-1, 1, -1}, {1, 1, -1}, {1, 1, 1}, {-1, 1, 1}, {0, -1.3f, 0}};
    static const uint8_t PE[8][2] = {{0, 1}, {1, 2}, {2, 3}, {3, 0}, {0, 4}, {1, 4}, {2, 4}, {3, 4}};
    static const float OCTA[6][3] = {{1.4f, 0, 0}, {-1.4f, 0, 0}, {0, 1.4f, 0}, {0, -1.4f, 0}, {0, 0, 1.4f}, {0, 0, -1.4f}};
    static const uint8_t OE[12][2] = {{0, 2}, {0, 3}, {0, 4}, {0, 5}, {1, 2}, {1, 3}, {1, 4}, {1, 5}, {2, 4}, {4, 3}, {3, 5}, {5, 2}};
    float V[40][3]; std::vector<std::pair<int, int>> E; int nv = 0;
    const char* nm = "CUBE";
    if (shape == 0) { for (int i = 0; i < 8; i++) memcpy(V[nv++], CUBE[i], 12); for (auto& e : CE) E.push_back({e[0], e[1]}); }
    else if (shape == 1) { nm = "PYRAMID"; for (int i = 0; i < 5; i++) memcpy(V[nv++], PYR[i], 12); for (auto& e : PE) E.push_back({e[0], e[1]}); }
    else if (shape == 2) { nm = "DIAMOND"; for (int i = 0; i < 6; i++) memcpy(V[nv++], OCTA[i], 12); for (auto& e : OE) E.push_back({e[0], e[1]}); }
    else if (shape == 3) {  // torus-ish ring of 12 x 3
      nm = "DONUT";
      for (int i = 0; i < 12; i++) for (int j = 0; j < 3; j++) { float a = i * PI / 6, b = j * 2 * PI / 3; V[nv][0] = (1.1f + 0.4f * cosf(b)) * cosf(a); V[nv][1] = 0.4f * sinf(b); V[nv][2] = (1.1f + 0.4f * cosf(b)) * sinf(a); nv++; }
      for (int i = 0; i < 12; i++) for (int j = 0; j < 3; j++) { int a = i * 3 + j; E.push_back({a, ((i + 1) % 12) * 3 + j}); E.push_back({a, i * 3 + (j + 1) % 3}); }
    } else {  // tesseract-ish: two cubes
      nm = "HYPERCUBE";
      float s = 0.6f + 0.15f * sinf(millis() / 600.f);
      for (int i = 0; i < 8; i++) memcpy(V[nv++], CUBE[i], 12);
      for (int i = 0; i < 8; i++) { V[nv][0] = CUBE[i][0] * s; V[nv][1] = CUBE[i][1] * s; V[nv][2] = CUBE[i][2] * s; nv++; }
      for (auto& e : CE) { E.push_back({e[0], e[1]}); E.push_back({e[0] + 8, e[1] + 8}); }
      for (int i = 0; i < 8; i++) E.push_back({i, i + 8});
    }
    int px[40], py[40]; float pz[40];
    float ca = cosf(ax), sa = sinf(ax), cb = cosf(ay), sb = sinf(ay), cc = cosf(az), sc = sinf(az);
    for (int i = 0; i < nv; i++) {
      float x = V[i][0], y = V[i][1], z = V[i][2];
      float y1 = y * ca - z * sa, z1 = y * sa + z * ca;
      float x2 = x * cb + z1 * sb, z2 = -x * sb + z1 * cb;
      float x3 = x2 * cc - y1 * sc, y3 = x2 * sc + y1 * cc;
      float d = 4.2f / (z2 + 4.5f);
      px[i] = 120 + (int)(x3 * 34 * d); py[i] = 70 + (int)(y3 * 34 * d); pz[i] = z2;
    }
    for (auto& e : E) {
      float depth = (pz[e.first] + pz[e.second]) / 2;
      uint16_t c = lerpc(T.cyan, T.purpD, constrain((depth + 1.5f) / 3, 0.f, 1.f));
      cv.drawLine(px[e.first], py[e.first], px[e.second], py[e.second], c);
    }
    for (int i = 0; i < nv; i++) if (pz[i] < 0) cv.fillCircle(px[i], py[i], 1, T.white);
    statusBar("SHAPES", T.cyan);
    text(4, 114, nm, T.grey, 1, false);
    hintBar({{"OK", "SHAPE"}, {"<>^v", "SPIN"}, {"SPC", spin ? "STOP" : "AUTO"}, {"T", "TILT"}});
  }
};

App* appFireworks = new FireworksApp();
App* appSand = new SandApp();
App* appFractal = new FractalApp();
App* appLava = new LavaApp();
App* appShapes = new ShapesApp();
