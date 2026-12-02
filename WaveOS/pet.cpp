// WAVE OS - PIXEL PET: a little creature that lives in a room on your Cardputer
//   F feed (an apple drops, it runs over and eats)    ENTER / SPACE  pet it (hearts)
//   B throw the ball (it fetches)                     P  CATCH mini game (earns coins + fun)
//   C clean (poops appear over time)   S sleep / wake   M medicine when it's sick
//   H buy / change hats with coins     N name it        < >  walk it      shake: it gets dizzy
//   V talk to it: the microphone listens and it reacts to your voice (WAVE OS 2)
// Saved in /waveos/pet.txt (older saves still load).
#include "common.h"
#include "audio.h"

struct PetApp : App {
  // ---- stats (0..100)
  float food = 80, fun = 80, energy = 80, clean = 80, love = 20;
  uint32_t ageMin = 0, coins = 0;
  int hat = 0, hatsOwned = 1;  // bit mask, bit 0 = no hat
  bool sick = false, sleeping = false;
  String petName = "BLIP";
  // ---- room
  float x = 64, tx = 64, vy = 0, jumpY = 0;
  int face = 1;                                   // 1 right, -1 left
  int poops = 0; float poopX[3] = {}; float poopAcc = 0;
  float apX = -1, apY = 0;                        // falling / lying apple
  float ballX = -1, ballY = 0, ballVX = 0, ballVY = 0; bool carrying = false;
  struct Heart { float x, y; uint32_t t; };
  std::vector<Heart> hearts;
  String say; uint32_t sayT = 0, sayDur = 0;
  uint32_t lastT = 0, lastSave = 0, eatT = 0, wanderT = 0, dizzyT = 0, petT = 0, cleanT = 0, hungerZeroT = 0, cureT = 0;
  int petBurst = 0;
  bool listening = false; uint32_t talkT0 = 0, heardT = 0, replyT = 0; int talkReplies = 0;
  // ---- catch game
  bool game = false; uint32_t gameT0 = 0, spawnT = 0; int score = 0, gameOverShown = 0;
  struct Drop { float x, y, v; int kind; };      // 0 treat, 1 gold, 2 rotten
  std::vector<Drop> drops;
  // ---- naming
  bool naming = false; String nameIn;
  bool help = false, loaded = false;

  static constexpr int FLOOR = 104, ROOM_L = 6, ROOM_R = 122;
  PetApp() { name = "PET"; }

  // ------------------------------------------------------------------ save / load
  void load() {
    File f = SD.open("/waveos/pet.txt");
    if (!f) return;
    String l = f.readStringUntil('\n'); f.close();
    unsigned age = 0, co = 0; int sk = 0, pp = 0, n = 0; char nm[16] = "";
    int got = sscanf(l.c_str(), "%f %f %f %f %u %f %u %d %d %d %d %15s%n", &food, &fun, &energy, &clean, &age, &love, &co, &hat, &hatsOwned, &sk, &pp, nm, &n);
    if (got < 5) { food = fun = energy = clean = 80; return; }
    ageMin = age;
    if (got >= 11) { coins = co; sick = sk; poops = pp; }  // newer save (older ones stop after the age)
    else { love = 20; hat = 0; hatsOwned = 1; }
    if (got >= 12 && nm[0]) petName = nm;
    poops = constrain(poops, 0, 3); love = constrain(love, 0.f, 100.f); hat = constrain(hat, 0, 3); hatsOwned |= 1; if (!(hatsOwned & (1 << hat))) hat = 0;
    for (int i = 0; i < poops; i++) poopX[i] = 20 + random(90);
    food = std::max(20.f, food - 10); fun = std::max(20.f, fun - 10);  // a little time passed while away
  }
  void save() {
    if (!sdOK) return;
    char b[128];
    snprintf(b, sizeof(b), "%.1f %.1f %.1f %.1f %u %.1f %u %d %d %d %d %s\n", food, fun, energy, clean, (unsigned)ageMin, love, (unsigned)coins, hat, hatsOwned,
             (int)sick, poops, petName.c_str());
    sdWriteAsync("/waveos/pet.txt", new String(b));
  }
  void enter() override {
    if (!loaded) { loaded = true; load(); }
    lastT = millis(); help = false;
    talkSay(mood() == 0 ? "I MISSED YOU..." : "HI! IT'S ME, " + petName + "!", 1800);
  }
  void leave() override { game = false; if (listening) { listening = false; Mic::stop(); } save(); }

