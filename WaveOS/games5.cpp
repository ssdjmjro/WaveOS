// WAVE OS 2 - new games: JUMPER (platformer), SKY ACE (shoot-'em-up), NITRO (3D road racer)
#include "common.h"
#include "audio.h"

static bool held(char c) { return std::find(heldKeys.begin(), heldKeys.end(), c) != heldKeys.end(); }
static bool heldLeft() { return held(',') || held('a'); }
static bool heldRight() { return held('/') || held('d'); }
static bool heldUp() { return held(';') || held('w'); }
static bool heldDown() { return held('.') || held('s'); }
static uint16_t shade(uint16_t c, float k) { return lerpc(T.bg0, c, k); }

// =====================================================================================================
// JUMPER: run, jump, stomp, collect coins, reach the flag. Every world is generated (and harder).
// =====================================================================================================
struct JumperApp : App {
  static constexpr int TS = 8, MH = 15, MW = 220, TOP = 13;  // tiles 8 px, 15 rows (y 13..133)
  enum : uint8_t { E = 0, GROUND, BRICK, COIN, SPIKE, FLAG, BLOCK };
  uint8_t* map = nullptr;
  struct Foe { float x, y, vx; bool alive; };
  std::vector<Foe> foes;
  float px = 16, py = 0, vx = 0, vy = 0, cam = 0;
  bool ground = false, over = false, won = false;
  int world = 1, best = 0, coins = 0, lives = 3, score = 0;
  uint32_t jumpHeld = 0, hurtT = 0, wonT = 0;
  JumperApp() { name = "JUMPER"; }
  bool isGame() override { return true; }
  void restart() override { world = 1; coins = score = 0; lives = 3; build(); }
  void enter() override {
    best = loadScore("jumper");
    if (!map) map = (uint8_t*)malloc(MW * MH);
    if (!map) { toast("NOT ENOUGH MEMORY"); return; }
    if (over || !score) restart(); else build();
  }
  void leave() override { free(map); map = nullptr; foes.clear(); foes.shrink_to_fit(); }
  uint8_t& at(int x, int y) { static uint8_t z; if (x < 0 || x >= MW || y < 0 || y >= MH) { z = x < 0 ? GROUND : E; return z; } return map[y * MW + x]; }
  bool solid(int x, int y) { uint8_t t = at(x, y); return t == GROUND || t == BRICK || t == BLOCK; }
  void build() {
    if (!map) return;
    randomSeed(world * 7919 + 13);
    memset(map, E, MW * MH);
    foes.clear();
    int h = 12;  // ground top row
    for (int x = 0; x < MW;) {
      int run = 4 + random(8);
      bool gap = x > 12 && x < MW - 20 && random(100) < 18 + world * 3;
      if (gap) { int g = 2 + random(std::min(4, 1 + world / 2)); x += g; continue; }
      if (x > 10 && random(3) == 0) h = constrain(h + (int)random(-2, 3), 8, 13);
      for (int i = 0; i < run && x < MW; i++, x++) {
        for (int y = h; y < MH; y++) at(x, y) = GROUND;
        if (x > 15 && x < MW - 15) {
          if (random(100) < 6 + world) at(x, h - 1) = SPIKE;
          else if (random(100) < 14) at(x, h - 2 - random(2)) = COIN;
        }
        if (x > 20 && x < MW - 20 && random(100) < 5 + world && at(x, h - 1) == E) foes.push_back({(float)x * TS, (float)(h - 1) * TS, random(2) ? 20.f : -20.f, true});
      }
      // floating platforms with coins
      if (x > 10 && x < MW - 20 && random(3) == 0) {
        int py0 = h - 4 - random(2), w = 3 + random(4), x0 = x - run + random(run);
        for (int i = 0; i < w; i++) { at(x0 + i, py0) = random(4) ? BRICK : BLOCK; if (random(2)) at(x0 + i, py0 - 1) = COIN; }
      }
    }
    // the end: flat ground and the flag pole
    for (int x = MW - 14; x < MW; x++)
      for (int y = 0; y < MH; y++) at(x, y) = y >= MH - 3 ? GROUND : E;
    for (int y = MH - 7; y < MH - 3; y++) at(MW - 6, y) = FLAG;
    px = 16; py = 0; vx = vy = 0; cam = 0; won = false; over = false;
    for (int y = 0; y < MH; y++) if (solid(2, y)) { py = (y - 2) * TS; break; }
    randomSeed(esp_random());
  }
  void hurt() {
    if (millis() - hurtT < 1500) return;
    lives--; hurtT = millis();
    Fx::shake(4, 300); Fx::flash(T.red); Fx::burst((int)(px - cam) + 4, (int)py + TOP + 5, T.red, 14, 70, 1);
    Audio::blip(150, 250, Audio::W_SAW, 0.4f);
    if (lives <= 0) { over = true; if (world > best) { best = world; } saveScore("jumper", world); }
    else { vy = -150; }
  }
  bool key(const KeyEv& e) override {
    if (over) { if (e.code == K_ENTER || (e.code == K_CHAR && e.ch == ' ')) restart(); return e.code != K_ESC; }
    char c = e.code == K_CHAR ? tolower(e.ch) : 0;
    if ((c == ' ' || c == 'w' || c == ';' || e.code == K_ENTER) && ground) { vy = -205; ground = false; jumpHeld = millis(); Audio::blip(520, 60, Audio::W_SQUARE, 0.2f); return true; }
    return c == ',' || c == '/' || c == 'a' || c == 'd' || c == '.' || c == 's';
  }
  void tick() override {
    if (!map || over) return;
    static uint32_t last = 0;
    float dt = std::min(0.05f, (millis() - last) / 1000.f); last = millis();
    if (won) { if (millis() - wonT > 1500) { world++; score += 500; if (world > best) best = world; saveScore("jumper", world); build(); } return; }
    float acc = 420, maxv = 85;
    if (heldLeft()) vx -= acc * dt; else if (heldRight()) vx += acc * dt; else vx *= powf(0.002f, dt);
    vx = constrain(vx, -maxv, maxv);
    bool jumpKey = held(' ') || held('w') || held(';');
    vy += (jumpKey && vy < 0 && millis() - jumpHeld < 260 ? 380 : 820) * dt;
    vy = std::min(vy, 260.f);
    // move x, then y, against tiles (player box 6 x 9)
    float nx = px + vx * dt;
    int ty0 = (int)(py + 1) / TS, ty1 = (int)(py + 8) / TS;
    if (vx > 0 && (solid((int)(nx + 6) / TS, ty0) || solid((int)(nx + 6) / TS, ty1))) { nx = ((int)(nx + 6) / TS) * TS - 6.01f; vx = 0; }
    if (vx < 0 && (solid((int)nx / TS, ty0) || solid((int)nx / TS, ty1))) { nx = ((int)nx / TS + 1) * TS; vx = 0; }
    px = std::max(0.f, nx);
    float ny = py + vy * dt;
    int tx0 = (int)(px + 1) / TS, tx1 = (int)(px + 5) / TS;
    ground = false;
    if (vy > 0 && (solid(tx0, (int)(ny + 9) / TS) || solid(tx1, (int)(ny + 9) / TS))) { ny = ((int)(ny + 9) / TS) * TS - 9; vy = 0; ground = true; }
    if (vy < 0 && (solid(tx0, (int)ny / TS) || solid(tx1, (int)ny / TS))) {
      int bx = solid(tx0, (int)ny / TS) ? tx0 : tx1, by = (int)ny / TS;
      if (at(bx, by) == BRICK) { at(bx, by) = E; Fx::burst(bx * TS + 4 - (int)cam, by * TS + TOP + 4, RGB(200, 110, 60), 10, 60, 1); Audio::blip(180, 60, Audio::W_NOISE, 0.3f); score += 5; }
      else if (at(bx, by) == BLOCK) { at(bx, by) = BRICK; coins++; score += 10; Fx::text(bx * TS + 4 - (int)cam, by * TS + TOP - 4, "+1", T.yel); Audio::blip(988, 60, Audio::W_SQUARE, 0.25f); }
      ny = ((int)ny / TS + 1) * TS; vy = 0;
    }
    py = ny;
    if (py > MH * TS) { hurt(); if (!over) { px = std::max(16.f, px - 40); py = 0; vy = 0; for (int y = 0; y < MH; y++) if (solid((int)px / TS, y)) { py = (y - 2) * TS; break; } } }
    // tiles touched
    for (int ty = (int)py / TS; ty <= (int)(py + 8) / TS; ty++)
      for (int tx = (int)px / TS; tx <= (int)(px + 5) / TS; tx++) {
        uint8_t& t = at(tx, ty);
        if (t == COIN) { t = E; coins++; score += 10; Audio::blip(1320, 40, Audio::W_SQUARE, 0.2f); Fx::burst(tx * TS + 4 - (int)cam, ty * TS + TOP + 4, T.yel, 6, 40); if (coins % 50 == 0) { lives++; Fx::text(120, 50, "1 UP!", T.green, true); } }
        else if (t == SPIKE) hurt();
        else if (t == FLAG && !won) { won = true; wonT = millis(); Fx::flash(T.green, 300); Fx::burst((int)(px - cam), (int)py + TOP, T.green, 40, 100); Audio::blip(784, 100, Audio::W_SQUARE); Audio::blip(1047, 100, Audio::W_SQUARE); Audio::blip(1568, 300, Audio::W_SQUARE); }
      }
    // foes
    for (auto& f : foes) {
      if (!f.alive || fabsf(f.x - px) > 260) continue;
      float nfx = f.x + f.vx * dt;
      int ftx = (int)(nfx + (f.vx > 0 ? 7 : 0)) / TS, fty = (int)(f.y + 4) / TS;
      if (solid(ftx, fty) || !solid(ftx, fty + 1)) f.vx = -f.vx; else f.x = nfx;
      if (fabsf(f.x + 4 - px - 3) < 7 && fabsf(f.y + 4 - py - 4) < 8) {
        if (vy > 30 && py + 6 < f.y + 2) { f.alive = false; vy = -150; score += 50; Fx::burst((int)(f.x - cam) + 4, (int)f.y + TOP + 4, T.purp, 16, 70, 1); Fx::text((int)(f.x - cam) + 4, (int)f.y + TOP - 4, "+50", T.white); Audio::blip(220, 80, Audio::W_SQUARE, 0.3f); }
        else hurt();
      }
    }
    cam += ((px - 90) - cam) * std::min(1.f, dt * 6);
    cam = constrain(cam, 0.f, (float)(MW * TS - 240));
  }
  void draw() override {
    if (!map) { background(); return; }
    // sky + far hills (parallax)
    for (int y = TOP; y < 135; y += 2) cv.fillRect(0, y, 240, 2, lerpc(RGB(30, 60, 120), RGB(120, 170, 230), (y - TOP) / 122.f));
    for (int x = 0; x < 240; x += 4) {
      float h = 22 + 12 * sinf((x + cam * 0.3f) * 0.025f) + 6 * sinf((x + cam * 0.3f) * 0.07f);
      cv.fillRect(x, 135 - (int)h - 20, 4, (int)h + 20, RGB(60, 120, 90));
    }
    int t0 = (int)cam / TS, off = (int)cam % TS;
    uint32_t now = millis();
    for (int ty = 0; ty < MH; ty++)
      for (int i = 0; i <= 30; i++) {
        int tx = t0 + i, sx = i * TS - off, sy = TOP + ty * TS;
        uint8_t t = at(tx, ty);
        switch (t) {
          case GROUND: {
            bool top = !solid(tx, ty - 1);
            cv.fillRect(sx, sy, TS, TS, RGB(140, 84, 44));
            if (top) { cv.fillRect(sx, sy, TS, 3, RGB(70, 190, 80)); cv.drawFastHLine(sx, sy, TS, RGB(140, 230, 120)); }
            else if ((tx + ty) % 3 == 0) cv.drawPixel(sx + 3, sy + 4, RGB(100, 60, 30));
            break;
          }
          case BRICK: cv.fillRect(sx, sy, TS, TS, RGB(196, 96, 50)); cv.drawFastHLine(sx, sy + 3, TS, RGB(120, 50, 30)); cv.drawFastVLine(sx + (ty % 2 ? 2 : 6), sy, 3, RGB(120, 50, 30)); cv.drawFastVLine(sx + (ty % 2 ? 6 : 2), sy + 4, 4, RGB(120, 50, 30)); break;
          case BLOCK: cv.fillRect(sx, sy, TS, TS, (now / 300) % 2 ? RGB(240, 190, 40) : RGB(220, 160, 30)); cv.drawRect(sx, sy, TS, TS, RGB(140, 90, 20)); cv.drawPixel(sx + 4, sy + 3, T.white); break;
          case COIN: { int w = 1 + (int)(2.5f + 2.5f * sinf(now / 150.f + tx)); cv.fillEllipse(sx + 4, sy + 4, w, 3, T.yel); break; }
          case SPIKE: cv.fillTriangle(sx, sy + 7, sx + 4, sy, sx + 7, sy + 7, RGB(220, 220, 230)); break;
          case FLAG: cv.drawFastVLine(sx + 1, sy, TS, T.white); if (ty == MH - 7) cv.fillTriangle(sx + 2, sy, sx + 9, sy + 3, sx + 2, sy + 6, T.green); break;
        }
      }
    for (auto& f : foes) {
      if (!f.alive) continue;
      int sx = (int)(f.x - cam), sy = (int)f.y + TOP;
      if (sx < -8 || sx > 240) continue;
      cv.fillRoundRect(sx, sy + 1, 8, 7, 3, T.purp);
      cv.drawPixel(sx + (f.vx > 0 ? 5 : 2), sy + 3, T.white);
      cv.fillRect(sx + (now / 150 % 2), sy + 7, 3, 1, T.bg0);
    }
    if ((millis() - hurtT > 1500 || (millis() / 80) % 2) && !over) {
      int sx = (int)(px - cam), sy = (int)py + TOP;
      cv.fillRect(sx, sy + 3, 6, 6, T.cyan);
      cv.fillRect(sx, sy, 6, 4, RGB(255, 210, 170));
      cv.fillRect(sx - 1, sy - 1, 8, 2, T.red);
      cv.drawPixel(sx + (vx < 0 ? 1 : 4), sy + 1, T.bg0);
      if (!ground) cv.drawFastHLine(sx, sy + 9, 6, T.blueD);
    }
    char b[48];
    snprintf(b, sizeof(b), "JUMPER  W%d", world);
    statusBar(b, T.green);
    snprintf(b, sizeof(b), "%dc %d", coins, score);
    text(4, 16, b, T.white, 1, true);
    for (int i = 0; i < lives && i < 6; i++) cv.fillRect(232 - i * 7, 17, 5, 5, T.red);
    if (won) textC(120, 55, "WORLD CLEAR!", T.yel, 2);
    if (over) { panel(50, 44, 140, 46, T.red, T.bg1); textC(120, 50, "GAME OVER", T.red, 2); snprintf(b, sizeof(b), "WORLD %d  BEST %d", world, best); textC(120, 70, b, T.white, 1, false); textC(120, 80, "OK = PLAY AGAIN", T.grey, 1, false); }
  }
};
App* appJumper = new JumperApp();

