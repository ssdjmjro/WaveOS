// WAVE OS 2 - trophies (achievements) and play statistics, with the TROPHIES app (in FUN).
// Saved to /waveos/trophies.txt: one line of unlocked bits, then "app seconds opens" lines.
#include "common.h"
#include "audio.h"

namespace Trophy {
struct Def { const char* name; const char* how; const char* scoreKey; int need; };
// scoreKey + need: unlocked automatically when that best score reaches it (saveScore)
static const Def DEFS[] = {
    {"FIRST STEPS", "OPEN 10 DIFFERENT APPS", nullptr, 0},
    {"EXPLORER", "OPEN 40 DIFFERENT APPS", nullptr, 0},
    {"NIGHT OWL", "PLAY AFTER MIDNIGHT", nullptr, 0},
    {"SNAKE CHARMER", "SNAKE: 200 POINTS", "snake", 200},
    {"LINE CLEARER", "BLOCKS: 5000 POINTS", "blocks", 5000},
    {"MERGE MIND", "MERGE: 5000 POINTS", "2048", 5000},
    {"ROCK BREAKER", "ROCKS: 3000 POINTS", "rocks", 3000},
    {"STAR PILOT", "STARFALL: 2000 POINTS", "starfall", 2000},
    {"SPRINTER", "RUNNER: 1000 POINTS", "runner", 1000},
    {"SKY HIGH", "GLIDER: 30 POINTS", "flappy", 30},
    {"MAZE RUNNER", "MAZE: LEVEL 10", "maze", 10},
    {"ROAD HOPPER", "HOPPER: 50 POINTS", "hopper", 50},
    {"PLATFORM HERO", "JUMPER: REACH WORLD 5", "jumper", 5},
    {"ACE", "SKY ACE: 20000 POINTS", "skyace", 20000},
    {"SPEED DEMON", "NITRO: 5000 M", "nitro", 5000},
    {"GEM CUTTER", "GEMS: 5000 POINTS", "gems", 5000},
    {"IN TUNE", "TUNE A STRING IN TUNER", nullptr, 0},
    {"VOICE MEMO", "SAVE A RECORDING", nullptr, 0},
    {"ROBOT VOICE", "PLAY WITH VOICE FX", nullptr, 0},
    {"TOO LOUD", "SOUND METER OVER 100 DB", nullptr, 0},
    {"CLAPPER", "10 CLAPS IN A ROW", nullptr, 0},
    {"BEST FRIENDS", "PIXEL PET: FULL LOVE", nullptr, 0},
    {"TALK TO ME", "TALK TO YOUR PET", nullptr, 0},
    {"ARTIST", "SAVE A DOODLE", nullptr, 0},
    {"NUMBER WIZARD", "SOLVE A SUDOKU", nullptr, 0},
    {"AQUARIST", "FEED THE FISH 20 TIMES", nullptr, 0},
    {"DAILY HABIT", "DAILY: 3 DAYS IN A ROW", "daily", 3},
    {"PYROTECHNIC", "LAUNCH 100 FIREWORKS", nullptr, 0},
    {"MARATHON", "PLAY FOR 1 HOUR IN TOTAL", nullptr, 0},
    {"DJ", "PLAY 20 SONGS", nullptr, 0},
    {"PONG MASTER", "WIN PONG 7-0", nullptr, 0},
    {"COLLECTOR", "UNLOCK 20 TROPHIES", nullptr, 0},
    {"TAG READER", "SCAN AN NFC TAG", nullptr, 0},
    {"WAVE OR PARTICLE", "WATCH WHICH SLIT", nullptr, 0},
};
static constexpr int N = sizeof(DEFS) / sizeof(DEFS[0]);
static uint64_t got = 0;
static bool loaded = false, dirty = false;
struct Stat { String app; uint32_t sec; uint16_t opens; };
static std::vector<Stat> stats;
static String curApp;
static uint32_t curT = 0, saveT = 0;
static uint32_t songs = 0;

static void load() {
  if (loaded) return;
  loaded = true;
  if (!sdOK) return;
  File f = SD.open("/waveos/trophies.txt");
  if (!f) return;
  String l = f.readStringUntil('\n');
  got = strtoull(l.c_str(), nullptr, 16);
  l = f.readStringUntil('\n');
  songs = l.toInt();
  while (f.available()) {
    l = f.readStringUntil('\n');
    int a = l.indexOf(' '), b = l.lastIndexOf(' ');
    if (a <= 0 || b <= a) continue;
    stats.push_back({l.substring(0, a), (uint32_t)l.substring(a + 1, b).toInt(), (uint16_t)l.substring(b + 1).toInt()});
  }
}
static void save() {
  if (!sdOK || !dirty) return;
  dirty = false;
  String* s = new String();
  char b[40];
  snprintf(b, sizeof(b), "%llx\n%u\n", (unsigned long long)got, (unsigned)songs);
  *s += b;
  for (auto& st : stats) { snprintf(b, sizeof(b), " %u %u\n", (unsigned)st.sec, st.opens); *s += st.app + b; }
  sdWriteAsync("/waveos/trophies.txt", s);
}
int count() { load(); int n = 0; for (int i = 0; i < N; i++) if (got >> i & 1) n++; return n; }
int total() { return N; }
bool has(int i) { load(); return got >> i & 1; }

void unlock(int i) {
  load();
  if (i < 0 || i >= N || (got >> i & 1)) return;
  got |= 1ull << i;
  dirty = true;
  char b[48]; snprintf(b, sizeof(b), "TROPHY: %s", DEFS[i].name);
  toast(b, 2200);
  Fx::burst(120, 60, T.yel, 30, 90, 1);
  Fx::ring(120, 60, T.yel);
  Audio::blip(784, 90, Audio::W_SQUARE, 0.3f); Audio::blip(988, 90, Audio::W_SQUARE, 0.3f); Audio::blip(1319, 200, Audio::W_SQUARE, 0.3f);
  Serial.printf("[trophy] %s\n", DEFS[i].name);
  if (count() >= 20) unlock(31);
  save();
}
void unlock(const char* name) { for (int i = 0; i < N; i++) if (!strcmp(DEFS[i].name, name)) { unlock(i); return; } }
void score(const char* key, int v) { for (int i = 0; i < N; i++) if (DEFS[i].scoreKey && !strcmp(DEFS[i].scoreKey, key) && v >= DEFS[i].need) unlock(i); }
void songPlayed() { load(); songs++; dirty = true; if (songs >= 20) unlock("DJ"); }

static Stat* stat(const String& a) {
  for (auto& s : stats) if (s.app == a) return &s;
  stats.push_back({a, 0, 0});
  return &stats.back();
}
// called by openApp(): count opens and time spent per app
void opened(const char* app) {
  load();
  uint32_t now = millis();
  if (curApp.length()) stat(curApp)->sec += (now - curT) / 1000;
  curApp = app; curT = now;
  if (!strcmp(app, "HOME")) { save(); return; }
  stat(curApp)->opens++;
  dirty = true;
  int apps = 0; for (auto& s : stats) if (s.opens) apps++;
  if (apps >= 10) unlock("FIRST STEPS");
  if (apps >= 40) unlock("EXPLORER");
  time_t t = time(nullptr);
  if (t > 1700000000) { struct tm tm; localtime_r(&t, &tm); if (tm.tm_hour < 4) unlock("NIGHT OWL"); }
}
void tick() {
  uint32_t now = millis();
  if (now - saveT < 60000) return;
  saveT = now;
  if (curApp.length()) { stat(curApp)->sec += (now - curT) / 1000; curT = now; dirty = true; }
  uint32_t all = 0; for (auto& s : stats) if (s.app != "HOME") all += s.sec;
  if (all >= 3600) unlock("MARATHON");
  save();
}
void flush() { if (curApp.length()) { stat(curApp)->sec += (millis() - curT) / 1000; curT = millis(); dirty = true; } save(); }

// =====================================================================================================
// TROPHIES app
// =====================================================================================================
struct TrophyApp : App {
  int tab = 0, sel = 0, top = 0;
  TrophyApp() { name = "TROPHIES"; }
  void enter() override { load(); flush(); }
  bool key(const KeyEv& e) override {
    KeyCode k = e.nav();
    if (e.code == K_TAB || k == K_LEFT || k == K_RIGHT) { tab ^= 1; sel = top = 0; return true; }
    int n = tab == 0 ? N : (int)stats.size();
    if (k == K_UP && n) { sel = (sel + n - 1) % n; return true; }
    if (k == K_DOWN && n) { sel = (sel + 1) % n; return true; }
    return false;
  }
  void draw() override {
    background();
    char t[32]; snprintf(t, sizeof(t), tab == 0 ? "TROPHIES %d/%d" : "PLAY STATS", count(), N);
    statusBar(t, T.yel);
    panel(4, 15, 232, 95, T.edge);
    const int rows = tab == 0 ? 4 : 7;
    if (sel < top) top = sel;
    if (sel >= top + rows) top = sel - rows + 1;
    if (tab == 0) {
      for (int r = 0; r < rows && top + r < N; r++) {
        int i = top + r, y = 18 + r * 23;
        bool on = got >> i & 1, s = i == sel;
        if (s) cv.fillRect(6, y - 1, 228, 22, lerpc(T.panel, T.yel, 0.15f));
        // cup
        uint16_t c = on ? T.yel : T.dim;
        cv.fillRoundRect(12, y + 2, 14, 9, 2, c);
        cv.fillRect(17, y + 11, 4, 4, c);
        cv.fillRect(14, y + 15, 10, 3, c);
        cv.drawCircle(11, y + 6, 3, c); cv.drawCircle(27, y + 6, 3, c);
        text(34, y + 2, on ? DEFS[i].name : "???", on ? T.white : T.grey, 1, false);
        text(34, y + 12, DEFS[i].how, on ? T.yel : T.dim, 1, false);
      }
    } else {
      std::vector<Stat> s = stats;
      std::sort(s.begin(), s.end(), [](const Stat& a, const Stat& b) { return a.sec > b.sec; });
      uint32_t all = 0; for (auto& x : s) if (x.app != "HOME") all += x.sec;
      int row = 0;
      for (int i = top; i < (int)s.size() && row < rows; i++, row++) {
        int y = 19 + row * 13;
        bool sl = i == sel;
        if (sl) cv.fillRect(6, y - 2, 228, 12, lerpc(T.panel, T.cyan, 0.15f));
        textFit(10, y, s[i].app.c_str(), sl ? T.white : T.grey, 96, false);
        float f = all ? std::min(1.f, s[i].sec / (float)std::max<uint32_t>(1, s[0].sec)) : 0;
        cv.fillRect(108, y + 2, (int)(70 * f), 4, gradc(f));
        char b[20]; snprintf(b, sizeof(b), "%s %ux", fmtTime(s[i].sec).c_str(), s[i].opens);
        text(232 - textW(b), y, b, sl ? T.cyan : T.dim, 1, false);
      }
      char b[48]; snprintf(b, sizeof(b), "TOTAL %s  SONGS %u", fmtTime(all).c_str(), (unsigned)songs);
      text(8, 112, b, T.dim, 1, false);
    }
    hintBar({{"<>", tab ? "TROPHIES" : "STATS"}, {"^v", "SCROLL"}, {"ESC", "BACK"}});
  }
};
}  // namespace Trophy
App* appTrophies = new Trophy::TrophyApp();