  // ------------------------------------------------------------------ helpers
  int mood() { float m = (food + fun + energy + clean) / 4; if (sick) m -= 25; return m > 70 ? 2 : m > 40 ? 1 : 0; }
  int stage() { return ageMin < 30 ? 0 : ageMin < 180 ? 1 : 2; }
  void talkSay(const String& s, uint32_t ms = 1500) { say = s; sayT = millis(); sayDur = ms; }
  void add(float& v, float d) { v = constrain(v + d, 0.f, 100.f); }
  bool busy() { return game || naming; }
  void heartsAt(float hx, float hy, int n) { for (int i = 0; i < n; i++) hearts.push_back({hx - 8 + (float)random(16), hy - (float)random(6), millis() + i * 120}); }
  bool shakeDetected() {
    static uint32_t t = 0; if (millis() - t < 120) return false; t = millis();
    float ax, ay, az; if (!imuAccel(ax, ay, az)) return false;
    return sqrtf(ax * ax + ay * ay + az * az) > 2.4f;
  }

  // ------------------------------------------------------------------ time passing
  void tick() override {
    uint32_t now = millis();
    float dt = (now - lastT) / 60000.f;  // minutes
    float sec = (now - lastT) / 1000.f;
    lastT = now;
    static float ageAcc = 0;
    ageAcc += dt; if (ageAcc >= 1) { ageMin += (int)ageAcc; ageAcc -= (int)ageAcc; }
    if (sleeping) { add(energy, 12 * dt); add(food, -1 * dt); if (energy >= 100) { sleeping = false; talkSay("GOOD MORNING!"); } }
    if (listening && Mic::active()) {  // it hears you
      float l = Mic::level();
      if (l > -38) { if (!talkT0) talkT0 = now; heardT = now; }
      else if (now - heardT > 500) talkT0 = 0;
      if (sleeping && l > -18) { sleeping = false; add(energy, -5); talkSay("HUH?! WHO'S THERE?", 1500); }
      else if (!sleeping && talkT0 && now - talkT0 > 600 && now - replyT > 2200) {
        replyT = now;
        add(love, 2); add(fun, 3);
        Trophy::unlock("TALK TO ME");
        heartsAt(x, FLOOR - 30, l > -20 ? 1 : 2);
        static const char* R[] = {"I HEAR YOU!", "TELL ME MORE!", "REALLY?!", "HEHE", "YOU SOUND NICE", "OOOH!", "?!", "I LIKE YOUR VOICE"};
        talkSay(l > -12 ? "TOO LOUD! >_<" : R[(talkReplies++) % 8], 1900);
        Serial.printf("[pet] heard you (%.0f dBFS)\n", l);
        face = 1;
      }
    }
    else {
      add(food, -3 * dt); add(fun, -4 * dt); add(energy, -2.5f * dt); add(clean, -(2 + poops * 2) * dt); add(love, -0.3f * dt);
      poopAcc += dt;
      if (poopAcc > 25 + random(20) && poops < 3) { poopAcc = 0; poopX[poops++] = constrain(x - face * 14, (float)ROOM_L + 6, (float)ROOM_R - 6); add(clean, -10); }
    }
    if (food <= 0) { if (!hungerZeroT) hungerZeroT = now; } else hungerZeroT = 0;
    if (!sick && (clean < 12 || (hungerZeroT && now - hungerZeroT > 30UL * 60000))) { sick = true; talkSay("I DON'T FEEL WELL... (M)", 2500); }
    if (now - lastSave > 60000) { lastSave = now; save(); }

    if (game) { gameTick(sec); return; }
    // shake: dizzy
    if (!sleeping && shakeDetected() && now - dizzyT > 1500) { dizzyT = now; add(fun, love > 50 ? 2 : -1); talkSay(love > 50 ? "WHEEE!" : "WHOA, STOP!", 1200); Audio::blip(500, 120, Audio::W_TRI, 0.2f); }
    // apple falls, then the pet walks over and eats it
    if (apX >= 0) {
      if (apY < FLOOR - 4) apY = std::min((float)FLOOR - 4, apY + 140 * sec);
      else tx = apX;
      if (fabsf(x - apX) < 6 && apY >= FLOOR - 4 && !carrying) { apX = -1; eatT = now; add(food, 25); heartsAt(x, FLOOR - 30, 1); Audio::blip(330, 50, Audio::W_SQUARE, 0.2f); Audio::blip(260, 50, Audio::W_SQUARE, 0.2f); talkSay("YUM!", 900); }
    }
    // ball: bounces, then it fetches it back to the middle
    if (ballX >= 0 && !carrying) {
      ballVY += 260 * sec; ballX += ballVX * sec; ballY += ballVY * sec;
      if (ballY > FLOOR - 3) { ballY = FLOOR - 3; ballVY = -ballVY * 0.55f; ballVX *= 0.8f; if (fabsf(ballVY) > 20) Audio::blip(700, 15, Audio::W_SINE, 0.1f); }
      if (ballX < ROOM_L + 3) { ballX = ROOM_L + 3; ballVX = -ballVX; } if (ballX > ROOM_R - 3) { ballX = ROOM_R - 3; ballVX = -ballVX; }
      if (fabsf(ballVY) < 20 && ballY >= FLOOR - 4) tx = ballX;
      if (fabsf(x - ballX) < 7 && ballY > FLOOR - 14) { carrying = true; tx = 64; }
    }
    if (love >= 99.5f) Trophy::unlock("BEST FRIENDS");
    if (carrying && fabsf(x - 64) < 3) { carrying = false; ballX = -1; add(fun, 10); add(energy, -3); add(love, 2); heartsAt(x, FLOOR - 30, 2); talkSay("AGAIN! (B)", 1200); }
    // wander
    if (!sleeping && apX < 0 && ballX < 0 && now - wanderT > 3000 + (uint32_t)random(4000)) { wanderT = now; if (random(3)) tx = ROOM_L + 14 + random(ROOM_R - ROOM_L - 28); }
    // walk
    if (!sleeping && fabsf(tx - x) > 1) { float sp = (carrying || apX >= 0 || ballX >= 0 ? 60 : 25) * sec; float d = constrain(tx - x, -sp, sp); x += d; face = d > 0 ? 1 : -1; }
    // little hop when happy
    if (jumpY > 0 || vy != 0) { vy += 300 * sec; jumpY -= vy * sec; if (jumpY <= 0) { jumpY = 0; vy = 0; } }
    // needs, said now and then
    if (!sleeping && now - sayT > 9000 && !random(40)) {
      if (sick) talkSay("COUGH... (M)");
      else if (food < 30) talkSay("I'M HUNGRY (F)");
      else if (energy < 25) talkSay("SO SLEEPY... (S)");
      else if (poops) talkSay("IT STINKS! (C)");
      else if (fun < 35) talkSay("PLAY WITH ME! (P / B)");
      else if (mood() == 2) { static const char* H[] = {"LA LA LA", "I LOVE YOU!", "BEST DAY EVER", "PET ME? (OK)", "THROW THE BALL! (B)"}; talkSay(H[random(5)]); }
    }
    hearts.erase(std::remove_if(hearts.begin(), hearts.end(), [&](const Heart& h) { return now - h.t > 1400 && now > h.t; }), hearts.end());
  }

