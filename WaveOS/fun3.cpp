// WAVE OS 2 - new FUN apps: GEMS (match-3 with cascades) and AQUARIUM (a living fish tank)
#include "common.h"
#include "audio.h"

// =====================================================================================================
// GEMS: swap two neighbours to line up 3+. Cascades multiply. 30 moves per game.
// =====================================================================================================
struct GemsApp : App {
  static constexpr int W = 8, H = 7, CS = 15, OX = 4, OY = 17, KINDS = 6;
  int8_t g[H][W];
  float fall[H][W];        // pixels still to fall (animation)
  bool mark[H][W];
  int cx = 3, cy = 3, score = 0, best = 0, moves = 30, chain = 0;
  bool picked = false, over = false;
  uint32_t clearT = 0;
  enum { G_IDLE, G_CLEAR, G_FALL } st = G_IDLE;
  GemsApp() { name = "GEMS"; }
  bool isGame() override { return true; }
  void restart() override { reset(); }
  const char* saveKey() override { return "gems"; }
  void persist(Persist& p) override { p.io(g); p.io(score); p.io(moves); p.io(over); }
  void enter() override { best = loadScore("gems"); if (over || moves <= 0 || g[0][0] < 0 || g[0][0] >= KINDS) reset(); memset(fall, 0, sizeof(fall)); st = G_IDLE; }
  void reset() {
    for (int y = 0; y < H; y++)
      for (int x = 0; x < W; x++) {
        do g[y][x] = random(KINDS);
        while ((x >= 2 && g[y][x] == g[y][x - 1] && g[y][x] == g[y][x - 2]) || (y >= 2 && g[y][x] == g[y - 1][x] && g[y][x] == g[y - 2][x]));
        fall[y][x] = -(float)(H - y) * CS - random(20);
      }
    score = 0; moves = 30; over = false; picked = false; st = G_FALL; chain = 0;
  }
  bool findMatches() {
    memset(mark, 0, sizeof(mark));
    bool any = false;
    for (int y = 0; y < H; y++)
      for (int x = 0; x < W; x++) {
        int k = g[y][x];
        if (k < 0) continue;
        if (x + 2 < W && g[y][x + 1] == k && g[y][x + 2] == k) { mark[y][x] = mark[y][x + 1] = mark[y][x + 2] = true; any = true; }
        if (y + 2 < H && g[y + 1][x] == k && g[y + 2][x] == k) { mark[y][x] = mark[y + 1][x] = mark[y + 2][x] = true; any = true; }
      }
    return any;
  }
  bool anyMove() {
    for (int y = 0; y < H; y++)
      for (int x = 0; x < W; x++)
        for (int d = 0; d < 2; d++) {
          int nx = x + (d == 0), ny = y + (d == 1);
          if (nx >= W || ny >= H) continue;
          std::swap(g[y][x], g[ny][nx]);
          bool m = findMatches();
          std::swap(g[y][x], g[ny][nx]);
          if (m) return true;
        }
    return false;
  }
  void swapTry(int dx, int dy) {
    int nx = cx + dx, ny = cy + dy;
    if (nx < 0 || ny < 0 || nx >= W || ny >= H) return;
    std::swap(g[cy][cx], g[ny][nx]);
    if (!findMatches()) { std::swap(g[cy][cx], g[ny][nx]); Audio::blip(200, 60, Audio::W_TRI, 0.2f); Fx::shake(1.5f, 120); return; }
    cx = nx; cy = ny; picked = false; moves--; chain = 0;
    st = G_CLEAR; clearT = millis();
  }
  void resolve() {  // called when a clearing flash ends
    int n = 0;
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) if (mark[y][x]) {
      n++;
      static const uint16_t* cols[1];
      (void)cols;
      Fx::burst(OX + x * CS + 7, OY + y * CS + 7, color(g[y][x]), 4, 50, 1);
      g[y][x] = -1;
    }
    chain++;
    int pts = n * 10 * chain;
    score += pts;
    char b[12]; snprintf(b, sizeof(b), "+%d", pts);
    Fx::text(OX + cx * CS + 7, OY + cy * CS, b, chain > 1 ? T.yel : T.white, chain > 2);
    if (chain >= 3) { Fx::shake(2 + chain, 250); char c[16]; snprintf(c, sizeof(c), "CHAIN x%d!", chain); toast(c, 700); }
    Audio::blip(660 + chain * 120, 70, Audio::W_SQUARE, 0.25f);
    // drop down and refill from the top
    for (int x = 0; x < W; x++) {
      int w = H - 1;
      for (int y = H - 1; y >= 0; y--) if (g[y][x] >= 0) { if (w != y) { g[w][x] = g[y][x]; fall[w][x] = -(float)(w - y) * CS; } w--; }
      for (int y = w; y >= 0; y--) { g[y][x] = random(KINDS); fall[y][x] = -(float)(w + 1) * CS - random(10); }
    }
    st = G_FALL;
  }
  uint16_t color(int k) {
    static const uint16_t C[KINDS] = {RGB(255, 70, 90), RGB(70, 200, 255), RGB(90, 230, 110), RGB(255, 210, 60), RGB(190, 100, 255), RGB(255, 140, 50)};
    return k >= 0 && k < KINDS ? C[k] : T.dim;
  }
  void gem(int x, int y, int k, bool lit) {
    uint16_t c = color(k), hi = lerpc(c, T.white, 0.55f), lo = lerpc(c, T.bg0, 0.35f);
    int m = 7;
    switch (k) {
      case 0: cv.fillCircle(x + m, y + m, 6, lo); cv.fillCircle(x + m - 1, y + m - 1, 5, c); break;
      case 1: cv.fillTriangle(x + m, y + 1, x + 1, y + m, x + m, y + 13, c); cv.fillTriangle(x + m, y + 1, x + 13, y + m, x + m, y + 13, lo); break;
      case 2: cv.fillRoundRect(x + 2, y + 2, 11, 11, 2, c); cv.fillRect(x + 8, y + 2, 5, 11, lo); break;
      case 3: cv.fillTriangle(x + m, y + 1, x + 1, y + 12, x + 13, y + 12, c); break;
      case 4: cv.fillCircle(x + m, y + m, 6, c); cv.fillCircle(x + m + 2, y + m + 2, 3, lo); break;
      case 5: cv.fillRect(x + 4, y + 1, 7, 13, c); cv.fillRect(x + 1, y + 4, 13, 7, c); break;
    }
    cv.drawPixel(x + 4, y + 4, hi); cv.drawPixel(x + 5, y + 4, hi);
    if (lit) cv.drawRect(x, y, CS, CS, T.white);
  }
  bool key(const KeyEv& e) override {
    if (over) { if (e.code == K_ENTER || (e.code == K_CHAR && e.ch == ' ')) reset(); return e.code != K_ESC; }
    if (st != G_IDLE) return true;
    KeyCode k = e.nav();
    int dx = k == K_LEFT ? -1 : k == K_RIGHT ? 1 : 0, dy = k == K_UP ? -1 : k == K_DOWN ? 1 : 0;
    if (dx || dy) {
      if (picked) swapTry(dx, dy);
      else { cx = constrain(cx + dx, 0, W - 1); cy = constrain(cy + dy, 0, H - 1); }
      return true;
    }
    if (k == K_ENTER || (e.code == K_CHAR && e.ch == ' ')) { picked = !picked; Audio::blip(picked ? 880 : 440, 30, Audio::W_SQUARE, 0.15f); return true; }
    return e.code == K_CHAR;
  }
  void tick() override {
    if (st == G_CLEAR && millis() - clearT > 220) resolve();
    if (st == G_FALL) {
      bool moving = false;
      for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) if (fall[y][x] < 0) { fall[y][x] = std::min(0.f, fall[y][x] + 9); moving = true; }
      if (!moving) {
        if (findMatches()) { st = G_CLEAR; clearT = millis(); }
        else {
          st = G_IDLE;
          if (moves <= 0 || !anyMove()) {
            over = true;
            if (!anyMove() && moves > 0) toast("NO MOVES LEFT", 1200);
            if (score > best) best = score;
            saveScore("gems", std::max(score, loadScore("gems")), score >= best && score > 0);
            Audio::blip(330, 120, Audio::W_SQUARE); Audio::blip(220, 300, Audio::W_SQUARE);
          }
        }
      }
    }
  }
  void draw() override {
    background();
    statusBar("GEMS", T.pink);
    panel(OX - 2, OY - 2, W * CS + 4, H * CS + 4, T.edge, T.bg0);
    cv.setClipRect(OX, OY, W * CS, H * CS);
    for (int y = 0; y < H; y++)
      for (int x = 0; x < W; x++) {
        if ((x + y) % 2) cv.fillRect(OX + x * CS, OY + y * CS, CS, CS, T.bar);
        if (g[y][x] < 0) continue;
        if (st == G_CLEAR && mark[y][x] && (millis() / 60) % 2) { cv.fillRect(OX + x * CS + 2, OY + y * CS + 2, CS - 4, CS - 4, T.white); continue; }
        gem(OX + x * CS, OY + y * CS + (int)fall[y][x], g[y][x], false);
      }
    cv.clearClipRect();
    uint16_t cc = picked ? T.yel : T.white;
    int x0 = OX + cx * CS, y0 = OY + cy * CS;
    cv.drawRect(x0 - 1, y0 - 1, CS + 2, CS + 2, cc);
    if (picked && (millis() / 200) % 2) cv.drawRect(x0, y0, CS, CS, cc);
    char b[32];
    int px = 132;
    text(px, 18, "SCORE", T.grey, 1, false);
    snprintf(b, sizeof(b), "%d", score); text(px, 28, b, T.white, 2);
    snprintf(b, sizeof(b), "BEST %d", std::max(best, score)); text(px, 48, b, T.dim, 1, false);
    text(px, 62, "MOVES", T.grey, 1, false);
    snprintf(b, sizeof(b), "%d", moves); text(px, 72, b, moves <= 5 ? T.red : T.cyan, 2);
    cv.fillRect(px, 92, 100, 3, T.dim); cv.fillRect(px, 92, moves * 100 / 30, 3, T.cyan);
    text(px, 100, picked ? "PICK A DIRECTION" : "OK = PICK A GEM", T.dim, 1, false);
    if (over) { panel(30, 44, 180, 46, T.pink, T.bg1); textC(120, 50, "OUT OF MOVES", T.pink, 2); snprintf(b, sizeof(b), "SCORE %d  BEST %d", score, best); textC(120, 70, b, T.white, 1, false); textC(120, 80, "OK = NEW GAME", T.grey, 1, false); }
    hintBar({{"OK", "PICK"}, {"ARROWS", "MOVE/SWAP"}, {"ESC", "PAUSE"}});
  }
};
App* appGems = new GemsApp();

