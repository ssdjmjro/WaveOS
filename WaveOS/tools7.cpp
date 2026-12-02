// WAVE OS - CLOCK (desk clock + alarm), QR CODE (text / Wi-Fi login to QR) and PONG (vs CPU or 2 players)
#include "common.h"
#include "audio.h"
#include <sys/time.h>

// =====================================================================================================
// CLOCK: big clock with 4 looks (digits, Matrix rain, warp stars, analog). The time is set by hand (OK)
// and keeps running through sleep; the status bar shows it too. Alarm (A): rings in any app, Z snoozes.
// =====================================================================================================
static bool timeValid() { return time(nullptr) > 1700000000; }

struct ClockApp : App {
  int style = 0;
  bool alarmOn = false; int alarmH = 7, alarmM = 0;
  uint32_t snoozeUntil = 0;  // epoch seconds
  // editing
  enum { VIEW, SET_TIME, SET_ALARM } mode = VIEW;
  int f[5] = {2026, 1, 1, 12, 0}, field = 0;  // y m d h min
  bool ringing = false; uint32_t ringT = 0, lastBeep = 0;
  int lastAlarmMin = -1;
  bool help = false;
  // matrix rain + stars
  int16_t drop[40]; uint8_t dspd[40];
  struct Star { float x, y, z; } stars[60];
  ClockApp() {
    name = "CLOCK";
    for (int i = 0; i < 40; i++) { drop[i] = -random(135); dspd[i] = 2 + random(4); }
    for (auto& s : stars) s = {(float)random(-120, 120), (float)random(-60, 60), (float)(1 + random(100))};
  }
  const char* saveKey() override { return "clock"; }
  void persist(Persist& p) override {
    p.io(style); p.io(alarmOn); p.io(alarmH); p.io(alarmM);
    if (p.loading) { style &= 3; alarmH = constrain(alarmH, 0, 23); alarmM = constrain(alarmM, 0, 59); }
  }
  void enter() override { help = false; if (!timeValid() && mode == VIEW && !ringing) startSetTime(); }

  void startSetTime() {
    time_t t = time(nullptr); struct tm tm; localtime_r(&t, &tm);
    if (timeValid()) { f[0] = tm.tm_year + 1900; f[1] = tm.tm_mon + 1; f[2] = tm.tm_mday; f[3] = tm.tm_hour; f[4] = tm.tm_min; }
    mode = SET_TIME; field = 3;
  }
  void applyTime() {
    struct tm tm = {};
    tm.tm_year = f[0] - 1900; tm.tm_mon = f[1] - 1; tm.tm_mday = f[2]; tm.tm_hour = f[3]; tm.tm_min = f[4]; tm.tm_sec = 0;
    time_t t = mktime(&tm);
    struct timeval tv = {t, 0};
    settimeofday(&tv, nullptr);
    lastAlarmMin = f[3] * 60 + f[4];  // don't ring for the minute we just set
    toast("TIME SET", 900);
  }
  static int daysIn(int y, int m) { static const int D[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31}; return m == 2 && ((y % 4 == 0 && y % 100) || y % 400 == 0) ? 29 : D[m - 1]; }
  void adjust(int d) {
    if (mode == SET_ALARM) {
      if (field == 0) alarmH = (alarmH + d + 24) % 24; else if (field == 1) alarmM = (alarmM + d + 60) % 60; else alarmOn = !alarmOn;
      return;
    }
    static const int LO[5] = {2024, 1, 1, 0, 0}, HI[5] = {2099, 12, 31, 23, 59};
    int hi = field == 2 ? daysIn(f[0], f[1]) : HI[field];
    f[field] += d;
    if (f[field] > hi) f[field] = LO[field]; if (f[field] < LO[field]) f[field] = hi;
    f[2] = std::min(f[2], daysIn(f[0], f[1]));
  }