  // ------------------------------------------------------------------ CATCH mini game
  void gameStart() {
    if (sick) { talkSay("TOO SICK TO PLAY (M)"); return; }
    if (energy < 15) { talkSay("TOO TIRED... (S)"); return; }
    game = true; gameT0 = spawnT = millis(); score = 0; drops.clear(); x = 64; apX = -1; ballX = -1; carrying = false;
  }
  void gameTick(float sec) {
    uint32_t now = millis();
    uint32_t el = now - gameT0;
    if (el > 25000) {
      game = false; drops.clear();
      int gain = std::min(40, score * 3);
      add(fun, gain); add(energy, -8); add(love, 3); coins += std::max(0, score);
      char b[40]; snprintf(b, sizeof(b), "SCORE %d  +%d COINS!", score, std::max(0, score)); talkSay(b, 2500);
      heartsAt(x, FLOOR - 30, 3);
      Audio::blip(880, 80, Audio::W_SQUARE, 0.2f); Audio::blip(1320, 120, Audio::W_SQUARE, 0.2f);
      return;
    }
    // move with held < > (or ; /) keys
    bool L = false, R = false;
    for (char c : heldKeys) { if (c == ',') L = true; if (c == '/') R = true; }
    float sp = 140 * sec;
    if (L) { x -= sp; face = -1; } if (R) { x += sp; face = 1; }
    x = constrain(x, 10.f, 228.f);
    uint32_t every = 700 - std::min<uint32_t>(400, el / 60);
    if (now - spawnT > every) {
      spawnT = now;
      int r = random(10);
      drops.push_back({(float)(12 + random(216)), 14.f, (float)(45 + random(30) + el / 500), r == 0 ? 1 : r < 3 ? 2 : 0});
    }
    for (auto& d : drops) d.y += d.v * sec;
    for (auto it = drops.begin(); it != drops.end();) {
      if (it->y > FLOOR - 22 && it->y < FLOOR && fabsf(it->x - x) < 14) {
        if (it->kind == 2) { score = std::max(0, score - 2); Audio::blip(150, 120, Audio::W_SQUARE, 0.25f); talkSay("YUCK!", 600); }
        else { score += it->kind == 1 ? 3 : 1; Audio::blip(it->kind == 1 ? 1500 : 1000, 40, Audio::W_SINE, 0.25f); }
        it = drops.erase(it);
      } else if (it->y > FLOOR + 6) it = drops.erase(it);
      else ++it;
    }
  }