// =====================================================================================================
// AQUARIUM: fish swim, school and chase food. F feed, N new fish, T tap the glass, tilt to slosh.
// =====================================================================================================
struct AquariumApp : App {
  struct Fish { float x, y, vx, vy; uint16_t c; uint8_t size, kind; float wig; };
  struct Food { float x, y, vy; };
  struct Bub { float x, y, r; };
  std::vector<Fish> fish;
  std::vector<Food> food;
  std::vector<Bub> bubs;
  int feeds = 0, nFish = 5;
  uint32_t last = 0, scareT = 0;
  float slosh = 0;
  AquariumApp() { name = "AQUARIUM"; }
  const char* saveKey() override { return "aquarium"; }
  void persist(Persist& p) override { p.io(feeds); p.io(nFish); }
  void addFish() {
    static const uint16_t C[] = {RGB(255, 140, 40), RGB(80, 200, 255), RGB(255, 90, 150), RGB(250, 230, 80), RGB(150, 120, 255), RGB(90, 240, 150)};
    fish.push_back({(float)random(20, 220), (float)random(30, 110), (float)(random(2) ? 20 : -20), 0, C[random(6)], (uint8_t)(3 + random(4)), (uint8_t)random(3), (float)random(100)});
  }
  void enter() override { fish.clear(); for (int i = 0; i < nFish; i++) addFish(); food.clear(); bubs.clear(); last = millis(); }
  void leave() override { fish.clear(); fish.shrink_to_fit(); food.clear(); bubs.clear(); }
  bool key(const KeyEv& e) override {
    if (e.code != K_CHAR || e.fn) return e.code == K_ENTER ? (feed(), true) : false;
    char c = tolower(e.ch);
    if (c == 'f' || c == ' ') { feed(); return true; }
    if (c == 'n') { if (nFish < 12) { nFish++; addFish(); Fx::burst(120, 20, T.cyan, 12, 40); toast("A NEW FISH!", 800); } else toast("THE TANK IS FULL", 800); return true; }
    if (c == 'r') { if (nFish > 1) { nFish--; fish.pop_back(); } return true; }
    if (c == 't') { scareT = millis(); Fx::shake(2, 200); Audio::blip(90, 80, Audio::W_NOISE, 0.3f); for (auto& f : fish) { f.vx = (f.x < 120 ? -1 : 1) * 90; f.vy = random(-40, 40); } return true; }
    return false;
  }
  void feed() {
    for (int i = 0; i < 6; i++) food.push_back({(float)(60 + random(120)), 16, 8.f + random(10)});
    feeds++;
    if (feeds >= 20) Trophy::unlock("AQUARIST");
    Audio::blip(1200, 20, Audio::W_TRI, 0.15f);
  }
  void tick() override {
    float dt = std::min(0.05f, (millis() - last) / 1000.f); last = millis();
    float ax = 0, ay = 0, az = 1;
    extern bool imuAccel(float&, float&, float&);
    if (imuAccel(ax, ay, az)) slosh += (ax * 10 - slosh) * dt * 2;
    for (auto& fd : food) { fd.y += fd.vy * dt; fd.x += sinf(fd.y * 0.2f) * 6 * dt; if (fd.y > 120) fd.y = 120; }
    for (auto& f : fish) {
      f.wig += dt * (6 + fabsf(f.vx) * 0.1f);
      // nearest food
      Food* tgt = nullptr; float bd = 1e9;
      for (auto& fd : food) { float d = (fd.x - f.x) * (fd.x - f.x) + (fd.y - f.y) * (fd.y - f.y); if (d < bd) { bd = d; tgt = &fd; } }
      if (tgt && millis() - scareT > 800) {
        float dx = tgt->x - f.x, dy = tgt->y - f.y, d = sqrtf(bd) + 0.1f;
        f.vx += dx / d * 80 * dt; f.vy += dy / d * 80 * dt;
        if (d < 4) { tgt->y = 999; f.size = std::min<uint8_t>(9, f.size + (random(4) == 0)); Fx::burst((int)f.x, (int)f.y, T.yel, 3, 20); Audio::blip(1500, 15, Audio::W_SINE, 0.1f); }
      } else {
        if (random(100) < 2) f.vy += random(-20, 21);
        if (fabsf(f.vx) < 12) f.vx += f.vx >= 0 ? 4 : -4;
      }
      float sp = sqrtf(f.vx * f.vx + f.vy * f.vy), mx = millis() - scareT < 800 ? 90 : tgt ? 45 : 28;
      if (sp > mx) { f.vx *= mx / sp; f.vy *= mx / sp; }
      f.vy *= 0.98f;
      f.x += (f.vx + slosh) * dt; f.y += f.vy * dt;
      if (f.x < 12) { f.x = 12; f.vx = fabsf(f.vx); }
      if (f.x > 228) { f.x = 228; f.vx = -fabsf(f.vx); }
      if (f.y < 24) { f.y = 24; f.vy = fabsf(f.vy); }
      if (f.y > 112) { f.y = 112; f.vy = -fabsf(f.vy); }
      if (random(400) == 0) bubs.push_back({f.x + (f.vx > 0 ? 6 : -6), f.y, 1});
    }
    food.erase(std::remove_if(food.begin(), food.end(), [](const Food& f) { return f.y > 900; }), food.end());
    if (random(30) == 0) bubs.push_back({(float)(30 + random(3) * 90), 120, 1});
    for (auto& b : bubs) { b.y -= (16 + b.r * 6) * dt; b.x += sinf(b.y * 0.15f) * 4 * dt; b.r = std::min(3.f, b.r + dt * 0.8f); }
    bubs.erase(std::remove_if(bubs.begin(), bubs.end(), [](const Bub& b) { return b.y < 20; }), bubs.end());
    if (bubs.size() > 40) bubs.erase(bubs.begin());
  }
  void draw() override {
    for (int y = 13; y < 135; y += 3) cv.fillRect(0, y, 240, 3, lerpc(RGB(30, 120, 180), RGB(12, 50, 100), (y - 13) / 122.f));
    // light rays
    uint32_t t = millis();
    for (int i = 0; i < 4; i++) { int x = (int)(40 + i * 55 + sinf(t / 2000.f + i) * 10); cv.fillTriangle(x, 16, x + 10, 16, x + 30, 120, lerpc(RGB(20, 90, 150), RGB(60, 140, 190), 0.25f)); }
    // water surface
    for (int x = 0; x < 240; x += 2) { int y = 18 + (int)(sinf(x * 0.08f + t / 300.f) * 1.5f + slosh * (x - 120) / 240.f); cv.fillRect(x, 13, 2, y - 13, RGB(10, 30, 60)); cv.drawPixel(x, y, RGB(140, 210, 255)); }
    // sand, rocks and weed
    cv.fillRect(0, 122, 240, 13, RGB(200, 170, 110));
    for (int x = 3; x < 240; x += 9) cv.drawPixel(x, 125 + x % 7, RGB(170, 140, 90));
    cv.fillCircle(60, 124, 8, RGB(110, 110, 120)); cv.fillCircle(180, 125, 6, RGB(90, 90, 100));
    for (int w = 0; w < 5; w++) {
      int bx = 20 + w * 50;
      for (int s = 0; s < 14; s++) {
        int y = 122 - s * 4;
        int x = bx + (int)(sinf(t / 600.f + s * 0.5f + w) * s * 0.6f);
        cv.fillCircle(x, y, 2, w % 2 ? RGB(40, 160, 80) : RGB(60, 190, 90));
      }
    }
    // treasure chest
    cv.fillRect(150, 112, 18, 11, RGB(140, 90, 40)); cv.fillRect(150, 110, 18, 4, RGB(170, 110, 50)); cv.fillRect(157, 114, 4, 3, T.yel);
    for (auto& fd : food) cv.fillRect((int)fd.x, (int)fd.y, 2, 2, RGB(230, 160, 90));
    for (auto& b : bubs) cv.drawCircle((int)b.x, (int)b.y, (int)b.r, RGB(170, 220, 255));
    for (auto& f : fish) {
      int x = (int)f.x, y = (int)f.y, s = f.size, d = f.vx >= 0 ? 1 : -1;
      int tail = (int)(sinf(f.wig) * 2);
      uint16_t c = f.c, dk = lerpc(f.c, T.bg0, 0.35f);
      cv.fillTriangle(x - d * s, y, x - d * (s + s), y - s + tail, x - d * (s + s), y + s + tail, dk);
      if (f.kind == 1) cv.fillEllipse(x, y, s + 1, s / 2 + 2, c);
      else cv.fillEllipse(x, y, s + 2, s / 2 + 1, c);
      if (f.kind == 2) for (int k = -s; k < s; k += 3) cv.drawFastVLine(x + k, y - s / 2, s, dk);
      cv.fillTriangle(x - d, y - s / 2 - 1, x + d * 2, y - s / 2 - 1, x - d * 2, y - s / 2 - 4, dk);
      cv.fillCircle(x + d * (s - 1), y - 1, 1, T.white);
      cv.drawPixel(x + d * (s - 1), y - 1, T.bg0);
    }
    char b[32]; snprintf(b, sizeof(b), "AQUARIUM  %d FISH", nFish);
    statusBar(b, T.cyan);
    hintBar({{"F", "FEED"}, {"N", "NEW FISH"}, {"T", "TAP GLASS"}, {"TILT", "SLOSH"}});
  }
};
App* appAquarium = new AquariumApp();