  // called from the main loop in every app
  void check() {
    if (!timeValid()) return;
    time_t t = time(nullptr);
    if (ringing) {
      if (millis() - lastBeep > 600) { lastBeep = millis(); for (int i = 0; i < 3; i++) Audio::blip(1760, 70, Audio::W_SQUARE, 0.5f); }
      if (millis() - ringT > 120000) { ringing = false; toast("ALARM STOPPED"); }
      return;
    }
    if (!alarmOn) return;
    struct tm tm; localtime_r(&t, &tm);
    int now = tm.tm_hour * 60 + tm.tm_min;
    bool due = (now == alarmH * 60 + alarmM && lastAlarmMin != now) || (snoozeUntil && (uint32_t)t >= snoozeUntil);
    if (due) {
      lastAlarmMin = now; snoozeUntil = 0;
      ringing = true; ringT = millis(); lastBeep = 0;
      if (Music::active() && !Music::paused()) Music::pause(true);
      openApp(this);
    }
  }
  uint32_t secondsToAlarm() {  // for sleep: wake up in time (0 = no alarm)
    if (!alarmOn || !timeValid()) return 0;
    time_t t = time(nullptr);
    if (snoozeUntil > t) return snoozeUntil - t;
    struct tm tm; localtime_r(&t, &tm);
    int nowS = tm.tm_hour * 3600 + tm.tm_min * 60 + tm.tm_sec, aS = alarmH * 3600 + alarmM * 60;
    int d = aS - nowS; if (d <= 0) d += 86400;
    return d;
  }

  bool key(const KeyEv& e) override {
    if (ringing) {
      ringing = false;
      if (e.is('z')) { snoozeUntil = time(nullptr) + 5 * 60; toast("SNOOZE 5 MIN", 1200); }
      else toast("GOOD MORNING!", 1200);
      return true;
    }
    if (help) { help = false; return true; }
    KeyCode k = e.nav();
    if (mode != VIEW) {
      int nf = mode == SET_TIME ? 5 : 3;
      if (k == K_LEFT) { field = (field + nf - 1) % nf; return true; }
      if (k == K_RIGHT || e.code == K_TAB) { field = (field + 1) % nf; return true; }
      if (k == K_UP) { adjust(1); return true; }
      if (k == K_DOWN) { adjust(-1); return true; }
      if (e.code == K_CHAR && e.ch == ' ' && mode == SET_ALARM) { alarmOn = !alarmOn; return true; }
      if (e.code == K_ENTER) {
        if (mode == SET_TIME) applyTime();
        else { char b[32]; snprintf(b, sizeof(b), alarmOn ? "ALARM %02d:%02d ON" : "ALARM OFF", alarmH, alarmM); toast(b, 1200); lastAlarmMin = -1; }
        mode = VIEW; return true;
      }
      if (e.code == K_ESC) { mode = VIEW; return true; }
      return true;
    }
    if (e.code == K_ENTER) { startSetTime(); return true; }
    if (e.code == K_TAB || k == K_RIGHT) { style = (style + 1) % 4; return true; }
    if (k == K_LEFT) { style = (style + 3) % 4; return true; }
    if (e.is('a')) { mode = SET_ALARM; field = 0; if (!alarmOn) alarmOn = true; return true; }
    if (e.code == K_CHAR && e.ch == '?') { help = true; return true; }
    return false;
  }