  // ------------------------------------------------------------------ keys
  bool wantsAllKeys() override { return naming; }
  bool key(const KeyEv& e) override {
    if (help) { help = false; return true; }
    if (naming) {
      if (e.code == K_ESC) { naming = false; return true; }
      if (e.code == K_ENTER) { nameIn.trim(); nameIn.toUpperCase(); if (nameIn.length()) { petName = nameIn; save(); talkSay("I'M " + petName + "!"); } naming = false; return true; }
      if (e.code == K_BACK) { if (nameIn.length()) nameIn.remove(nameIn.length() - 1); return true; }
      if (e.code == K_CHAR && !e.fn && e.ch > 32 && e.ch < 127 && nameIn.length() < 10) nameIn += (char)toupper(e.ch);  // one word, no spaces
      return true;
    }
    if (game) {
      if (e.code == K_ESC) { game = false; drops.clear(); talkSay("AWW..."); return true; }
      return true;  // movement uses held keys
    }
    KeyCode k = e.nav();
    if (k == K_LEFT || k == K_RIGHT) { if (!sleeping) { tx = constrain(x + (k == K_LEFT ? -20.f : 20.f), (float)ROOM_L + 10, (float)ROOM_R - 10); wanderT = millis(); } return true; }
    if (e.code == K_ENTER || (e.code == K_CHAR && e.ch == ' ')) { petIt(); return true; }
    if (e.code != K_CHAR || e.fn) return false;
    char c = tolower(e.ch);
    if (c == '?') { help = true; return true; }
    if (sleeping && c != 's') { talkSay("SHHH... SLEEPING (S = WAKE)", 1200); return true; }
    switch (c) {
      case 'f':
        if (food > 92) { talkSay("I'M FULL!"); return true; }
        if (apX < 0) { apX = ROOM_L + 12 + random(ROOM_R - ROOM_L - 24); apY = 16; Audio::blip(880, 40, Audio::W_TRI, 0.2f); }
        return true;
      case 'b':
        if (sick) { talkSay("TOO SICK TO PLAY (M)"); return true; }
        if (ballX < 0 && !carrying) { ballX = x; ballY = FLOOR - 30; ballVX = (random(2) ? 1 : -1) * (60 + random(60)); ballVY = -120; talkSay("I'LL GET IT!", 900); }
        return true;
      case 'p': gameStart(); return true;
      case 'c':
        if (!poops && clean > 90) { talkSay("ALREADY CLEAN!"); return true; }
        clean = 100; poops = 0; cleanT = millis(); Audio::blip(1320, 80, Audio::W_SINE, 0.2f); talkSay("SPARKLY!", 1000);
        if (sick && food > 10) { sick = false; talkSay("I FEEL BETTER!"); }
        return true;
      case 's': sleeping = !sleeping; talkSay(sleeping ? "GOOD NIGHT" : "MORNING!"); return true;
      case 'm':
        if (!sick) { talkSay("I'M NOT SICK!"); return true; }
        sick = false; cureT = millis(); add(food, 5); Audio::blip(523, 80, Audio::W_SINE, 0.2f); Audio::blip(784, 120, Audio::W_SINE, 0.2f); talkSay("THANKS, I FEEL BETTER!", 1500);
        return true;
      case 'h': nextHat(); return true;
      case 'n': naming = true; nameIn = ""; return true;
      case 'v':
        listening = !listening;
        if (listening && !Mic::start(16000)) { listening = false; talkSay("I CAN'T HEAR (NO MIC)", 1400); return true; }
        if (!listening) Mic::stop();
        talkSay(listening ? "I'M LISTENING... TALK TO ME!" : "BYE BYE!", 1400);
        return true;
    }
    return false;
  }
  void petIt() {
    uint32_t now = millis();
    if (sleeping) { talkSay("ZZZ... (PURR)", 900); return; }
    petBurst = now - petT < 2500 ? petBurst + 1 : 1;
    petT = now;
    if (petBurst > 8) { talkSay("OK OK, ENOUGH!", 1000); add(fun, -1); return; }
    add(love, 1.5f); add(fun, 2);
    heartsAt(x, FLOOR - 32, 1);
    Audio::blip(600 + random(200), 60, Audio::W_TRI, 0.15f);
    if (petBurst == 3) { jumpY = 0.1f; vy = -100; talkSay(love > 70 ? "I LOVE YOU!" : "HEHE!", 900); }
  }
  void nextHat() {
    static const char* HN[4] = {"NO HAT", "CAP", "BOW", "CROWN"};
    static const int PRICE[4] = {0, 10, 20, 50};
    int n = (hat + 1) % 4;
    if (!(hatsOwned & (1 << n))) {
      if ((int)coins < PRICE[n]) {  // can't afford: skip to the next owned one, tell the price
        char b[40]; snprintf(b, sizeof(b), "%s COSTS %d COINS (P)", HN[n], PRICE[n]); talkSay(b, 1600);
        n = 0; for (int i = 1; i <= 3; i++) { int m = (hat + i) % 4; if (hatsOwned & (1 << m)) { n = m; break; } }
        hat = n; return;
      }
      coins -= PRICE[n]; hatsOwned |= 1 << n;
      char b[40]; snprintf(b, sizeof(b), "BOUGHT A %s!", HN[n]); talkSay(b); heartsAt(x, FLOOR - 32, 2);
    }
    hat = n; save();
  }