// =====================================================================================================
// SKY ACE: waves of enemies, power-ups, a boss every 5th wave. Hold arrows to fly, fire is automatic.
// =====================================================================================================
struct SkyAceApp : App {
  struct Ob { float x, y, vx, vy; int hp, type; float t; };   // enemies: type 0 dart, 1 wobbler, 2 tank, 9 boss
  struct B { float x, y, vx, vy; bool mine; };
  struct Pow { float x, y; int kind; };                       // 0 spread, 1 shield, 2 bomb
  std::vector<Ob> en;
  std::vector<B> bul;
  std::vector<Pow> pows;
  float sx = 120, sy = 110, stars[40][3];
  int score = 0, best = 0, lives = 3, wave = 0, spread = 0, bombs = 1, shield = 0;
  bool over = false;
  uint32_t fireT = 0, hurtT = 0, waveT = 0, last = 0;
  SkyAceApp() { name = "SKY ACE"; }
  bool isGame() override { return true; }
  void restart() override { reset(); }
  void enter() override {
    best = loadScore("skyace");
    for (auto& s : stars) { s[0] = random(240); s[1] = random(13, 135); s[2] = 20 + random(60); }
    if (over || !score) reset();
    en.reserve(40); bul.reserve(80);
  }
  void leave() override { en.clear(); en.shrink_to_fit(); bul.clear(); bul.shrink_to_fit(); pows.clear(); }
  void reset() { en.clear(); bul.clear(); pows.clear(); score = 0; lives = 3; wave = 0; spread = 0; bombs = 1; shield = 0; over = false; sx = 120; sy = 110; waveT = millis(); }
  void spawnWave() {
    wave++;
    if (wave % 5 == 0) { en.push_back({120, -20, 30, 0, 60 + wave * 8, 9, 0}); toast("BOSS!", 900); Audio::blip(110, 500, Audio::W_SAW, 0.4f); return; }
    int n = 5 + wave;
    for (int i = 0; i < n; i++) {
      int type = random(100) < 15 + wave * 3 ? 2 : random(2);
      float x = 20 + random(200);
      en.push_back({x, -10.f - i * 14, 0, 22.f + wave * 1.5f, type == 2 ? 4 : 1, type, (float)random(100)});
    }
  }
  void bomb() {
    if (!bombs) return;
    bombs--;
    Fx::flash(T.white, 250); Fx::shake(6, 500);
    for (auto& e : en) { if (e.type == 9) e.hp -= 20; else { e.hp = 0; Fx::burst((int)e.x, (int)e.y, T.yel, 8, 60, 1); score += 10; } }
    bul.erase(std::remove_if(bul.begin(), bul.end(), [](const B& b) { return !b.mine; }), bul.end());
    Audio::blip(60, 600, Audio::W_NOISE, 0.6f);
  }
  bool key(const KeyEv& e) override {
    if (over) { if (e.code == K_ENTER || (e.code == K_CHAR && e.ch == ' ')) reset(); return e.code != K_ESC; }
    if (e.code == K_CHAR && (tolower(e.ch) == 'b' || e.ch == ' ')) { bomb(); return true; }
    return e.code == K_CHAR;
  }
  void hurt() {
    if (millis() - hurtT < 1800) return;
    if (shield) { shield = 0; hurtT = millis(); Fx::ring((int)sx, (int)sy, T.cyan); Audio::blip(900, 80, Audio::W_TRI); return; }
    lives--; hurtT = millis(); spread = 0;
    Fx::shake(5, 400); Fx::flash(T.red); Fx::burst((int)sx, (int)sy, T.cyan, 30, 90, 1);
    Audio::blip(80, 500, Audio::W_SAW, 0.5f);
    if (lives <= 0) { over = true; if (score > best) best = score; saveScore("skyace", score > loadScore("skyace") ? score : loadScore("skyace")); }
  }
  void tick() override {
    float dt = std::min(0.05f, (millis() - last) / 1000.f); last = millis();
    for (auto& s : stars) { s[1] += s[2] * dt; if (s[1] > 135) { s[1] = 13; s[0] = random(240); } }
    if (over) return;
    float sp = 110 * dt;
    if (heldLeft()) sx -= sp; if (heldRight()) sx += sp; if (heldUp()) sy -= sp; if (heldDown()) sy += sp;
    sx = constrain(sx, 6.f, 234.f); sy = constrain(sy, 24.f, 128.f);
    if (millis() - fireT > 140) {
      fireT = millis();
      bul.push_back({sx, sy - 6, 0, -220, true});
      if (spread >= 1) { bul.push_back({sx - 4, sy - 4, -50, -210, true}); bul.push_back({sx + 4, sy - 4, 50, -210, true}); }
      if (spread >= 2) { bul.push_back({sx - 6, sy, -100, -190, true}); bul.push_back({sx + 6, sy, 100, -190, true}); }
      if (bul.size() > 120) bul.erase(bul.begin(), bul.begin() + 20);
    }
    if (en.empty() && millis() - waveT > 1200) { spawnWave(); waveT = millis(); }
    for (auto& e : en) {
      e.t += dt;
      if (e.type == 9) {  // boss: slides, sprays
        e.y += (26 - e.y) * dt * 2; e.x += e.vx * dt; if (e.x < 40 || e.x > 200) e.vx = -e.vx;
        if ((int)(e.t * 10) % 7 == 0 && random(3) == 0) for (int k = -2; k <= 2; k++) bul.push_back({e.x, e.y + 10, k * 30.f, 80, false});
      } else {
        e.y += e.vy * dt;
        if (e.type == 1) e.x += sinf(e.t * 3) * 50 * dt;
        if (e.type == 2 && random(1000) < 8 + wave) { float dx = sx - e.x, dy = sy - e.y, d = sqrtf(dx * dx + dy * dy) + 1; bul.push_back({e.x, e.y, dx / d * 70, dy / d * 70, false}); }
        if (e.y > 140) { e.y = -10; e.x = 20 + random(200); }
      }
      if (fabsf(e.x - sx) < (e.type == 9 ? 22 : 7) && fabsf(e.y - sy) < (e.type == 9 ? 12 : 6)) { hurt(); if (e.type != 9) e.hp = 0; }
    }
    for (auto& b : bul) {
      b.x += b.vx * dt; b.y += b.vy * dt;
      if (b.mine) {
        for (auto& e : en) {
          if (e.hp <= 0) continue;
          float w = e.type == 9 ? 22 : 6, h = e.type == 9 ? 10 : 6;
          if (fabsf(b.x - e.x) < w && fabsf(b.y - e.y) < h) {
            b.y = -100; e.hp--;
            if (e.hp <= 0) {
              int pts = e.type == 9 ? 2000 : e.type == 2 ? 100 : 25;
              score += pts;
              Fx::burst((int)e.x, (int)e.y, e.type == 9 ? T.red : e.type == 2 ? T.yel : T.pink, e.type == 9 ? 60 : 12, e.type == 9 ? 120 : 60, 1);
              if (e.type >= 2) { char s[8]; snprintf(s, sizeof(s), "+%d", pts); Fx::text((int)e.x, (int)e.y, s, T.yel, e.type == 9); }
              if (e.type == 9) { Fx::shake(6, 600); Fx::flash(T.yel, 300); bombs++; }
              if (e.type == 2 || random(14) == 0) pows.push_back({e.x, e.y, (int)random(3)});
              Audio::blip(e.type == 9 ? 60 : 140, e.type == 9 ? 700 : 70, Audio::W_NOISE, 0.4f);
            } else Audio::blip(700, 10, Audio::W_SQUARE, 0.1f);
            break;
          }
        }
      } else if (fabsf(b.x - sx) < 4 && fabsf(b.y - sy) < 4) { b.y = 200; hurt(); }
    }
    en.erase(std::remove_if(en.begin(), en.end(), [](const Ob& e) { return e.hp <= 0; }), en.end());
    bul.erase(std::remove_if(bul.begin(), bul.end(), [](const B& b) { return b.y < 10 || b.y > 140 || b.x < -5 || b.x > 245; }), bul.end());
    for (auto& p : pows) {
      p.y += 30 * dt;
      if (fabsf(p.x - sx) < 8 && fabsf(p.y - sy) < 8) {
        p.y = 999;
        if (p.kind == 0) { spread = std::min(2, spread + 1); Fx::text((int)sx, (int)sy - 10, "SPREAD!", T.green); }
        if (p.kind == 1) { shield = 1; Fx::text((int)sx, (int)sy - 10, "SHIELD!", T.cyan); }
        if (p.kind == 2) { bombs = std::min(3, bombs + 1); Fx::text((int)sx, (int)sy - 10, "BOMB!", T.yel); }
        Audio::blip(1200, 80, Audio::W_SQUARE, 0.3f);
      }
    }
    pows.erase(std::remove_if(pows.begin(), pows.end(), [](const Pow& p) { return p.y > 140; }), pows.end());
  }
  void ship(int x, int y, uint16_t c) {
    cv.fillTriangle(x, y - 6, x - 6, y + 5, x + 6, y + 5, c);
    cv.fillTriangle(x, y - 2, x - 3, y + 5, x + 3, y + 5, T.bg0);
    cv.fillRect(x - 1, y + 5, 3, 2 + (millis() / 60) % 3, T.yel);
  }
  void draw() override {
    cv.fillRect(0, 13, 240, 122, RGB(4, 6, 18));
    for (auto& s : stars) cv.drawPixel((int)s[0], (int)s[1], s[2] > 55 ? T.white : T.dim);
    for (auto& p : pows) {
      uint16_t c = p.kind == 0 ? T.green : p.kind == 1 ? T.cyan : T.yel;
      cv.drawCircle((int)p.x, (int)p.y, 4, c);
      text((int)p.x - 2, (int)p.y - 3, p.kind == 0 ? "S" : p.kind == 1 ? "O" : "B", c, 1, false);
    }
    for (auto& e : en) {
      int x = (int)e.x, y = (int)e.y;
      if (e.type == 9) {
        cv.fillRoundRect(x - 22, y - 8, 44, 16, 5, RGB(150, 30, 50));
        cv.fillRect(x - 26, y - 2, 52, 5, RGB(110, 20, 40));
        cv.fillCircle(x, y, 5, (millis() / 120) % 2 ? T.yel : T.red);
        int w = std::max(0, e.hp) * 200 / (60 + wave * 8);
        cv.fillRect(20, 16, 200, 3, T.dim); cv.fillRect(20, 16, w, 3, T.red);
      } else if (e.type == 2) { cv.fillRect(x - 6, y - 4, 12, 8, RGB(200, 140, 40)); cv.fillRect(x - 2, y + 2, 4, 4, RGB(120, 80, 20)); }
      else { cv.fillTriangle(x - 5, y - 4, x + 5, y - 4, x, y + 5, e.type ? T.pink : T.purp); cv.drawPixel(x, y - 1, T.white); }
    }
    for (auto& b : bul) {
      if (b.mine) cv.drawFastVLine((int)b.x, (int)b.y, 4, T.cyan);
      else cv.fillCircle((int)b.x, (int)b.y, 2, T.red);
    }
    if (!over && (millis() - hurtT > 1800 || (millis() / 80) % 2)) {
      ship((int)sx, (int)sy, T.cyan);
      if (shield) cv.drawCircle((int)sx, (int)sy, 10, (millis() / 100) % 2 ? T.cyan : T.blue);
    }
    char b[48];
    snprintf(b, sizeof(b), "SKY ACE  WAVE %d", wave);
    statusBar(b, T.cyan);
    snprintf(b, sizeof(b), "%d", score);
    text(4, 22, b, T.white, 1, true);
    for (int i = 0; i < lives; i++) ship(230 - i * 10, 28, T.cyan);
    for (int i = 0; i < bombs; i++) cv.fillCircle(232 - i * 7, 128, 2, T.yel);
    if (over) { panel(50, 44, 140, 46, T.red, T.bg1); textC(120, 50, "SHOT DOWN", T.red, 2); snprintf(b, sizeof(b), "%d  BEST %d", score, std::max(best, score)); textC(120, 70, b, T.white, 1, false); textC(120, 80, "OK = FLY AGAIN", T.grey, 1, false); }
  }
};
App* appSkyAce = new SkyAceApp();