  void bigTime(int cy, uint16_t c, int sc) {
    time_t t = time(nullptr); struct tm tm; localtime_r(&t, &tm);
    char b[8];
    snprintf(b, sizeof(b), "%02d", cfg.h12 ? (tm.tm_hour + 11) % 12 + 1 : tm.tm_hour); int w = textW("00:00", sc), x = 120 - w / 2;
    text(x, cy, b, c, sc);
    if (tm.tm_sec % 2 == 0) text(x + textW("00", sc) + sc, cy, ":", c, sc);
    snprintf(b, sizeof(b), "%02d", tm.tm_min); text(x + textW("00:", sc) + 2 * sc, cy, b, c, sc);
    snprintf(b, sizeof(b), "%02d", tm.tm_sec); text(x + w + 6, cy + 7 * sc - 8, b, T.grey, 1, false);
    if (cfg.h12) text(x + w + 6, cy, tm.tm_hour < 12 ? "AM" : "PM", T.grey, 1, false);
  }
  void dateLine(int y) {
    time_t t = time(nullptr); struct tm tm; localtime_r(&t, &tm);
    static const char* WD[7] = {"SUNDAY", "MONDAY", "TUESDAY", "WEDNESDAY", "THURSDAY", "FRIDAY", "SATURDAY"};
    static const char* MO[12] = {"JAN", "FEB", "MAR", "APR", "MAY", "JUN", "JUL", "AUG", "SEP", "OCT", "NOV", "DEC"};
    char b[40]; snprintf(b, sizeof(b), "%s %d %s %d", WD[tm.tm_wday], tm.tm_mday, MO[tm.tm_mon], tm.tm_year + 1900);
    textC(120, y, b, T.cyan, 1, false);
  }
  void infoLine() {
    char b[48];
    if (alarmOn) { snprintf(b, sizeof(b), "ALARM %02d:%02d", alarmH, alarmM); text(4, 115, b, T.yel, 1, false); }
    snprintf(b, sizeof(b), "%d%%%s", Batt::pct, Batt::usb ? " USB" : ""); text(236 - textW(b), 115, b, T.dim, 1, false);
    if (Music::active() && !Music::paused()) { String n = baseName(nowPlayingPath()); int d = n.lastIndexOf('.'); if (d > 0) n = n.substring(0, d); n.toUpperCase(); textFit(80, 115, n.c_str(), T.purp, 100, false); }
  }
  void drawMatrix() {
    cv.fillSprite(T.bg0);
    for (int i = 0; i < 40; i++) {
      int x = i * 6;
      for (int k = 0; k < 8; k++) {
        int y = drop[i] - k * 8;
        if (y < 0 || y > 135) continue;
        char ch[2] = {(char)('0' + ((i * 7 + y / 8 + millis() / 300) % 43)), 0};
        text(x, y, ch, k == 0 ? T.white : lerpc(T.bg0, T.green, 1.f - k / 8.f), 1, false);
      }
      drop[i] += dspd[i];
      if (drop[i] - 64 > 135) { drop[i] = -random(60); dspd[i] = 2 + random(4); }
    }
    cv.fillRoundRect(40, 38, 160, 50, 6, T.bg0); frame(40, 38, 160, 50, T.green);
    bigTime(46, T.green, 4);
    dateLine(92);
  }
  void drawStars() {
    cv.fillSprite(T.bg0);
    for (auto& s : stars) {
      s.z -= 1.2f;
      if (s.z <= 1) s = {(float)random(-120, 120), (float)random(-60, 60), 100};
      int x = 120 + (int)(s.x * 60 / s.z), y = 67 + (int)(s.y * 60 / s.z);
      if (x < 0 || x >= 240 || y < 0 || y >= 135) { s.z = 0; continue; }
      uint16_t c = lerpc(T.dim, T.white, 1 - s.z / 100);
      if (s.z < 30) cv.fillRect(x, y, 2, 2, c); else cv.drawPixel(x, y, c);
    }
    bigTime(40, T.white, 4);
    dateLine(86);
  }
  void drawAnalog() {
    background();
    time_t t = time(nullptr); struct tm tm; localtime_r(&t, &tm);
    int cx = 70, cy = 70, r = 48;
    cv.fillCircle(cx, cy, r, T.bg1); cv.drawCircle(cx, cy, r, T.cyan); cv.drawCircle(cx, cy, r - 1, T.cyanD);
    for (int i = 0; i < 12; i++) { float a = i * PI / 6; int l = i % 3 ? 4 : 8; cv.drawLine(cx + sinf(a) * (r - 2), cy - cosf(a) * (r - 2), cx + sinf(a) * (r - 2 - l), cy - cosf(a) * (r - 2 - l), T.white); }
    float sa = tm.tm_sec * PI / 30, ma = (tm.tm_min + tm.tm_sec / 60.f) * PI / 30, ha = ((tm.tm_hour % 12) + tm.tm_min / 60.f) * PI / 6;
    for (int w = -1; w <= 1; w++) cv.drawLine(cx + w, cy, cx + w + sinf(ha) * 26, cy - cosf(ha) * 26, T.white);
    cv.drawLine(cx, cy, cx + sinf(ma) * 38, cy - cosf(ma) * 38, T.cyan); cv.drawLine(cx + 1, cy, cx + 1 + sinf(ma) * 38, cy - cosf(ma) * 38, T.cyan);
    cv.drawLine(cx, cy, cx + sinf(sa) * 42, cy - cosf(sa) * 42, T.red);
    cv.fillCircle(cx, cy, 3, T.red);
    char b[16]; snprintf(b, sizeof(b), "%02d:%02d", tm.tm_hour, tm.tm_min);
    text(132, 40, b, T.white, 3);
    static const char* WD[7] = {"SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT"};
    snprintf(b, sizeof(b), "%s %02d/%02d", WD[tm.tm_wday], tm.tm_mday, tm.tm_mon + 1); text(134, 70, b, T.cyan, 1, false);
  }
  void draw() override {
    if (ringing) {
      bool fl = (millis() / 300) % 2;
      cv.fillSprite(fl ? T.red : T.bg0);
      bigTime(30, T.white, 4);
      textC(120, 80, "WAKE UP!", fl ? T.white : T.red, 2);
      textC(120, 108, "ANY KEY = STOP   Z = SNOOZE 5 MIN", T.white, 1, false);
      return;
    }
    if (mode != VIEW) { drawSet(); return; }
    if (!timeValid()) { background(); statusBar("CLOCK", T.cyan); textC(120, 60, "OK = SET THE TIME", T.white, 1, false); hintBar({{"OK", "SET"}}); return; }
    if (style == 0) { background(); bigTime(34, T.white, 5); dateLine(84); }
    else if (style == 1) drawMatrix();
    else if (style == 2) drawStars();
    else drawAnalog();
    statusBar("CLOCK", T.cyan);
    infoLine();
    hintBar({{"<>", "LOOK"}, {"OK", "SET TIME"}, {"A", "ALARM"}, {"?", "HELP"}});
    if (help) helpOverlay("CLOCK", {"<> TAB  CHANGE THE LOOK", "OK  SET THE TIME", "A  SET THE ALARM", "  ^v CHANGE  <> FIELD", "  SPACE ON/OFF  OK SAVE",
                                    "ALARM RINGS IN ANY APP", "AND WAKES IT FROM SLEEP", "Z  SNOOZE 5 MINUTES", "THE SCREEN STAYS ON HERE", "TIME SHOWS IN THE TOP BAR"});
  }
  void drawSet() {
    background();
    statusBar(mode == SET_TIME ? "SET TIME" : "SET ALARM", T.cyan);
    char b[8];
    auto box = [&](int x, int y, int w, const char* s, bool sel) {
      panel(x, y, w, 26, sel ? T.cyan : T.edge, sel ? lerpc(T.panel, T.cyan, 0.2f) : T.panel);
      textC(x + w / 2, y + 6, s, sel ? T.white : T.grey, 2);
      if (sel) { cv.fillTriangle(x + w / 2 - 4, y - 3, x + w / 2 + 4, y - 3, x + w / 2, y - 7, T.cyan); cv.fillTriangle(x + w / 2 - 4, y + 29, x + w / 2 + 4, y + 29, x + w / 2, y + 33, T.cyan); }
    };
    if (mode == SET_TIME) {
      snprintf(b, sizeof(b), "%04d", f[0]); box(8, 30, 56, b, field == 0);
      snprintf(b, sizeof(b), "%02d", f[1]); box(70, 30, 34, b, field == 1);
      snprintf(b, sizeof(b), "%02d", f[2]); box(110, 30, 34, b, field == 2);
      snprintf(b, sizeof(b), "%02d", f[3]); box(156, 30, 34, b, field == 3);
      snprintf(b, sizeof(b), "%02d", f[4]); box(198, 30, 34, b, field == 4);
      text(186 + 6, 36, ":", T.grey, 2);
      textC(120, 72, "YEAR  MONTH  DAY      HOUR  MIN", T.dim, 1, false);
    } else {
      snprintf(b, sizeof(b), "%02d", alarmH); box(50, 30, 40, b, field == 0);
      text(94, 36, ":", T.grey, 2);
      snprintf(b, sizeof(b), "%02d", alarmM); box(106, 30, 40, b, field == 1);
      box(160, 30, 50, alarmOn ? "ON" : "OFF", field == 2);
    }
    textC(120, 92, "^v CHANGE  <> NEXT  OK SAVE", T.grey, 1, false);
    hintBar({{"^v", "CHANGE"}, {"<>", "FIELD"}, {"OK", "SAVE"}, {"ESC", "CANCEL"}});
  }
  // stay awake while showing the clock (desk clock)
};
static ClockApp* clockApp = new ClockApp();
App* appClock = clockApp;
void clockTick() {
  static bool loaded = false;
  if (!loaded && millis() > 3000) { loaded = true; appStateLoad(clockApp); }  // the alarm works without opening CLOCK first
  clockApp->check();
}
uint32_t clockSecondsToAlarm() { return clockApp->secondsToAlarm(); }