  // ------------------------------------------------------------------ drawing
  void drawPet(int cx, int base, float bob) {
    int st = stage(), sz = st == 0 ? 12 : st == 1 ? 15 : 18;
    uint16_t body = st == 2 ? T.purp : st == 1 ? T.blue : T.cyan;
    if (sick) body = lerpc(body, RGB(120, 200, 80), 0.55f);
    int cy = base - sz - (int)jumpY + (int)bob;
    cv.fillEllipse(cx, base + 2, sz, 3, T.bg2);
    cv.fillRoundRect(cx - sz, cy - sz, sz * 2, sz * 2, sz / 2, body);
    cv.fillRoundRect(cx - sz + 3, cy - sz + 3, sz * 2 - 6, 4, 2, lerpc(body, T.white, 0.35f));
    if (st >= 1) { cv.fillTriangle(cx - sz + 2, cy - sz, cx - sz + 8, cy - sz, cx - sz + 4, cy - sz - 6, body);
                   cv.fillTriangle(cx + sz - 2, cy - sz, cx + sz - 8, cy - sz, cx + sz - 4, cy - sz - 6, body); }
    // feet walking
    bool walking = fabsf(tx - x) > 1 && !sleeping;
    int fp = walking ? ((millis() / 150) % 2) * 2 : 0;
    cv.fillRect(cx - sz / 2 - 2, base - 3 - fp - (int)jumpY, 5, 3, lerpc(body, T.bg0, 0.3f));
    cv.fillRect(cx + sz / 2 - 3, base - 3 - (walking ? 2 - fp : 0) - (int)jumpY, 5, 3, lerpc(body, T.bg0, 0.3f));
    // eyes (look the way it walks)
    int ey = cy - 3, ex = face * 2;
    uint32_t now = millis();
    bool dizzy = now - dizzyT < 1500, blink = (now / 150) % 27 == 0;
    if (sleeping || blink) { cv.drawFastHLine(cx - 8 + ex, ey, 5, T.bg0); cv.drawFastHLine(cx + 3 + ex, ey, 5, T.bg0); }
    else if (dizzy) { for (int s = -1; s <= 1; s += 2) { int ox = cx + s * 6; cv.drawLine(ox - 2, ey - 2, ox + 2, ey + 2, T.bg0); cv.drawLine(ox - 2, ey + 2, ox + 2, ey - 2, T.bg0); } }
    else { cv.fillRect(cx - 7 + ex, ey - 3, 4, 5, T.bg0); cv.fillRect(cx + 3 + ex, ey - 3, 4, 5, T.bg0); cv.drawPixel(cx - 6 + ex, ey - 2, T.white); cv.drawPixel(cx + 4 + ex, ey - 2, T.white); }
    if (now - petT < 900 && !sleeping) { cv.fillCircle(cx - 10, ey + 4, 2, RGB(255, 120, 160)); cv.fillCircle(cx + 10, ey + 4, 2, RGB(255, 120, 160)); }  // blush
    // mouth
    int my = cy + 6;
    bool chewing = now - eatT < 800;
    if (chewing) { int o = ((now / 120) % 2) ? 3 : 1; cv.fillEllipse(cx + ex, my + 1, 3, o, T.bg0); }
    else { int m = mood();
      if (m == 2) { cv.drawLine(cx - 4 + ex, my, cx + ex, my + 3, T.bg0); cv.drawLine(cx + ex, my + 3, cx + 4 + ex, my, T.bg0); }
      else if (m == 1) cv.drawFastHLine(cx - 3 + ex, my + 1, 7, T.bg0);
      else { cv.drawLine(cx - 4 + ex, my + 3, cx + ex, my, T.bg0); cv.drawLine(cx + ex, my, cx + 4 + ex, my + 3, T.bg0); } }
    // hat
    int hy = cy - sz;
    if (hat == 1) { cv.fillRoundRect(cx - 9, hy - 6, 18, 7, 3, T.red); cv.fillRect(cx + face * 6 - 4, hy - 1, 12, 2, T.red); }
    else if (hat == 2) { cv.fillTriangle(cx + 6, hy + 1, cx + 1, hy - 4, cx + 1, hy + 5, RGB(255, 120, 200)); cv.fillTriangle(cx + 6, hy + 1, cx + 11, hy - 4, cx + 11, hy + 5, RGB(255, 120, 200)); cv.fillCircle(cx + 6, hy + 1, 2, T.white); }
    else if (hat == 3) { cv.fillRect(cx - 8, hy - 3, 16, 4, T.yel); for (int i = 0; i < 3; i++) cv.fillTriangle(cx - 8 + i * 6, hy - 3, cx - 2 + i * 6, hy - 3, cx - 5 + i * 6, hy - 9, T.yel); cv.drawPixel(cx, hy - 1, T.red); }
    if (carrying) cv.fillCircle(cx + face * (sz - 2), cy + 6, 3, T.red);
    if (sleeping) { int z = (now / 400) % 3; text(cx + sz - 2, cy - sz - 6 - z * 4, "Z", T.white, 1, false); }
    if (sick) text(cx - sz - 8, cy - sz, "~", RGB(120, 200, 80), 1, false);
  }
  void bubble(int cx, int y, const char* s) {
    int w = std::min(textW(s) + 8, 236);
    int bx = constrain(cx - w / 2, 2, 238 - w);
    panel(bx, y, w, 12, T.white, T.bg1);
    cv.fillTriangle(constrain(cx, bx + 6, bx + w - 6) - 3, y + 11, constrain(cx, bx + 6, bx + w - 6) + 3, y + 11, constrain(cx, bx + 6, bx + w - 6), y + 15, T.white);
    textFit(bx + 4, y + 2, s, T.white, w - 6, false);
  }
  void bar(int x0, int y, const char* n, float v, uint16_t c) {
    text(x0, y, n, T.grey, 1, false);
    cv.fillRect(x0 + 34, y + 1, 64, 5, T.dim);
    cv.fillRect(x0 + 34, y + 1, (int)(64 * v / 100), 5, v < 25 ? T.red : c);
  }
  void drawGame() {
    background();
    statusBar("CATCH!", T.yel);
    cv.drawFastHLine(0, FLOOR + 1, 240, T.edge);
    for (auto& d : drops) {
      int dx = (int)d.x, dy = (int)d.y;
      if (d.kind == 0) { cv.fillCircle(dx, dy, 4, T.red); cv.drawFastVLine(dx, dy - 7, 3, T.green); }
      else if (d.kind == 1) { cv.fillCircle(dx, dy, 4, T.yel); cv.drawPixel(dx - 1, dy - 1, T.white); }
      else { cv.fillCircle(dx, dy, 4, RGB(110, 90, 50)); cv.drawPixel(dx + 1, dy - 5, RGB(120, 200, 80)); cv.drawPixel(dx - 2, dy - 6, RGB(120, 200, 80)); }
    }
    drawPet((int)x, FLOOR, 0);
    char b[32];
    int left = std::max(0, (int)(25 - (millis() - gameT0) / 1000));
    snprintf(b, sizeof(b), "SCORE %d", score); text(6, 15, b, T.white, 1, false);
    snprintf(b, sizeof(b), "%ds", left); text(234 - textW(b), 15, b, left < 6 ? T.red : T.grey, 1, false);
    textC(120, 25, "RED +1  GOLD +3  BROWN -2", T.dim, 1, false);
    hintBar({{"HOLD < >", "MOVE"}, {"ESC", "STOP"}});
  }
  void draw() override {
    if (game) { drawGame(); return; }
    background();
    char t[24]; snprintf(t, sizeof(t), "PET  %s", petName.c_str());
    statusBar(t, T.green);
    // room
    uint16_t wall = sleeping ? lerpc(T.bg0, T.blueD, 0.25f) : lerpc(T.bg1, T.blueD, 0.35f);
    cv.fillRect(ROOM_L - 4, 14, ROOM_R - ROOM_L + 8, FLOOR - 13, wall);
    cv.fillRect(ROOM_L - 4, FLOOR + 1, ROOM_R - ROOM_L + 8, 18, sleeping ? lerpc(T.bg0, T.bg2, 0.5f) : lerpc(T.bg2, T.purpD, 0.3f));
    frame(ROOM_L - 4, 14, ROOM_R - ROOM_L + 8, FLOOR - 13 + 19, T.edge);
    // window (night when sleeping)
    cv.fillRect(ROOM_R - 30, 22, 22, 16, sleeping ? RGB(10, 14, 40) : RGB(120, 190, 255));
    frame(ROOM_R - 31, 21, 24, 18, T.grey); cv.drawFastVLine(ROOM_R - 20, 22, 16, T.grey);
    if (sleeping) { cv.fillCircle(ROOM_R - 14, 27, 3, T.yel); cv.fillCircle(ROOM_R - 13, 26, 3, RGB(10, 14, 40)); }
    for (int i = 0; i < poops; i++) { int px = (int)poopX[i]; cv.fillCircle(px, FLOOR - 1, 3, RGB(120, 80, 40)); cv.fillCircle(px, FLOOR - 4, 2, RGB(120, 80, 40)); if ((millis() / 300 + i) % 2) cv.drawPixel(px + 3, FLOOR - 9, T.dim); }
    if (millis() - cleanT < 900) for (int i = 0; i < 8; i++) cv.drawCircle(ROOM_L + 10 + (i * 37 + millis() / 20) % (ROOM_R - ROOM_L - 20), FLOOR - 4 - (i * 13 + millis() / 15) % 70, 2 + i % 3, T.cyan);
    if (apX >= 0) { cv.fillCircle((int)apX, (int)apY, 4, T.red); cv.drawFastVLine((int)apX, (int)apY - 7, 3, T.green); }
    if (ballX >= 0 && !carrying) { cv.fillCircle((int)ballX, (int)ballY, 3, T.red); cv.drawPixel((int)ballX - 1, (int)ballY - 1, T.white); }
    float bob = sleeping ? 0 : sinf(millis() / 300.f) * 1.5f;
    drawPet((int)x, FLOOR, bob);
    if (listening) { cv.fillRoundRect(ROOM_L, 16, 60, 10, 3, T.red); text(ROOM_L + 4, 18, "LISTENING", T.white, 1, false); for (int i = 0; i < 4; i++) { int h = (int)constrain((Mic::level() + 50 - i * 8) / 4.f, 0.f, 6.f); cv.fillRect(ROOM_L + 64 + i * 3, 25 - h, 2, h, T.red); } }
    for (auto& h : hearts) {
      if (millis() < h.t) continue;
      float a = (millis() - h.t) / 1400.f;
      int hx = (int)h.x, hy = (int)(h.y - a * 26);
      uint16_t c = lerpc(RGB(255, 90, 140), T.bg0, a);
      cv.fillCircle(hx - 2, hy, 2, c); cv.fillCircle(hx + 2, hy, 2, c); cv.fillTriangle(hx - 4, hy + 1, hx + 4, hy + 1, hx, hy + 5, c);
    }
    if (millis() - sayT < sayDur && say.length()) bubble((int)x, 17, say.c_str());
    // stats
    int px = 132;
    panel(px - 4, 14, 110, 74, T.edge);
    bar(px, 18, "FOOD", food, T.green);
    bar(px, 28, "FUN", fun, T.yel);
    bar(px, 38, "SLEEP", energy, T.cyan);
    bar(px, 48, "CLEAN", clean, T.blue);
    bar(px, 58, "LOVE", love, RGB(255, 110, 160));
    char b[32];
    static const char* ST[3] = {"BABY", "KID", "ADULT"};
    snprintf(b, sizeof(b), "%s %uH%02uM", ST[stage()], (unsigned)(ageMin / 60), (unsigned)(ageMin % 60)); text(px, 70, b, T.grey, 1, false);
    snprintf(b, sizeof(b), "%u COINS", (unsigned)coins); text(px, 78, b, T.yel, 1, false);
    int m = mood();
    text(px, 92, sick ? "SICK! PRESS M" : m == 2 ? "HAPPY :)" : m == 1 ? "OK" : "NEEDS YOU!", sick || m == 0 ? T.red : T.white, 1, false);
    text(px, 106, "? = MORE THINGS", T.dim, 1, false);
    hintBar({{"F", "FEED"}, {"OK", "PET"}, {"B", "BALL"}, {"P", "GAME"}, {"C", "CLEAN"}, {"S", "SLEEP"}});
    if (naming) {
      panel(20, 44, 200, 40, T.green, T.bg1);
      text(26, 49, "NAME YOUR PET (OK = SAVE)", T.green, 1, false);
      text(26, 66, (nameIn + ((millis() / 400) % 2 ? "_" : " ")).c_str(), T.white, 2);
    }
    if (help)
      helpOverlay("PIXEL PET", {"F  FEED (AN APPLE DROPS)", "OK SPC  PET IT", "B  THROW THE BALL", "P  CATCH GAME: COINS + FUN",
                                "C  CLEAN UP THE POOP", "S  SLEEP / WAKE", "M  MEDICINE WHEN SICK", "H  HATS (BUY WITH COINS)", "N  NAME IT", "V  TALK TO IT (MICROPHONE)", "< >  WALK IT", "SHAKE  IT GETS DIZZY"});
  }
};

App* appPet = new PetApp();