// =====================================================================================================
// NITRO: pseudo-3D road with curves and hills, traffic, checkpoints. Up = gas, down = brake.
// =====================================================================================================
struct NitroApp : App {
  static constexpr int HOR = 50;  // horizon row
  float pos = 0, speed = 0, x = 0, curve = 0, curveT = 0, hill = 0, hillT = 0, timeLeft = 40, dist = 0;
  struct Car { float z, x; uint16_t c; };
  std::vector<Car> cars;
  int best = 0, checkpoint = 1;
  bool over = false;
  uint32_t last = 0, crashT = 0;
  NitroApp() { name = "NITRO"; }
  bool isGame() override { return true; }
  void restart() override { reset(); }
  void enter() override { best = loadScore("nitro"); if (over || dist < 1) reset(); }
  void reset() {
    pos = speed = x = curve = hill = 0; timeLeft = 40; dist = 0; checkpoint = 1; over = false; cars.clear();
    for (int i = 0; i < 6; i++) cars.push_back({60.f + i * 90, (float)(random(3) - 1) * 0.5f, i % 2 ? T.red : T.yel});
  }
  bool key(const KeyEv& e) override {
    if (over) { if (e.code == K_ENTER || (e.code == K_CHAR && e.ch == ' ')) reset(); return e.code != K_ESC; }
    return e.code == K_CHAR;
  }
  void tick() override {
    float dt = std::min(0.05f, (millis() - last) / 1000.f); last = millis();
    if (over) { speed *= 0.95f; return; }
    bool gas = heldUp() || held(' ') || held('w') || held(';');
    if (gas) speed += 60 * dt; else if (heldDown()) speed -= 120 * dt; else speed -= 18 * dt;
    float maxSp = fabsf(x) > 1.05f ? 30 : 95;  // off road: slow
    speed = constrain(speed, 0.f, maxSp + (speed > maxSp ? speed - 80 * dt - maxSp : 0));
    speed = std::max(0.f, speed);
    float steer = (heldLeft() ? -1 : 0) + (heldRight() ? 1 : 0);
    x += steer * dt * (0.6f + speed / 80) - curve * speed * dt * 0.005f;
    x = constrain(x, -2.f, 2.f);
    pos += speed * dt;
    dist += speed * dt;
    // the road changes shape now and then
    if (random(1000) < 6) curveT = (random(7) - 3) * 1.1f;
    if (random(1000) < 5) hillT = (random(5) - 2) * 8.f;
    curve += (curveT - curve) * dt * 0.8f;
    hill += (hillT - hill) * dt * 0.6f;
    for (auto& c : cars) {
      c.z -= speed * dt - 38 * dt;  // traffic drives at 38
      if (c.z < -5) { c.z += 520; c.x = (random(3) - 1) * 0.55f; }
      if (c.z > 520) c.z -= 520;
      if (c.z > 0 && c.z < 3 && fabsf(c.x - x) < 0.35f && millis() - crashT > 1000) {
        crashT = millis(); speed *= 0.2f; Fx::shake(6, 500); Fx::flash(T.red); Fx::burst(120, 115, T.yel, 25, 90, 1);
        Audio::blip(70, 400, Audio::W_NOISE, 0.6f);
      }
    }
    timeLeft -= dt;
    if (dist > checkpoint * 1500.f) { checkpoint++; timeLeft += 25; Fx::text(120, 40, "CHECKPOINT +25", T.green, true); Audio::blip(1047, 120, Audio::W_SQUARE, 0.3f); Audio::blip(1568, 200, Audio::W_SQUARE, 0.3f); }
    if (timeLeft <= 0) { timeLeft = 0; over = true; int m = (int)dist; if (m > best) best = m; saveScore("nitro", m > loadScore("nitro") ? m : loadScore("nitro")); Audio::blip(150, 500, Audio::W_SAW, 0.4f); }
    static uint32_t eng = 0;
    if (millis() - eng > 120 && speed > 5) { eng = millis(); Audio::blip(60 + speed * 1.6f, 110, Audio::W_SAW, 0.06f); }
  }
  void draw() override {
    // sky + mountains
    for (int y = 13; y < HOR; y += 2) cv.fillRect(0, y, 240, 2, lerpc(RGB(255, 120, 80), RGB(40, 30, 90), (HOR - y) / (float)(HOR - 13)));
    cv.fillCircle(120 - (int)(curve * 20), 34, 9, RGB(255, 210, 120));
    for (int xx = 0; xx < 240; xx += 3) {
      int h = 8 + (int)(6 * sinf((xx + pos * 0.02f + curve * 30) * 0.05f) + 4 * sinf((xx + curve * 30) * 0.13f));
      cv.fillRect(xx, HOR - h, 3, h, RGB(60, 40, 90));
    }
    // road rows, near to far would overdraw; draw far to near
    float cx = 0, dcx = 0;
    int prevY = 135;
    for (int y = 134; y >= HOR; y--) {
      float p = (y - HOR) / (float)(135 - HOR);  // 0 far .. 1 near
      float z = 1.0f / (p + 0.02f);
      dcx += curve * 0.0016f * (1 - p);
      cx += dcx;
      int yy = y - (int)(hill * (1 - p) * (1 - p));
      if (yy >= prevY) continue;
      int h = prevY - yy;
      prevY = yy;
      float w = 10 + p * 150;
      int mid = 120 + (int)((cx * 120 - x * w));
      bool stripe = ((int)(z * 3 + pos * 0.25f)) % 2;
      cv.fillRect(0, yy, 240, h, stripe ? RGB(40, 130, 60) : RGB(34, 110, 52));
      cv.fillRect(mid - (int)w - (int)(w * 0.12f), yy, (int)(w * 2 + w * 0.24f), h, stripe ? T.white : T.red);
      cv.fillRect(mid - (int)w, yy, (int)(w * 2), h, stripe ? RGB(90, 90, 100) : RGB(80, 80, 92));
      if (stripe) cv.fillRect(mid - (int)(w * 0.02f) - 1, yy, std::max(1, (int)(w * 0.04f)), h, T.white);
    }
    // traffic (far first)
    std::vector<Car> s = cars;
    std::sort(s.begin(), s.end(), [](const Car& a, const Car& b) { return a.z > b.z; });
    for (auto& c : s) {
      if (c.z <= 0.5f || c.z > 300) continue;
      float p = std::min(1.f, 1.0f / (c.z * 0.06f + 1));
      int y = HOR + (int)(p * (135 - HOR)) - (int)(hill * (1 - p) * (1 - p));
      float w = 10 + p * 150;
      int mid = 120 + (int)((curve * 0.06f * (1 - p) * 120) - x * w);
      int cw = std::max(2, (int)(w * 0.3f)), ch = std::max(2, cw * 2 / 3);
      int cxp = mid + (int)(c.x * w);
      cv.fillRect(cxp - cw / 2, y - ch, cw, ch, c.c);
      cv.fillRect(cxp - cw / 2, y - ch, cw, std::max(1, ch / 3), lerpc(c.c, T.white, 0.4f));
      if (cw > 8) { cv.fillRect(cxp - cw / 2, y - 2, 3, 2, T.bg0); cv.fillRect(cxp + cw / 2 - 3, y - 2, 3, 2, T.bg0); }
    }
    // player car
    int bob = speed > 5 ? (millis() / 60) % 2 : 0;
    int tilt = (heldLeft() ? -3 : 0) + (heldRight() ? 3 : 0);
    cv.fillRoundRect(100 + tilt, 112 + bob, 40, 16, 4, T.cyan);
    cv.fillRect(108 + tilt, 106 + bob, 24, 8, RGB(40, 70, 110));
    cv.fillRect(98 + tilt, 124 + bob, 8, 6, T.bg0); cv.fillRect(134 + tilt, 124 + bob, 8, 6, T.bg0);
    cv.fillRect(102 + tilt, 116 + bob, 6, 3, T.red); cv.fillRect(132 + tilt, 116 + bob, 6, 3, T.red);
    char b[48];
    statusBar("NITRO", T.yel);
    snprintf(b, sizeof(b), "%d KM/H", (int)(speed * 3));
    text(4, 16, b, T.white, 1, true);
    snprintf(b, sizeof(b), "%dM", (int)dist);
    text(4, 26, b, T.grey, 1, true);
    snprintf(b, sizeof(b), "%d", (int)ceilf(timeLeft));
    textC(120, 16, b, timeLeft < 10 && (millis() / 250) % 2 ? T.red : T.yel, 2);
    if (over) { panel(50, 50, 140, 46, T.yel, T.bg1); textC(120, 56, "TIME UP", T.yel, 2); snprintf(b, sizeof(b), "%dM  BEST %dM", (int)dist, std::max(best, (int)dist)); textC(120, 76, b, T.white, 1, false); textC(120, 86, "OK = RACE AGAIN", T.grey, 1, false); }
    else if (speed < 2 && dist < 5) textC(120, 70, "HOLD ^ (;) TO GO", T.white, 1, true);
  }
};
App* appNitro = new NitroApp();