// =====================================================================================================
// QR CODE: type text or a link and show it as a QR code a phone can scan. W = Wi-Fi login QR
// (phones join the network by scanning it). The last code is kept.
// =====================================================================================================
struct QrApp : App {
  enum { EDIT, SHOW, WIFI_SSID, WIFI_PASS } mode = EDIT;
  char txt[121] = "";
  char ssid[33] = "", pass[64] = "";
  bool help = false;
  QrApp() { name = "QR CODE"; }
  const char* saveKey() override { return "qr"; }
  void persist(Persist& p) override { p.io(txt); p.io(ssid); txt[120] = 0; ssid[32] = 0; if (p.loading && txt[0]) mode = SHOW; }
  bool wantsAllKeys() override { return mode != SHOW; }
  char* field() { return mode == WIFI_SSID ? ssid : mode == WIFI_PASS ? pass : txt; }
  int cap() { return mode == WIFI_SSID ? 32 : mode == WIFI_PASS ? 63 : 120; }
  bool key(const KeyEv& e) override {
    if (help) { help = false; return true; }
    if (mode == SHOW) {
      if (e.code == K_ENTER || e.is('e')) { mode = EDIT; return true; }
      if (e.is('w')) { mode = WIFI_SSID; return true; }
      if (e.code == K_CHAR && e.ch == '?') { help = true; return true; }
      return false;
    }
    if (e.code == K_ESC) { if (mode != EDIT || txt[0]) { mode = txt[0] ? SHOW : EDIT; return true; } return false; }
    if (e.code == K_TAB && mode == EDIT) { mode = WIFI_SSID; return true; }
    char* s = field(); int n = strlen(s);
    if (e.code == K_BACK) { if (e.fn) s[0] = 0; else if (n) s[n - 1] = 0; return true; }
    if (e.code == K_ENTER) {
      if (mode == WIFI_SSID) { if (ssid[0]) mode = WIFI_PASS; return true; }
      if (mode == WIFI_PASS) {
        snprintf(txt, sizeof(txt), "WIFI:T:%s;S:%s;P:%s;;", pass[0] ? "WPA" : "nopass", ssid, pass);
        memset(pass, 0, sizeof(pass));  // the password lives only in the code on screen
        mode = SHOW; stateDirty = true; return true;
      }
      if (txt[0]) { mode = SHOW; stateDirty = true; }
      return true;
    }
    if (e.code == K_CHAR && !e.fn && e.ch >= 32 && e.ch < 127 && n < cap()) { s[n] = e.ch; s[n + 1] = 0; return true; }
    return true;
  }
  void draw() override {
    background();
    if (mode == SHOW && txt[0]) {
      cv.fillRect(0, 0, 240, 135, T.bg0);
      cv.fillRoundRect(4, 4, 127, 127, 4, TFT_WHITE);
      cv.qrcode(txt, 8, 8, 119, 1, false);
      bool wifi = !strncmp(txt, "WIFI:", 5);
      text(138, 8, wifi ? "WI-FI LOGIN" : "SCAN ME", T.cyan, 1, false);
      if (wifi) { text(138, 22, "NETWORK:", T.dim, 1, false); textFit(138, 32, ssid, T.white, 98, false); }
      else {  // the text, wrapped
        int len = strlen(txt);
        for (int l = 0; l < 7 && l * 16 < len; l++) { char b[17]; strncpy(b, txt + l * 16, 16); b[16] = 0; text(138, 22 + l * 10, b, T.white, 1, false); }
      }
      text(138, 100, "OK  EDIT", T.dim, 1, false);
      text(138, 110, "W   WI-FI QR", T.dim, 1, false);
      text(138, 120, "?   HELP", T.dim, 1, false);
    } else {
      statusBar(mode == EDIT ? "QR CODE" : "WI-FI QR", T.cyan);
      const char* label = mode == EDIT ? "TEXT OR LINK:" : mode == WIFI_SSID ? "WI-FI NAME (SSID):" : "PASSWORD (EMPTY = OPEN):";
      text(8, 20, label, T.cyan, 1, false);
      panel(4, 32, 232, 52, T.cyan, T.panel);
      const char* s = field(); int len = strlen(s);
      String show = mode == WIFI_PASS ? String(s) : String(s);
      show += (millis() / 400) % 2 ? "_" : " ";
      for (int l = 0; l < 4; l++) {  // last 4 lines of 37 chars
        int start = std::max(0, ((int)show.length() - 1) / 37 - 3) * 37 + l * 37;
        if (start >= (int)show.length()) break;
        text(8, 36 + l * 11, show.substring(start, start + 37).c_str(), T.white, 1, false);
      }
      char b[24]; snprintf(b, sizeof(b), "%d / %d", len, cap()); text(232 - textW(b), 88, b, T.dim, 1, false);
      if (mode == EDIT) textC(120, 100, "OK = MAKE THE QR CODE", T.grey, 1, false);
      else textC(120, 100, mode == WIFI_SSID ? "OK = NEXT" : "OK = MAKE THE WI-FI QR", T.grey, 1, false);
      hintBar({{"OK", "MAKE"}, {"TAB", "WI-FI"}, {"FN+DEL", "CLEAR"}, {"ESC", "BACK"}});
    }
    if (help) helpOverlay("QR CODE", {"TYPE TEXT OR A LINK, OK", "A PHONE CAMERA READS IT", "TAB / W  WI-FI LOGIN QR:", "  NAME, THEN PASSWORD", "  PHONES JOIN BY SCANNING",
                                      "FN+DEL  CLEAR THE TEXT", "UP TO 120 CHARACTERS", "THE PASSWORD IS NOT SAVED"});
  }
};
App* appQr = new QrApp();

// =====================================================================================================
// PONG: first to 7. Left paddle Q / A, right paddle ; . (the arrow keys). 1 = vs CPU, 2 = two players.
// =====================================================================================================
struct PongApp : App {
  bool isGame() override { return true; }
  static constexpr int TOP = 13, BOT = 125, PH = 22;
  float ly = 58, ry = 58, bx = 120, by = 69, vx = 0, vy = 0;
  int sl = 0, sr = 0, mode = 1, level = 1;  // mode 1 CPU, 2 two players; level 0 easy .. 2 hard
  enum { MENU, PLAY, SERVE, OVER } st = MENU;
  uint32_t lastT = 0, serveT = 0; int serveDir = 1;
  int best = 0;
  PongApp() { name = "PONG"; }
  void enter() override { lastT = millis(); if (st == PLAY) st = SERVE, serveT = millis(); best = loadScore("pong"); }
  void newGame() { sl = sr = 0; ly = ry = (TOP + BOT) / 2 - PH / 2; serve(random(2) ? 1 : -1); }
  void serve(int dir) { bx = 120; by = (TOP + BOT) / 2; vx = 0; vy = 0; serveDir = dir; st = SERVE; serveT = millis(); }
  bool held(char c) { for (char h : heldKeys) if (h == c) return true; return false; }
  void tick() override {
    float dt = std::min(0.05f, (millis() - lastT) / 1000.f); lastT = millis();
    if (st == MENU || st == OVER) return;
    float sp = 150 * dt;
    if (held('q')) ly -= sp; if (held('a')) ly += sp;
    if (mode == 2) { if (held(';')) ry -= sp; if (held('.')) ry += sp; }
    else {  // CPU follows the ball, with a reaction limit and a small miss
      float tgt = (vx > 0 ? by : (TOP + BOT) / 2.f) - PH / 2 + (level == 0 ? 7 : level == 1 ? 3 : 0) * sinf(millis() / 400.f);
      float cs = (level == 0 ? 70 : level == 1 ? 105 : 145) * dt;
      ry += constrain(tgt - ry, -cs, cs);
    }
    ly = constrain(ly, (float)TOP, (float)BOT - PH); ry = constrain(ry, (float)TOP, (float)BOT - PH);
    if (st == SERVE) {
      if (millis() - serveT > 900) { st = PLAY; vx = serveDir * 110; vy = (random(2) ? 1 : -1) * (40 + random(50)); }
      return;
    }
    bx += vx * dt; by += vy * dt;
    if (by < TOP + 2) { by = TOP + 2; vy = -vy; Audio::blip(440, 15, Audio::W_SQUARE, 0.15f); }
    if (by > BOT - 2) { by = BOT - 2; vy = -vy; Audio::blip(440, 15, Audio::W_SQUARE, 0.15f); }
    auto hit = [&](float py, int dir) {  // where it hits the paddle sets the angle
      float rel = (by - (py + PH / 2)) / (PH / 2);
      float speed = std::min(320.f, sqrtf(vx * vx + vy * vy) * 1.06f);
      vx = dir * speed * 0.85f; vy = rel * speed * 0.7f;
      Audio::blip(880, 25, Audio::W_SQUARE, 0.2f);
    };
    if (vx < 0 && bx <= 10 && bx >= 4 && by >= ly - 2 && by <= ly + PH + 2) { bx = 10; hit(ly, 1); }
    if (vx > 0 && bx >= 230 && bx <= 236 && by >= ry - 2 && by <= ry + PH + 2) { bx = 230; hit(ry, -1); }
    if (bx < -4 || bx > 244) {
      bool leftScored = bx > 244;
      if (leftScored) sl++; else sr++;
      Audio::blip(leftScored ? 1200 : 300, 120, Audio::W_TRI, 0.25f);
      if (sl >= 7 || sr >= 7) {
        st = OVER;
        if (mode == 1 && sl >= 7 && sr == 0) Trophy::unlock("PONG MASTER");
        if (sl >= 7) { Fx::burst(60, 60, T.green, 30, 90); Fx::text(120, 50, sl >= 7 && mode == 1 ? "YOU WIN!" : "LEFT WINS!", T.green, true); }
        if (mode == 1 && sl >= 7) { int sc = (level + 1) * 10 + (7 - sr); if (sc > best) { best = sc; saveScore("pong", sc); } }
      } else serve(leftScored ? -1 : 1);
    }
  }
  bool key(const KeyEv& e) override {
    if (st == MENU || st == OVER) {
      if (e.code == K_CHAR && (e.ch == '1' || e.ch == '2')) { mode = e.ch - '0'; newGame(); return true; }
      if (e.nav() == K_LEFT) { level = (level + 2) % 3; return true; }
      if (e.nav() == K_RIGHT) { level = (level + 1) % 3; return true; }
      if (e.code == K_ENTER || (e.code == K_CHAR && e.ch == ' ')) { newGame(); return true; }
      return false;
    }
    if (e.code == K_ESC) { st = MENU; return true; }
    return true;  // paddles use held keys
  }
  bool wantsAllKeys() override { return st == PLAY || st == SERVE; }
  void draw() override {
    background(true);
    statusBar("PONG", T.blue);
    cv.drawFastHLine(0, TOP - 1, 240, T.edge); cv.drawFastHLine(0, BOT + 1, 240, T.edge);
    for (int y = TOP; y < BOT; y += 8) cv.fillRect(119, y, 2, 4, T.dim);
    char b[8];
    snprintf(b, sizeof(b), "%d", sl); textC(90, 18, b, T.cyan, 3);
    snprintf(b, sizeof(b), "%d", sr); textC(150, 18, b, mode == 1 ? T.red : T.yel, 3);
    cv.fillRoundRect(4, (int)ly, 4, PH, 2, T.cyan);
    cv.fillRoundRect(232, (int)ry, 4, PH, 2, mode == 1 ? T.red : T.yel);
    if (st == PLAY || st == SERVE) cv.fillRect((int)bx - 2, (int)by - 2, 4, 4, T.white);
    if (st == MENU || st == OVER) {
      panel(14, 44, 212, 66, T.blue, T.bg1);
      if (st == OVER) textC(120, 50, mode == 2 ? (sl > sr ? "LEFT WINS!" : "RIGHT WINS!") : (sl > sr ? "YOU WIN!" : "CPU WINS"), sl > sr ? T.green : T.red, 2);
      else textC(120, 50, "PONG", T.white, 2);
      textC(120, 72, "1 = VS CPU   2 = TWO PLAYERS", T.white, 1, false);
      static const char* LV[3] = {"EASY", "NORMAL", "HARD"};
      char l[32]; snprintf(l, sizeof(l), "< CPU: %s >", LV[level]); textC(120, 84, l, T.yel, 1, false);
      textC(132, 98, "LEFT Q/A  RIGHT ; .", T.dim, 1, false);
      if (best) { snprintf(l, sizeof(l), "BEST %d", best); text(20, 98, l, T.dim, 1, false); }
    }
    hintBar({{"Q A", "LEFT"}, {"; .", "RIGHT"}, {"ESC", "MENU"}});
  }
};
App* appPong = new PongApp();
