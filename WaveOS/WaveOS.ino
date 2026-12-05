#include <functional>
// =====================================================================
//  WAVE OS  -  custom firmware for the M5Stack Cardputer ADV
//  DAP + synth/looper + IR remote + tools + notes + games
// =====================================================================
#include "common.h"
#include "boot_img.h"
#include "audio.h"
#include <SPI.h>
#include <esp_sleep.h>
#include <esp_system.h>
#include <esp_core_dump.h>
#include <driver/gpio.h>
#include <esp_task_wdt.h>
extern TaskHandle_t loopTaskHandle;
extern bool loopTaskWDTEnabled;
void wdtFeed() { if (loopTaskWDTEnabled && xTaskGetCurrentTaskHandle() == loopTaskHandle) esp_task_wdt_reset(); }
#include <new>

SET_LOOP_TASK_STACK_SIZE(12 * 1024);

M5Canvas cv(&M5Cardputer.Display);
bool sdOK = false;
Settings cfg;
bool pausedGame = false;  // the pause menu of a game (ESC in GAMES)
int transDir = 1;         // app switch slide direction
uint32_t transT = 0;
static int pauseSel = 0;
static SPIClass sdSPI(HSPI);
static App* cur = nullptr;

// ------------------------------------------------------------------ util
String fmtTime(uint32_t s) {
  char b[12];
  if (s >= 3600) snprintf(b, sizeof(b), "%u:%02u:%02u", s / 3600, (s / 60) % 60, s % 60);
  else snprintf(b, sizeof(b), "%u:%02u", s / 60, s % 60);
  return String(b);
}
void ensureDir(const char* p) {
  if (sdOK && !SD.exists(p)) SD.mkdir(p);
}
String baseName(const String& p) {
  int i = p.lastIndexOf('/');
  String n = i >= 0 ? p.substring(i + 1) : p;
  int d = n.lastIndexOf('.');
  return d > 0 ? n.substring(0, d) : n;
}
String parentName(const String& p) {
  int i = p.lastIndexOf('/');
  if (i <= 0) return "SD CARD";
  String d = p.substring(0, i);
  int j = d.lastIndexOf('/');
  return j >= 0 ? d.substring(j + 1) : d;
}
bool imuAccel(float& ax, float& ay, float& az) {
  if (!M5.Imu.isEnabled()) return false;
  M5.Imu.update();
  return M5.Imu.getAccel(&ax, &ay, &az);
}

static String settingsText() {
  char b[400];
  snprintf(b, sizeof(b), "volume=%d\nmaxvol=%d\nbright=%d\ntheme=%d\nclick=%d\nirrx=%d\nshake=%d\ndim=%d\nsleep=%d\nmidich=%d\nrot=%d\nmusicoff=%d\nmute=%d\nbootsound=%d\n"
           "wall=%d\nclicktype=%d\nh12=%d\nbattpct=%d\nname=%s\nmicgain=%d\n",
           cfg.volume, cfg.maxVol, cfg.bright, cfg.theme, cfg.click, cfg.irRx, cfg.shake, cfg.dimSec, cfg.sleepMin, cfg.midiCh, cfg.rot, cfg.musicOff, cfg.mute, cfg.bootSound,
           cfg.wall, cfg.clickType, cfg.h12, cfg.battPct, cfg.userName, cfg.micGain);
  return String(b);
}
void saveSettings() {  // now (used before deep sleep)
  if (!sdOK) return;
  ensureDir("/waveos");
  sdWriteNow("/waveos/settings.txt", settingsText());
}
void saveSettingsLater() {  // in the background (volume keys, settings screen)
  if (!sdOK) return;
  ensureDir("/waveos");
  sdWriteAsync("/waveos/settings.txt", new String(settingsText()));
}
void loadSettings() {
  if (!sdOK) return;
  File f = SD.open("/waveos/settings.txt");
  if (!f) return;
  while (f.available()) {
    String l = f.readStringUntil('\n');
    int e = l.indexOf('=');
    if (e < 0) continue;
    String k = l.substring(0, e);
    int v = l.substring(e + 1).toInt();
    if (k == "volume") cfg.volume = constrain(v, 0, 255);
    else if (k == "maxvol") cfg.maxVol = constrain(v, 30, 255);
    else if (k == "bright") cfg.bright = constrain(v, 10, 255);
    else if (k == "theme") cfg.theme = constrain(v, 0, 7);
    else if (k == "mono") cfg.theme = v ? 1 : 0;
    else if (k == "click") cfg.click = v;
    else if (k == "irrx") cfg.irRx = (v == 2) ? 2 : 1;
    else if (k == "shake") cfg.shake = v;
    else if (k == "dim") cfg.dimSec = constrain(v, 0, 250);
    else if (k == "sleep") cfg.sleepMin = constrain(v, 0, 120);
    else if (k == "midich") cfg.midiCh = constrain(v, 1, 16);
    else if (k == "rot") cfg.rot = (v == 1) ? 1 : 3;
    else if (k == "musicoff") cfg.musicOff = constrain(v, 0, 250);
    else if (k == "mute") cfg.mute = v;
    else if (k == "bootsound") cfg.bootSound = v;
    else if (k == "wall") cfg.wall = constrain(v, 0, 4);
    else if (k == "clicktype") cfg.clickType = constrain(v, 0, 3);
    else if (k == "h12") cfg.h12 = v;
    else if (k == "battpct") cfg.battPct = v;
    else if (k == "micgain") cfg.micGain = constrain(v, 0, 4);
    else if (k == "name") { String n = l.substring(e + 1); n.trim(); n.toUpperCase(); strlcpy(cfg.userName, n.c_str(), sizeof(cfg.userName)); }
  }
  f.close();
  cfg.volume = std::min(cfg.volume, cfg.maxVol);
  cfg.mono = cfg.theme == 1;
}

// ------------------------------------------------------------------ display orientation
// always landscape (240 wide): NORMAL = first landscape rotation, FLIPPED = the other one
void applyRotation() {
  int land[2] = {1, 3}, n = 0;
  for (int r = 0; r < 4 && n < 2; r++) {
    M5Cardputer.Display.setRotation(r);
    if (M5Cardputer.Display.width() > M5Cardputer.Display.height()) land[n++] = r;
  }
  M5Cardputer.Display.setRotation(cfg.rot == 3 ? land[0] : land[1]);
  invalidateFrame();
  Serial.printf("[waveos] using rotation %d (%dx%d)\n", M5Cardputer.Display.getRotation(), (int)M5Cardputer.Display.width(), (int)M5Cardputer.Display.height());
}

void memLog(const char* where) {
  Serial.printf("[mem] %s free=%u maxblock=%u minfree=%u app=%s\n", where, (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getMaxAllocHeap(),
                (unsigned)ESP.getMinFreeHeap(), cur ? cur->name : "-");
  if (!sdOK) return;
  File f = SD.open("/waveos/mem.txt", FILE_APPEND);
  if (f && f.size() > 16000) { f.close(); SD.remove("/waveos/mem.txt"); f = SD.open("/waveos/mem.txt", FILE_WRITE); }  // don't grow forever
  if (f) { f.printf("%s v%s free=%u maxblock=%u minfree=%u app=%s\n", where, FW_VER, (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getMaxAllocHeap(), (unsigned)ESP.getMinFreeHeap(), cur ? cur->name : "-"); f.close(); }
}

// ------------------------------------------------------------------ app switching
void openApp(App* a) {
  if (!a || a == cur) return;
  uint32_t t0 = millis();
  if (cur) { if (cur->stateDirty) appStateSave(cur); cur->leave(); }
  uint32_t t1 = millis();
  App* from = cur;
  cur = a;
  Fx::clear();
  pausedGame = false;
  extern int transDir; extern uint32_t transT;
  transDir = (from && (a == appHome || from->parent == a)) ? -1 : 1;  // back = slide in from the left
  transT = millis();
  Trophy::opened(a->name);
  try { appStateLoad(cur); cur->enter(); }
  catch (std::bad_alloc&) { char b[40]; snprintf(b, sizeof(b), "OUT OF MEMORY (%uK)", (unsigned)(ESP.getMaxAllocHeap() / 1024)); toast(b, 2500); memLog("oom-open"); cur = appHome; }
  uint32_t t2 = millis();
  if (t2 - t0 > 80) Serial.printf("[perf] slow switch %s leave=%ums -> %s enter=%ums\n", from ? from->name : "-", (unsigned)(t1 - t0), cur->name, (unsigned)(t2 - t1));
}
void goBack() { openApp(cur && cur->parent ? cur->parent : appHome); }
void goHome() { openApp(appHome); }

// ===================================================================== HOME (+ global search)
struct HomeApp : App {
  struct Item { const char* n; int icon; App** target; };
  static constexpr int N = 12;
  Item items[N] = {{"MUSIC", IC_MUSIC, &appMusic}, {"SYNTH", IC_SYNTH, &appSynth}, {"DRUMS", IC_DRUMS, &appDrums},
                   {"IR", IC_IR, &appIR}, {"NFC", IC_NFC, &appNfc},
                   {"TOOLS", IC_TOOLS, &appTools}, {"NOTES", IC_NOTES, &appNotes}, {"GAMES", IC_GAMES, &appGames},
                   {"FUN", IC_FUN, &appFun}, {"LAB", IC_LAB, &appLab}, {"MIC", IC_MIC, &appMic}, {"SETUP", IC_SETUP, &appSettings}};
  int sel = 0;
  float anim = 0, phase = 0;
  // search
  bool searching = false;
  String q;
  struct Res { int type; int idx; String label; };  // 0 app, 1 song, 2 note
  std::vector<Res> res;
  int rsel = 0;
  HomeApp() { name = "HOME"; }
  bool wantsAllKeys() override { return searching; }
  uint16_t acc(int i) {
    switch (i) {
      case 0: return T.cyan; case 1: return T.purp; case 2: return T.pink;
      case 3: return T.red; case 4: return T.yel; case 5: return T.green; case 6: return T.blue; case 7: return T.green; case 8: return T.pink; case 9: return T.red; default: return T.grey;
    }
  }
  const char* sub(int i) {
    static char b[40];
    switch (i) {
      case 0:
        if (Music::active()) { snprintf(b, sizeof(b), "%s %s", Music::paused() ? "PAUSED" : "PLAYING", fmtTime((uint32_t)Music::pos()).c_str()); return b; }
        return "WAV MP3 FLAC AAC";
      case 1: return Looper::playing ? "LOOPER RUNNING" : "ARP CHORDS LOOPER";
      case 2: return Drums::playing ? "BEAT RUNNING" : "16 STEP DRUM MACHINE";
      case 3: return "TV  LEARN  RECEIVE  .IR";
      case 4: return "PN532 READ WRITE TAGS";
      case 5: return "CALC CLOCK QR";
      case 6: return "MARKDOWN ON SD";
      case 7: return "21 GAMES";
      case 8: return "GEMS AQUARIUM DAILY";
      case 9: return "9 TOYS: SLITS + MORE";
      case 10: return Mic::active() ? "LISTENING" : "RECORD TUNE MEASURE";
      default: return "SOUND SCREEN THEME";
    }
  }
  void runSearch() {
    res.clear(); rsel = 0;
    if (!q.length()) return;
    String lq = q; lq.toLowerCase();
    for (int i = 0; i < N; i++) { String n = items[i].n; n.toLowerCase(); if (n.indexOf(lq) >= 0) res.push_back({0, i, String("APP  ") + items[i].n}); }
    const char* extra[][2] = {{"CALC", "c"}, {"GRAPH", "g"}, {"RESISTOR", "r"}, {"ELEC", "e"}, {"TIMER", "t"}, {"SNAKE", "s"}, {"MERGE", "2"},
                              {"BLOCKS", "b"}, {"BRICKS", "o"}, {"GLIDER", "f"}, {"TYPING", "t"}, {"RHYTHM", "y"},
                              {"STARFALL", "x"}, {"MINES", "m"}, {"DUEL", "d"}, {"ECHO", "h"}, {"RUNNER", "u"},
                              {"MAZE", "z"}, {"FOUR", "4"}, {"TANKS", "k"}, {"ROCKS", "q"}, {"HOPPER", "p"},
                              {"SUDOKU", "1"}, {"WORDS", "2"}, {"PET", "3"}, {"DOODLE", "5"}, {"TIC TAC TOE", "6"}, {"BUBBLES", "7"}, {"ORACLE", "8"},
                              {"FLASHLIGHT", "l"}, {"MORSE", "o"}, {"FIVE", ""}, {"CODE", ""}, {"LIGHTS", ""}, {"SLIDE", ""},
                              {"REFLEX", ""}, {"LIFE", ""}, {"METRONOME", ""}, {"LEVEL", ""}, {"CONVERT", ""}, {"DECIDE", ""}, {"METER", ""}, {"MULTIMETER", ""}, {"VOLTMETER", ""}, {"FILES", ""}, {"FILE MANAGER", ""}, {"CLOCK", ""}, {"ALARM", ""}, {"QR CODE", ""}, {"PONG", ""}, {"FIREWORKS", ""}, {"SAND", ""}, {"FRACTAL", ""}, {"LAVA", ""}, {"SHAPES", ""}, {"RECORDER", ""}, {"VOICE MEMO", ""}, {"TUNER", ""}, {"GUITAR TUNER", ""}, {"SOUND METER", ""}, {"DECIBEL", ""}, {"CLAP", ""}, {"SPECTRUM", ""}, {"VOICE FX", ""},
                              {"JUMPER", ""}, {"PLATFORMER", ""}, {"SKY ACE", ""}, {"NITRO", ""}, {"RACING", ""}, {"GEMS", ""}, {"MATCH 3", ""}, {"AQUARIUM", ""}, {"FISH", ""}, {"DAILY", ""}, {"TROPHIES", ""}, {"STATS", ""}, {"GALAXY", ""}, {"PENDULUM", ""}, {"VISUALIZER", ""}, {"ELEMENTS", ""}, {"PERIODIC TABLE", ""}, {"CHEMISTRY", ""}, {"SLITS", ""}, {"DOUBLE SLIT", ""}, {"INTERFERENCE", ""}, {"NFC", ""}, {"PN532", ""}, {"RFID", ""}};
    for (int i = 0; i < (int)(sizeof(extra) / sizeof(extra[0])); i++) { String n = extra[i][0]; n.toLowerCase(); if (n.indexOf(lq) >= 0) res.push_back({3, i, String("APP  ") + extra[i][0]}); }
    std::vector<int> songs;
    searchSongs(q, songs, 6);
    for (int s : songs) res.push_back({1, s, "SONG " + baseName(songPath(s))});
    std::vector<String> notes;
    notesList(notes);
    for (auto& n : notes) { String l = n; l.toLowerCase(); if (l.indexOf(lq) >= 0 && res.size() < 14) res.push_back({2, 0, "NOTE " + n}); }
  }
  void openRes(const Res& r) {
    searching = false;
    if (r.type == 0) openApp(*items[r.idx].target);
    else if (r.type == 1) playSong(r.idx);
    else if (r.type == 2) openNote(r.label.substring(5));
    else {
      App* sub[] = {appCalc, appGraph, appResistor, appElec, appTimer, appSnake, app2048, appBlocks, appBreakout, appFlappy, appTyping, appRhythm,
                    appStarfall, appMines, appDuel, appEcho, appRunner, appMaze, appFour, appTanks, appRocks, appHopper,
                    appSudoku, appWords, appPet, appDoodle, appTtt, appBubbles, appOracle, appFlash, appMorse,
                    appFive, appCode, appLights, appSlide, appReflex, appLife, appMetro, appLevel, appConvert, appDecide, appMeter, appMeter, appMeter, appFiles, appFiles, appClock, appClock, appQr, appPong, appFireworks, appSand, appFractal, appLava, appShapes,
                    appRecorder, appRecorder, appTuner, appTuner, appSoundMeter, appSoundMeter, appSoundMeter, appSoundMeter, appVoiceFx,
                    appJumper, appJumper, appSkyAce, appNitro, appNitro, appGems, appGems, appAquarium, appAquarium, appDaily, appTrophies, appTrophies, appGalaxy, appPendulum, appVisualizer, appElements, appElements, appElements, appSlits, appSlits, appSlits, appNfc, appNfc, appNfc};
      openApp(sub[r.idx]);
    }
  }
  bool key(const KeyEv& e) override {
    if (searching) {
      KeyCode k = e.navFn();
      if (e.code == K_ESC) { searching = false; return true; }
      if (e.code == K_BACK) { if (q.length()) q.remove(q.length() - 1); if (!q.length()) searching = false; runSearch(); return true; }
      if (k == K_UP && !res.empty()) { rsel = (rsel + res.size() - 1) % res.size(); return true; }
      if (k == K_DOWN && !res.empty()) { rsel = (rsel + 1) % res.size(); return true; }
      if (e.code == K_ENTER && !res.empty()) { openRes(res[rsel]); return true; }
      if (e.code == K_CHAR && !e.fn && e.ch >= 32 && q.length() < 20) { q += e.ch; runSearch(); }
      return true;
    }
    KeyCode k = e.nav();
    if (k == K_LEFT || k == K_UP) { sel = (sel + N - 1) % N; return true; }
    if (k == K_RIGHT || k == K_DOWN) { sel = (sel + 1) % N; return true; }
    if (k == K_ENTER) { openApp(*items[sel].target); return true; }
    if (e.code == K_CHAR && isdigit((unsigned char)e.ch)) { sel = e.ch == '0' ? N - 1 : e.ch - '1'; openApp(*items[sel].target); return true; }  // 1-9, 0 = SETUP (MIC: arrows / search)
    if (e.code == K_CHAR && isalpha((unsigned char)e.ch) && !e.fn) { searching = true; q = String(e.ch); runSearch(); return true; }
    if (k == K_ESC) return true;
    return false;
  }
  void draw() override {
    float d = sel - anim;
    if (d > N / 2.f) anim += N;
    if (d < -N / 2.f) anim -= N;
    anim += (sel - anim) * 0.35f;
    if (fabsf(sel - anim) < 0.01f) anim = sel;
    phase += 0.03f;
    background();
    if (cfg.userName[0]) { char g[24]; snprintf(g, sizeof(g), "HI %s", cfg.userName); statusBar(g, T.cyan); } else statusBar("HOME", T.cyan);
    int cx = 120;
    for (int k = -3; k <= 3; k++) {
      int i = ((int)roundf(anim) + k + N * 10) % N;
      float rel = ((int)roundf(anim) + k) - anim;
      int x = cx + (int)(rel * 58);
      float ad = fabsf(rel);
      if (ad < 0.5f || x < -20 || x > 260) continue;
      uint16_t c = lerpc(acc(i), T.bg1, ad < 1.5f ? 0.45f : 0.7f);
      panel(x - 14, 34, 28, 28, lerpc(T.edge, T.bg0, ad < 1.5f ? 0.3f : 0.6f));
      drawIcon(x - 8, 40, items[i].icon, 1, c);
    }
    int ci = ((int)roundf(anim) + N * 10) % N;
    float rel = roundf(anim) - anim;
    int x = cx + (int)(rel * 58);
    uint16_t c = acc(ci);
    float pulse = 0.5f + 0.5f * sinf(phase * 2.2f);
    panel(x - 26, 22, 52, 52, c, lerpc(T.panel, c, 0.06f + 0.06f * pulse));
    frame(x - 27, 21, 54, 54, lerpc(T.bg0, c, 0.25f + 0.25f * pulse));
    frame(x - 28, 20, 56, 56, lerpc(T.bg0, c, 0.1f * pulse));
    drawIcon(x - 16, 32 + (int)roundf(sinf(phase * 1.6f) * 1.5f), items[ci].icon, 2, c);
    textC(cx, 80, items[sel].n, T.white, 2);
    textC(cx, 97, sub(sel), T.grey);
    for (int i = 0; i < N; i++) {
      int dx = cx - N * 4 + i * 8;
      cv.fillRect(dx, 108, i == sel ? 4 : 2, 2, i == sel ? T.cyan : T.dim);
    }
    {  // today line: date, trophies
      char b[48];
      time_t t = time(nullptr);
      if (t > 1700000000) {
        struct tm tm; localtime_r(&t, &tm);
        static const char* D[7] = {"SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT"};
        static const char* M[12] = {"JAN", "FEB", "MAR", "APR", "MAY", "JUN", "JUL", "AUG", "SEP", "OCT", "NOV", "DEC"};
        snprintf(b, sizeof(b), "%s %d %s   TROPHIES %d/%d", D[tm.tm_wday], tm.tm_mday, M[tm.tm_mon], Trophy::count(), Trophy::total());
      } else snprintf(b, sizeof(b), "WAVE OS %s   TROPHIES %d/%d", FW_VER, Trophy::count(), Trophy::total());
      textC(cx, 113, b, T.dim, 1, false);
    }
    hintBar({{"<>", "MOVE"}, {"OK", "OPEN"}, {"0-9", "JUMP"}, {"A-Z", "SEARCH"}});
    if (searching) {
      panel(14, 16, 212, 106, T.cyan, T.bg1);
      frame(13, 15, 214, 108, lerpc(T.bg0, T.cyan, 0.3f));
      text(20, 21, "SEARCH:", T.cyan);
      text(70, 21, (q + ((millis() / 400) % 2 ? "_" : "")).c_str(), T.white);
      if (res.empty()) textC(120, 60, "NO RESULTS", T.dim);
      int top = std::max(0, rsel - 7);
      for (int r = 0; r < 8 && top + r < (int)res.size(); r++) {
        int i = top + r, y = 34 + r * 11;
        bool s = i == rsel;
        if (s) cv.fillRect(16, y - 2, 208, 11, lerpc(T.panel, T.cyan, 0.25f));
        uint16_t tc = res[i].type == 1 ? T.cyan : (res[i].type == 2 ? T.green : T.yel);
        text(20, y, res[i].label.substring(0, 4).c_str(), tc, 1, false);
        textFit(52, y, res[i].label.substring(5).c_str(), s ? T.white : T.grey, 168, false);
      }
    }
  }
};

// ===================================================================== card menu (Tools / Games), scrolls
struct MenuApp : App {
  struct Item { const char* n; const char* d; int icon; App** target; };
  std::vector<Item> items;
  uint16_t (*accent)();
  int sel = 0;
  float anim = 0;
  MenuApp(const char* nm, std::vector<Item> it, uint16_t (*a)()) : items(it), accent(a) { name = nm; }
  bool key(const KeyEv& e) override {
    KeyCode k = e.nav();
    int n = items.size();
    if (k == K_LEFT || k == K_UP) { sel = (sel + n - 1) % n; return true; }
    if (k == K_RIGHT || k == K_DOWN) { sel = (sel + 1) % n; return true; }
    if (k == K_ENTER) { openApp(*items[sel].target); return true; }
    if (e.code == K_CHAR && e.ch >= '1' && e.ch < '1' + std::min(n, 9)) { sel = e.ch - '1'; openApp(*items[sel].target); return true; }
    if (e.code == K_CHAR && e.ch == '0' && n >= 10) { sel = 9; openApp(*items[sel].target); return true; }  // 10th: SETUP
    return false;
  }
  void draw() override {
    background();
    uint16_t a = accent();
    statusBar(name, a);
    int n = items.size();
    int w = 70, step = 78;
    float target = n <= 3 ? (n - 1) / 2.f : constrain((float)sel, 1.f, n - 2.f);
    anim += (target - anim) * 0.35f;
    for (int i = 0; i < n; i++) {
      int x = 120 - w / 2 + (int)((i - anim) * step), y = 22;
      if (x < -w || x > 240) continue;
      bool s = i == sel;
      if (s) { panel(x, y, w, 76, a, lerpc(T.panel, a, 0.1f)); frame(x - 1, y - 1, w + 2, 78, lerpc(T.bg0, a, 0.35f)); }
      else panel(x, y, w, 76, T.edge);
      drawIcon(x + w / 2 - 16, y + 10, items[i].icon, 2, s ? a : lerpc(a, T.bg1, 0.45f));
      for (int r = 0; r < 2; r++) {                       // keep both lines inside the card
        const char* t = r ? items[i].d : items[i].n;
        uint16_t c = r ? (s ? a : T.dim) : (s ? T.white : T.grey);
        if (textW(t) <= w - 4) textC(x + w / 2, y + 50 + r * 12, t, c, 1, !r);
        else textFit(x + 2, y + 50 + r * 12, t, c, w - 4, !r);
      }
    }
    for (int i = 0; i < n && n > 3; i++) cv.fillRect(120 - n * 4 + i * 8, 104, i == sel ? 4 : 2, 2, i == sel ? a : T.dim);
    hintBar({{"<>", "MOVE"}, {"OK", "OPEN"}, {"ESC", "BACK"}});
  }
};
static uint16_t accYel() { return T.yel; }
static uint16_t accBlue() { return T.blue; }
static uint16_t accGreen() { return T.green; }
static uint16_t accPink() { return T.pink; }
static uint16_t accRed() { return T.red; }

// ===================================================================== SETTINGS
void keyClick() {  // the key click sound picked in SETUP
  switch (cfg.clickType) {
    case 1: Audio::blip(2000, 12, Audio::W_SINE, 0.14f); break;                                 // BEEP
    case 2: Audio::blip(700, 10, Audio::W_TRI, 0.10f); break;                                    // SOFT
    case 3: Audio::blip(180, 6, Audio::W_SQUARE, 0.2f); Audio::blip(3200, 4, Audio::W_SQUARE, 0.08f); break;  // TYPEWRITER
    default: Audio::blip(1400, 8, Audio::W_SQUARE, 0.12f); break;                                // TICK
  }
}
struct SettingsApp : App {
  enum Item { VOLUME, MAXVOL, BRIGHT, THEME, WALL, NAME, CLICK, CLOCK12, BATTPCT, SHAKE, MICGAIN, SAVER, SLEEP, IRRX, FLIP, MUSICOFF, BOOTSND, BATTERY, ABOUT, N };
  int sel = 0, top = 0;
  bool editName = false; String nameIn;
  SettingsApp() { name = "SETUP"; }
  bool wantsAllKeys() override { return editName; }
  void leave() override { editName = false; saveSettingsLater(); }
  template <size_t K> static uint8_t cycle(const uint8_t (&o)[K], uint8_t v, int d) { int i = 0; while (i < (int)K && o[i] != v) i++; return o[((i + d) % (int)K + K) % K]; }
  void adjust(int d) {
    switch (sel) {
      case VOLUME: cfg.volume = constrain(cfg.volume + d * 15, 0, (int)cfg.maxVol); cfg.mute = false; applyVolume(); Audio::blip(880, 60); break;
      case MAXVOL: cfg.maxVol = constrain(cfg.maxVol + d * 15, 30, 255); cfg.volume = std::min(cfg.volume, cfg.maxVol); applyVolume(); break;
      case BRIGHT: cfg.bright = constrain(cfg.bright + d * 20, 10, 255); M5Cardputer.Display.setBrightness(cfg.bright); break;
      case THEME: cfg.theme = themeNext(cfg.theme, d); cfg.mono = cfg.theme == 1; applyTheme(cfg.theme); break;
      case WALL: cfg.wall = (cfg.wall + 5 + d) % 5; rebuildBackground(); break;
      case NAME: editName = true; nameIn = cfg.userName; break;
      case CLICK: { int v = cfg.click ? cfg.clickType + 1 : 0; v = (v + 5 + d) % 5; cfg.click = v > 0; if (v) cfg.clickType = v - 1; keyClick(); break; }
      case CLOCK12: cfg.h12 = !cfg.h12; break;
      case BATTPCT: cfg.battPct = !cfg.battPct; break;
      case SHAKE: cfg.shake = !cfg.shake; break;
      case MICGAIN: cfg.micGain = constrain(cfg.micGain + d, 0, 4); if (Mic::active()) Mic::applyGain(); break;
      case SAVER: { static const uint8_t o[] = {0, 30, 60, 120, 240}; cfg.dimSec = cycle(o, cfg.dimSec, d); break; }
      case SLEEP: { static const uint8_t o[] = {0, 5, 10, 30, 60}; cfg.sleepMin = cycle(o, cfg.sleepMin, d); break; }
      case IRRX: cfg.irRx = cfg.irRx == 1 ? 2 : 1; break;
      case FLIP: cfg.rot = cfg.rot == 1 ? 3 : 1; applyRotation(); break;
      case MUSICOFF: { static const uint8_t o[] = {0, 10, 20, 45, 90}; cfg.musicOff = cycle(o, cfg.musicOff, d); break; }
      case BOOTSND: cfg.bootSound = !cfg.bootSound; break;
    }
  }
  bool key(const KeyEv& e) override {
    if (editName) {
      if (e.code == K_ESC) { editName = false; return true; }
      if (e.code == K_ENTER) { nameIn.trim(); nameIn.toUpperCase(); strlcpy(cfg.userName, nameIn.c_str(), sizeof(cfg.userName)); editName = false; toast(cfg.userName[0] ? "HI!" : "NAME CLEARED", 800); return true; }
      if (e.code == K_BACK) { if (nameIn.length()) nameIn.remove(nameIn.length() - 1); return true; }
      if (e.code == K_CHAR && !e.fn && e.ch >= 32 && e.ch < 127 && nameIn.length() < 12) nameIn += (char)toupper(e.ch);
      return true;
    }
    KeyCode k = e.nav();
    if (k == K_UP) { sel = (sel + N - 1) % N; return true; }
    if (k == K_DOWN) { sel = (sel + 1) % N; return true; }
    if (k == K_LEFT) { adjust(-1); return true; }
    if (k == K_RIGHT || k == K_ENTER) { adjust(1); return true; }
    return false;
  }
  void bar(int x, int y, int w, float v) {
    cv.fillRect(x, y, w, 3, T.dim);
    for (int i = 0; i < (int)(w * v); i++) cv.drawFastVLine(x + i, y, 3, gradc(i / (float)w));
  }
  void draw() override {
    background();
    statusBar("SETUP", T.grey);
    static const char* names[N] = {"VOLUME", "MAX VOLUME", "BRIGHTNESS", "THEME", "WALLPAPER", "YOUR NAME", "KEY CLICK", "CLOCK", "BATTERY %", "SHAKE SHUFFLE", "MIC GAIN",
                                   "SCREENSAVER", "AUTO SLEEP", "IR RX PIN", "SCREEN FLIP", "MUSIC SCR OFF", "BOOT SOUND", "BATTERY", "ABOUT"};
    panel(4, 15, 232, 108, T.edge);
    const int rows = 8;
    if (sel < top) top = sel;
    if (sel >= top + rows) top = sel - rows + 1;
    for (int r = 0; r < rows; r++) {
      int i = top + r, y = 19 + r * 13;
      bool s = i == sel;
      if (s) { cv.fillRect(6, y - 2, 228, 12, lerpc(T.panel, T.cyan, 0.15f)); cv.fillRect(6, y - 2, 2, 12, T.cyan); }
      text(12, y, names[i], s ? T.white : T.grey, 1, false);
      char b[40] = "";
      bool hasBar = false;
      switch (i) {
        case VOLUME: hasBar = true; bar(110, y + 2, 80, cfg.volume / 255.f); snprintf(b, sizeof(b), "%d%%", cfg.volume * 100 / 255); break;
        case MAXVOL: hasBar = true; bar(110, y + 2, 80, cfg.maxVol / 255.f); snprintf(b, sizeof(b), "%d%%", cfg.maxVol * 100 / 255); break;
        case BRIGHT: hasBar = true; bar(110, y + 2, 80, cfg.bright / 255.f); snprintf(b, sizeof(b), "%d%%", cfg.bright * 100 / 255); break;
        case THEME: {
          snprintf(b, sizeof(b), "< %s >", themeName(cfg.theme));
          for (int k = 0; k < 4; k++) cv.fillRect(196 + k * 9, y, 7, 7, k == 0 ? T.cyan : k == 1 ? T.blue : k == 2 ? T.purp : T.pink);  // swatches
          break;
        }
        case WALL: { static const char* W[5] = {"GLOW", "STARS", "GRID", "DOTS", "PLAIN"}; snprintf(b, sizeof(b), "< %s >", W[cfg.wall]); break; }
        case NAME: snprintf(b, sizeof(b), "%s", cfg.userName[0] ? cfg.userName : "(OK TO SET)"); break;
        case CLICK: { static const char* C[4] = {"TICK", "BEEP", "SOFT", "TYPEWRITER"}; snprintf(b, sizeof(b), "< %s >", cfg.click ? C[cfg.clickType] : "OFF"); break; }
        case CLOCK12: snprintf(b, sizeof(b), "%s", cfg.h12 ? "12 HOUR" : "24 HOUR"); break;
        case BATTPCT: snprintf(b, sizeof(b), "%s", cfg.battPct ? "SHOW" : "HIDE"); break;
        case SHAKE: snprintf(b, sizeof(b), "%s", cfg.shake ? "ON" : "OFF"); break;
        case MICGAIN: { static const char* G[5] = {"LOW", "QUIET", "NORMAL", "HIGH", "MAX"}; snprintf(b, sizeof(b), "< %s >", G[cfg.micGain]); break; }
        case SAVER: if (cfg.dimSec) snprintf(b, sizeof(b), "%dS", cfg.dimSec); else snprintf(b, sizeof(b), "NEVER"); break;
        case SLEEP: if (cfg.sleepMin) snprintf(b, sizeof(b), "%d MIN", cfg.sleepMin); else snprintf(b, sizeof(b), "NEVER"); break;
        case IRRX: snprintf(b, sizeof(b), "GROVE G%d", cfg.irRx); break;
        case FLIP: snprintf(b, sizeof(b), "%s", cfg.rot == 3 ? "NORMAL" : "FLIPPED"); break;
        case MUSICOFF: if (cfg.musicOff) snprintf(b, sizeof(b), "%dS", cfg.musicOff); else snprintf(b, sizeof(b), "NEVER"); break;
        case BOOTSND: snprintf(b, sizeof(b), "%s", cfg.bootSound ? "ON" : "OFF"); break;
        case BATTERY: snprintf(b, sizeof(b), "%d%%  %.2fV %s", Batt::pct, Batt::mv / 1000.f, Batt::charging ? "CHARGING" : Batt::usb ? "FULL" : "ON BATTERY"); break;
        case ABOUT: snprintf(b, sizeof(b), "%s V%s", FW_NAME, FW_VER); break;
      }
      text(hasBar ? 196 : 110, y, b, s ? T.cyan : T.grey, 1, false);
    }
    if (sel == ABOUT) {
      char info[64];
      cv.fillRect(6, 98, 228, 23, T.panel);
      static uint64_t total = 0, used = 0; static uint32_t sdT = 0;
      if (sdOK && (!sdT || millis() - sdT > 10000)) { sdT = millis(); total = SD.totalBytes() / (1024 * 1024); used = SD.usedBytes() / (1024 * 1024); }  // slow on big cards: not every frame
      snprintf(info, sizeof(info), "SD %u/%uMB HEAP %uK/%uK %dMHZ", (unsigned)used, (unsigned)total, (unsigned)(ESP.getFreeHeap() / 1024),
               (unsigned)(ESP.getMaxAllocHeap() / 1024), getCpuFrequencyMhz());
      text(12, 100, info, T.dim, 1, false);
      snprintf(info, sizeof(info), "BAT %d%% %.2fV%s %s IMU %s", Batt::pct, Batt::mv / 1000.f, Batt::usb ? "+USB" : "",
               M5.getBoard() == m5::board_t::board_M5CardputerADV ? "ADV" : "CP", M5.Imu.isEnabled() ? "OK" : "--");
      text(12, 110, info, T.dim, 1, false);
    }
    if (editName) {
      panel(30, 46, 180, 40, T.cyan, T.bg1);
      text(36, 51, "YOUR NAME (OK = SAVE)", T.cyan, 1, false);
      text(36, 66, (nameIn + ((millis() / 400) % 2 ? "_" : " ")).c_str(), T.white, 2);
    }
    hintBar({{"^v", "SELECT"}, {"<>", "CHANGE"}, {"ESC", "BACK"}});
  }
};

App *appHome, *appTools, *appGames, *appSettings, *appFun, *appLab, *appMic;

// ------------------------------------------------------------------ screenshot (FN+P) -> /screenshots/shotN.bmp
static void screenshot() {
  if (!sdOK) { toast("NO SD CARD"); return; }
  ensureDir("/screenshots");
  char p[40];
  int n = 1;
  do { snprintf(p, sizeof(p), "/screenshots/shot%03d.bmp", n++); } while (SD.exists(p) && n < 1000);
  File f = SD.open(p, FILE_WRITE);
  if (!f) { toast("SCREENSHOT FAILED"); return; }
  const int W = 240, H = 135, rowB = W * 3, sz = 54 + rowB * H;
  uint8_t h[54] = {'B', 'M'};
  auto put32 = [&](int o, uint32_t v) { h[o] = v; h[o + 1] = v >> 8; h[o + 2] = v >> 16; h[o + 3] = v >> 24; };
  put32(2, sz); put32(10, 54); put32(14, 40); put32(18, W); put32(22, H);
  h[26] = 1; h[28] = 24; put32(34, rowB * H);
  f.write(h, 54);
  uint8_t row[W * 3];
  for (int y = H - 1; y >= 0; y--) {
    for (int x = 0; x < W; x++) {
      uint16_t c = cv.readPixel(x, y);
      row[x * 3 + 2] = ((c >> 11) & 31) * 255 / 31;
      row[x * 3 + 1] = ((c >> 5) & 63) * 255 / 63;
      row[x * 3] = (c & 31) * 255 / 31;
    }
    f.write(row, rowB);
  }
  f.close();
  Audio::blip(2400, 40, Audio::W_SINE, 0.3f);
  toast(p + 13);
}

// ------------------------------------------------------------------ boot
static void drawBootFrame(float t) {
  // the neon wave picture, revealed left -> right behind a soft edge
  const uint16_t BG = RGB(2, 4, 10);
  cv.drawJpg(BOOT_JPG, sizeof(BOOT_JPG), 0, 0);
  int rx = (int)(std::min(t * 1.15f, 1.f) * 270) - 20;
  for (int x = std::max(0, rx); x < 240; x++) {
    float k = constrain((x - rx) / 18.f, 0.f, 1.f);
    if (k >= 1) { cv.fillRect(x, 0, 240 - x, 135, BG); break; }
    for (int y = 0; y < 135; y++) cv.drawPixel(x, y, lerpc(cv.readPixel(x, y), BG, k));
  }
  float a = constrain((t - 0.5f) * 2.f, 0.f, 1.f);  // fade the title in
  if (a > 0) {
    textC(120, 100, FW_NAME, lerpc(BG, RGB(235, 242, 255), a), 2, false);
    textC(120, 119, "CARDPUTER ADV  V" FW_VER, lerpc(BG, RGB(110, 124, 150), a), 1, false);
  }
}
void libScanStart();
bool showWhatsNew();
void openWhatsNew();
static void bootAnim() {
  // Smooth version: the picture is decoded ONCE into the frame buffer; each frame only sends the
  // newly revealed columns (and later only the title rows) to the screen, instead of re-decoding
  // and re-sending the whole 240x135 image every frame.
  const uint8_t chime[4] = {72, 76, 79, 84};
  const uint16_t BG = RGB(2, 4, 10);
  auto& D = M5Cardputer.Display;
  cv.drawJpg(BOOT_JPG, sizeof(BOOT_JPG), 0, 0);
  D.fillScreen(BG);
  uint32_t t0 = millis();
  int ni = 0, shown = 0;
  const uint32_t REVEAL = 900, DUR = 1650;
  while (millis() - t0 < DUR) {
    uint32_t el = millis() - t0;
    int rx = std::min(240, (int)(240 * el / REVEAL));
    if (rx > shown) {  // push only the new strip
      D.setClipRect(shown, 0, rx - shown, 135);
      cv.pushSprite(0, 0);
      D.clearClipRect();
      shown = rx;
    }
    float a = constrain((el - 550.f) / 450.f, 0.f, 1.f);  // title fades in (drawn over itself, getting brighter)
    if (a > 0) {
      textC(120, 100, FW_NAME, lerpc(BG, RGB(235, 242, 255), a), 2, false);
      textC(120, 119, "CARDPUTER ADV  V" FW_VER, lerpc(BG, RGB(110, 124, 150), a), 1, false);
      int x0 = std::min(shown, 240);
      if (x0 > 0) { D.setClipRect(0, 98, x0, 30); cv.pushSprite(0, 0); D.clearClipRect(); }
    }
    if (cfg.bootSound && ni < 4 && el > 200 + ni * 130) { Audio::blip(440.f * powf(2.f, (chime[ni] - 69) / 12.f), 110, Audio::W_TRI, 0.35f); ni++; }
    delay(12);
  }
  D.waitDisplay();  // let the last frame finish before anything else touches the bus
  // fade the backlight out: the boot -> home switch then happens in the dark (no tearing flash)
  for (int i = 8; i >= 0; i--) { D.setBrightness(cfg.bright * i / 8); delay(18); }
}

// ------------------------------------------------------------------ screensaver / sleep
static uint32_t lastInput = 0;
static bool saver = false, screenOff = false;
bool screenIsOff() { return screenOff; }
static void drawSaver() {
  static float ph = 0;
  ph += 0.02f;
  cv.fillSprite(T.bg0);
  drawWave(10, 230, 60 + (int)(8 * sinf(ph * 0.7f)), 22, ph, true);
  if (Music::active()) {
    char b[40];
    snprintf(b, sizeof(b), "%s  %s", Music::paused() ? "=" : ">", fmtTime((uint32_t)Music::pos()).c_str());
    textC(120, 104, b, T.grey);
  }
  char b[16];
  snprintf(b, sizeof(b), "%d%%", Batt::pct);
  text(206, 4, b, T.dim, 1, false);
}
static void saveEverything() {  // before sleeping: settings, the open app's progress, music position
  saveSettings();
  Trophy::flush();
  if (cur && cur->saveKey()) appStateSave(cur);
  extern void musicSaveNow(); musicSaveNow();
  for (uint32_t t = millis(); sdWriteBusy() && millis() - t < 3000;) delay(10);  // let background writes finish
}
static void deepSleep() {
  saveEverything();
  if (sdOK) { File f = SD.open("/waveos/resume.txt", FILE_WRITE); if (f) { f.print(cur ? cur->name : ""); f.close(); } }
  cv.fillSprite(T.bg0);
  textC(120, 60, "SLEEPING - PRESS G0", T.grey);
  cv.pushSprite(0, 0);
  delay(800);
  M5Cardputer.Display.setBrightness(0);
  M5Cardputer.Display.sleep();
  esp_sleep_enable_ext0_wakeup(GPIO_NUM_0, 0);
  { extern uint32_t clockSecondsToAlarm(); uint32_t a = clockSecondsToAlarm(); if (a) esp_sleep_enable_timer_wakeup((uint64_t)a * 1000000ULL); }  // alarm
  esp_deep_sleep_start();
}

// ---- SLEEP (Fn+L, and auto sleep): light sleep keeps everything in RAM, so every app continues exactly
// where it was. The screen and backlight are off and the CPU is stopped (a few mA). Any key (Cardputer
// ADV keyboard chip interrupt on GPIO11) or G0 wakes it. Every 20 min it wakes for a moment to check the
// battery; after 3 h asleep (or a low battery) it saves and goes to deep sleep.
static constexpr int KB_INT = 11, KB_ADDR = 0x34;
static void kbDrain() {  // empty the keyboard chip's event queue so its INT line goes high again
  for (int i = 0; i < 16; i++) if (!M5.In_I2C.readRegister8(KB_ADDR, 0x04, 400000)) break;
  M5.In_I2C.writeRegister8(KB_ADDR, 0x02, 0x01, 400000);
}
static void pushFrame();
static bool swallowKeys = false;
bool keysLocked = false;  // after waking: ignore keys until all are released
static void lightSleep() {
  disableLoopWDT();  // asleep for hours on purpose
  auto& D = M5Cardputer.Display;
  bool adv = M5.getBoard() == m5::board_t::board_M5CardputerADV;
  cv.fillSprite(T.bg0);
  drawWave(40, 200, 58, 10, 0, true);
  textC(120, 80, "SLEEPING", T.grey, 2);
  textC(120, 100, adv ? "ANY KEY TO WAKE" : "PRESS G0 TO WAKE", T.dim);
  pushFrame(); D.waitDisplay();
  for (uint32_t t = millis(); millis() - t < 2000;) {  // wait until Fn+L is let go
    M5Cardputer.update();
    if (M5Cardputer.Keyboard.keyList().empty() && !M5Cardputer.BtnA.isPressed()) break;
    delay(10);
  }
  if (Music::active() && !Music::paused()) Music::pause(true);
  saveEverything();  // in case the battery runs out while sleeping
  delay(150);        // music fade-out
  for (int i = 8; i >= 0; i--) { D.setBrightness(cfg.bright * i / 8); delay(20); }
  D.sleep(); D.waitDisplay();
  Serial.flush();
  uint32_t slept = 0;
  for (;;) {
    if (adv) kbDrain();
    gpio_wakeup_enable(GPIO_NUM_0, GPIO_INTR_LOW_LEVEL);
    if (adv) { gpio_intr_disable((gpio_num_t)KB_INT); gpio_wakeup_enable((gpio_num_t)KB_INT, GPIO_INTR_LOW_LEVEL); }
    esp_sleep_enable_gpio_wakeup();
    extern uint32_t clockSecondsToAlarm();
    uint32_t alarmIn = clockSecondsToAlarm();  // wake up in time for the alarm
    uint64_t wakeS = 20 * 60;
    if (alarmIn && alarmIn < wakeS) wakeS = std::max<uint32_t>(1, alarmIn);
    esp_sleep_enable_timer_wakeup(wakeS * 1000000ULL);
    esp_light_sleep_start();
    esp_sleep_wakeup_cause_t why = esp_sleep_get_wakeup_cause();
    gpio_wakeup_disable(GPIO_NUM_0);
    if (adv) { gpio_wakeup_disable((gpio_num_t)KB_INT); gpio_set_intr_type((gpio_num_t)KB_INT, GPIO_INTR_ANYEDGE); gpio_intr_enable((gpio_num_t)KB_INT); }
    esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL);
    if (why != ESP_SLEEP_WAKEUP_TIMER) break;
    if (alarmIn && alarmIn <= wakeS) break;  // alarm time: wake up fully (clockTick rings)
    slept += 20;
    Batt::tick();
    if (slept >= 180 || (!Batt::usb && Batt::pct >= 0 && Batt::mv > 2500 && Batt::mv < 3400)) { D.wakeup(); deepSleep(); }
  }
  if (adv) { kbDrain(); kbReset(); }  // the drained queue held the "released" events
  swallowKeys = true;
  D.wakeup();
  invalidateFrame();
  saver = false; screenOff = false;
  lastInput = millis();
  if (cur) cur->draw();
  pushFrame(); D.waitDisplay();
  for (int i = 1; i <= 8; i++) { D.setBrightness(cfg.bright * i / 8); delay(15); }
  Serial.println("[waveos] woke up");
  enableLoopWDT();
}

// ------------------------------------------------------------------ volume overlay + power management
static uint32_t volT = 0;
void applyVolume() { Audio::setVolume(cfg.mute ? 0 : cfg.volume); }
void volumeChange(int d) {
  cfg.volume = constrain((int)cfg.volume + d * 12, 0, (int)cfg.maxVol);
  if (cfg.mute) cfg.mute = false;  // changing volume un-mutes
  applyVolume();
  volT = millis();
}
static uint32_t briT = 0;
static void brightnessChange(int d) {
  cfg.bright = constrain((int)cfg.bright + d * 25, 10, 255);
  M5Cardputer.Display.setBrightness(cfg.bright);
  briT = millis();
}
static void drawBrightness() {
  if (millis() - briT > 1200) return;
  panel(60, 46, 120, 34, T.yel, T.bg1);
  char b[20]; snprintf(b, sizeof(b), "BRIGHTNESS %d%%", cfg.bright * 100 / 255);
  textC(120, 51, b, T.white);
  cv.fillRect(70, 66, 100, 6, T.dim);
  cv.fillRect(70, 66, 100 * cfg.bright / 255, 6, T.yel);
}
static void drawVolume() {
  drawBrightness();
  if (millis() - volT > 1200) return;
  panel(60, 46, 120, 34, T.cyan, T.bg1);
  char b[16]; snprintf(b, sizeof(b), "VOLUME %d%%", cfg.volume * 100 / 255);
  textC(120, 51, b, T.white);
  int w = 100 * cfg.volume / 255, wm = 100 * cfg.maxVol / 255;
  cv.fillRect(70, 66, 100, 6, T.dim);
  for (int i = 0; i < w; i++) cv.drawFastVLine(70 + i, 66, 6, gradc(i / 100.f));
  if (wm < 100) cv.drawFastVLine(70 + wm, 64, 10, T.red);
}
static Settings savedCfg;
static uint32_t cfgChangedT = 0;
static void settingsAutosave() {  // save ~2s after any setting (e.g. volume) changes
  if (memcmp(&savedCfg, &cfg, sizeof(cfg)) == 0) { cfgChangedT = 0; return; }
  if (!cfgChangedT) { cfgChangedT = millis(); return; }
  if (millis() - cfgChangedT > 2000) { saveSettingsLater(); savedCfg = cfg; cfgChangedT = 0; }
}
static void lowBatteryTick() {
  static bool warned10 = false, warned5 = false;
  Batt::tick();
  if (Batt::usb || Batt::pct < 0) { warned10 = warned5 = false; return; }
  if (Batt::pct <= 10 && !warned10) { warned10 = true; toast("BATTERY LOW 10%", 3000); Audio::blip(440, 120, Audio::W_SQUARE, 0.3f); }
  if (Batt::pct <= 4 && !warned5) { warned5 = true; toast("BATTERY CRITICAL - SAVING", 3000); }
}
static int cpuMHz = 160;
static uint32_t lowBlockedUntil = 0, lastUnder = 0;
static void powerTick(bool screenIsOff) {
  bool musicOnly = Music::active() && !Music::paused() && !Looper::playing && !Drums::playing && !MidiPlay::playing;
  uint32_t u = Music::underrunCount();
  if (u != lastUnder) {  // decoder struggled: go back to full speed for a while
    lastUnder = u;
    if (cpuMHz < 160) lowBlockedUntil = millis() + 120000;
  }
  int want = (screenIsOff && musicOnly && millis() > lowBlockedUntil) ? 80 : 160;
  if (want != cpuMHz) { M5Cardputer.Display.waitDisplay(); setCpuFrequencyMhz(want); cpuMHz = want; }
}

extern void musicTick();
extern void timerTick();
extern void irTick();

void setup() {
  setCpuFrequencyMhz(160);  // set BEFORE the display starts: changing it mid-transfer corrupts a row of pixels
  auto c = M5.config();
  M5Cardputer.begin(c, true);
  Mic::releaseDataPin();  // GPIO46 = the mic data line; M5Unified 0.3.0 leaves it driven high
  M5Cardputer.Display.setRotation(1);
  // 40MHz is at the edge for this panel/wiring: run the display bus at 27MHz (still ~30fps full screen)
  if (auto* pd = (lgfx::Panel_Device*)M5Cardputer.Display.getPanel()) if (pd->getBus()) pd->getBus()->setClock(27000000);
  cv.setColorDepth(16);
  cv.createSprite(240, 135);
  sdSPI.begin(40, 39, 14, 12);
  sdOK = SD.begin(12, sdSPI, 25000000);
  loadSettings();
  Serial.begin(115200);
  for (int r = 0; r < 4; r++) {
    M5Cardputer.Display.setRotation(r);
    Serial.printf("[waveos] board=%d rot=%d w=%d h=%d\n", (int)M5.getBoard(), r, (int)M5Cardputer.Display.width(), (int)M5Cardputer.Display.height());
  }
  applyRotation();
  M5Cardputer.Display.setBrightness(cfg.bright);
  applyTheme(cfg.theme);
  if (sdOK) {
    const char* dirs[] = {"/waveos", "/notes", "/music", "/loops", "/ir", "/playlists", "/themes", "/screenshots"};
    for (auto d : dirs) ensureDir(d);
    if (!SD.exists("/themes/custom.txt")) {
      File f = SD.open("/themes/example.txt", FILE_WRITE);
      if (f) {
        f.println("# copy to custom.txt and pick CUSTOM theme in SETUP");
        f.println("bg0=040710\nbg1=0A1020\nbg2=142038\npanel=0C1424\nedge=2A3A60\ncyan=FF8A3D\nblue=FF5577\npurple=B04CFF");
        f.println("pink=FF5CBE\nwhite=F0F0FF\ngrey=8090A0\ndim=343E54\ngreen=5AF096\nyellow=FFD25A\nred=FF5064\nbar=060A14");
        f.close();
      }
    }
  }
  Audio::begin();
  Audio::setVolume(cfg.mute ? 0 : cfg.volume);
  {  // a stuck main loop restarts the Cardputer after 15 s (and logs where) instead of freezing it forever
    esp_task_wdt_config_t wc = {};
    wc.timeout_ms = 15000; wc.idle_core_mask = 1; wc.trigger_panic = true;
    esp_task_wdt_reconfigure(&wc);
    enableLoopWDT();
  }

  savedCfg = cfg;
  appHome = new HomeApp();
  appTools = new MenuApp("TOOLS", {{"CALC", "SCIENTIFIC", IC_CALC, &appCalc}, {"GRAPH", "F(X) PLOT", IC_GRAPH, &appGraph},
                                   {"RESISTOR", "COLOR CODE", IC_RES, &appResistor}, {"ELEC", "OHM LED 555", IC_ELEC, &appElec},
                                   {"TIMER", "STOPWATCH", IC_TIMER, &appTimer}, {"METRONOME", "TAP TEMPO", IC_METRO, &appMetro},
                                   {"FLASHLIGHT", "LIGHT / SOS", IC_FLASH, &appFlash}, {"MORSE", "BEEP CODE", IC_MORSE, &appMorse},
                                   {"LEVEL", "TILT METER", IC_LEVEL, &appLevel}, {"CONVERT", "UNITS", IC_CONV, &appConvert}, {"ELEMENTS", "CHEMISTRY", IC_ELEMENTS, &appElements},
                                   {"DECIDE", "WHEEL + VS", IC_DECIDE, &appDecide}, {"METER", "VOLT OHM LOGIC", IC_METER, &appMeter}, {"FILES", "SD CARD", IC_FILES, &appFiles}, {"CLOCK", "ALARM + DESK", IC_CLOCK, &appClock}, {"QR CODE", "TEXT TO QR", IC_QR, &appQr}}, accYel);
  appGames = new MenuApp("GAMES", {{"JUMPER", "PLATFORMER", IC_JUMPER, &appJumper}, {"SKY ACE", "SHOOT EM UP", IC_SKYACE, &appSkyAce},
                                   {"NITRO", "3D RACER", IC_NITRO, &appNitro}, {"STARFALL", "SHOOTER", IC_STARFALL, &appStarfall}, {"RUNNER", "ENDLESS", IC_RUNNER, &appRunner},
                                   {"SNAKE", "CLASSIC", IC_SNAKE, &appSnake}, {"BLOCKS", "LINE CLEAR", IC_BLOCKS, &appBlocks},
                                   {"MERGE", "NUMBERS", IC_2048, &app2048}, {"MINES", "LOGIC", IC_MINES, &appMines},
                                   {"BRICKS", "KEYS / TILT", IC_BREAKOUT, &appBreakout}, {"DUEL", "VS CPU", IC_DUEL, &appDuel},
                                   {"GLIDER", "ONE BUTTON", IC_FLAPPY, &appFlappy}, {"ECHO", "MEMORY", IC_ECHO, &appEcho},
                                   {"TYPING", "WORD RAIN", IC_TYPING, &appTyping}, {"RHYTHM", "D F J K", IC_RHYTHM, &appRhythm},
                                   {"ROCKS", "SPACE ROCKS", IC_ROCKS, &appRocks}, {"TANKS", "ARTILLERY", IC_TANKS, &appTanks},
                                   {"FOUR", "VS CPU", IC_FOUR, &appFour}, {"HOPPER", "CROSS IT", IC_HOPPER, &appHopper},
                                   {"MAZE", "ESCAPE", IC_MAZE, &appMaze}, {"PONG", "CPU / 2P", IC_PONG, &appPong}}, accBlue);
  appSettings = new SettingsApp();
  appLab = new MenuApp("LAB", {{"FIREWORKS", "EVERY KEY", IC_FIREWORKS, &appFireworks}, {"SAND", "PHYSICS BOX", IC_SAND, &appSand},
                               {"FRACTAL", "ZOOM FOREVER", IC_FRACTAL, &appFractal}, {"LAVA", "LAVA LAMP", IC_LAVA, &appLava},
                               {"SHAPES", "3D + TILT", IC_SHAPES, &appShapes}, {"GALAXY", "BLACK HOLES", IC_GALAXY, &appGalaxy},
                               {"PENDULUM", "CHAOS", IC_PENDULUM, &appPendulum}, {"VISUALIZER", "MUSIC + MIC", IC_VISUAL, &appVisualizer}, {"SLITS", "DOUBLE SLIT", IC_SLITS, &appSlits}}, accPink);
  for (App* a : {appFireworks, appSand, appFractal, appLava, appShapes, appGalaxy, appPendulum, appVisualizer, appSlits}) a->parent = appLab;
  appMic = new MenuApp("MIC", {{"RECORDER", "VOICE MEMOS", IC_REC, &appRecorder}, {"TUNER", "GUITAR", IC_TUNER, &appTuner},
                               {"SOUND METER", "DB + CLAPS", IC_DBMETER, &appSoundMeter}, {"VOICE FX", "ROBOT VOICE", IC_VOICEFX, &appVoiceFx}}, accRed);
  for (App* a : {appRecorder, appTuner, appSoundMeter, appVoiceFx}) a->parent = appMic;
  appFun = new MenuApp("FUN", {{"GEMS", "MATCH 3", IC_GEMS, &appGems}, {"AQUARIUM", "FISH TANK", IC_AQUA, &appAquarium},
                               {"DAILY", "WORD OF DAY", IC_DAILY, &appDaily}, {"TROPHIES", "+ STATS", IC_TROPHY, &appTrophies}, {"SUDOKU", "LOGIC", IC_SUDOKU, &appSudoku}, {"WORDS", "GUESS IT", IC_WORDS, &appWords},
                               {"PIXEL PET", "CARE FOR IT", IC_PET, &appPet}, {"DOODLE", "PIXEL ART", IC_DOODLE, &appDoodle},
                               {"TIC TAC TOE", "CPU / 2P", IC_TTT, &appTtt}, {"BUBBLES", "POP POP", IC_BUBBLES, &appBubbles},
                               {"ORACLE", "DICE / COIN", IC_ORACLE, &appOracle}, {"FIVE", "WORD IN 6", IC_FIVE, &appFive},
                               {"CODE", "CRACK IT", IC_CODE, &appCode}, {"LIGHTS", "ALL OFF", IC_LIGHTS, &appLights},
                               {"SLIDE", "15 PUZZLE", IC_SLIDE, &appSlide}, {"REFLEX", "REACTION", IC_REFLEX, &appReflex},
                               {"LIFE", "PIXEL LIFE", IC_LIFE, &appLife}}, accGreen);
  for (App* a : {appGems, appAquarium, appDaily, appTrophies, appSudoku, appWords, appPet, appDoodle, appTtt, appBubbles, appOracle, appFive, appCode, appLights, appSlide, appReflex, appLife})
    a->parent = appFun;
  for (App* a : {appCalc, appGraph, appResistor, appElec, appTimer, appMetro, appFlash, appMorse, appLevel, appConvert, appElements, appDecide, appMeter, appFiles, appClock, appQr}) a->parent = appTools;
  for (App* a : {appSnake, app2048, appBlocks, appBreakout, appFlappy, appTyping, appRhythm, appStarfall, appMines, appDuel, appEcho, appRunner,
                 appMaze, appFour, appTanks, appRocks, appHopper, appPong, appJumper, appSkyAce, appNitro})
    a->parent = appGames;

  libScanStart();  // music library scan runs in the background during the boot animation
  bootAnim();
  if (!sdOK) toast("NO SD CARD", 2500);
  {  // tell the user (and the SD card) why we rebooted last time
    esp_reset_reason_t rr = esp_reset_reason();
    const char* why = rr == ESP_RST_PANIC ? "CRASH" : rr == ESP_RST_INT_WDT ? "INT WATCHDOG" : rr == ESP_RST_TASK_WDT ? "TASK WATCHDOG" :
                      rr == ESP_RST_WDT ? "WATCHDOG" : rr == ESP_RST_BROWNOUT ? "LOW BATTERY" : nullptr;
    if (why) {
      char b[40]; snprintf(b, sizeof(b), "LAST RESET: %s", why);
      toast(b, 4000);
      {  // also over USB, even without an SD card (the dump stays in flash until it is logged to SD)
        static esp_core_dump_summary_t s0;
        if (esp_core_dump_get_summary(&s0) == ESP_OK) {
          char r0[120] = ""; esp_core_dump_get_panic_reason(r0, sizeof(r0));
          Serial.printf("[crash] %s task=%s pc=0x%08x reason=%s\n[crash] bt=", why, s0.exc_task, (unsigned)s0.exc_pc, r0);
          for (uint32_t i = 0; i < s0.exc_bt_info.depth && i < 16; i++) Serial.printf("0x%08x ", (unsigned)s0.exc_bt_info.bt[i]);
          Serial.println();
        }
      }
      if (sdOK) {
        File f = SD.open("/waveos/crash.txt", FILE_APPEND);
        if (f) {
          f.printf("reset=%d %s v%s\n", (int)rr, why, FW_VER);
          // where it happened (from the crash dump the chip keeps in flash): task, reason and the code
          // addresses, which tools/crash.sh turns into file:line with the matching build
          static esp_core_dump_summary_t sm;
          char reason[120] = "";
          if (esp_core_dump_get_summary(&sm) == ESP_OK) {
            esp_core_dump_get_panic_reason(reason, sizeof(reason));
            for (char* c = reason; *c; c++) if (*c == '\n' || *c == '\r') *c = ' ';
            f.printf("  task=%s reason=%s\n  elf=", sm.exc_task, reason);
            for (int i = 0; i < 8; i++) f.printf("%02x", sm.app_elf_sha256[i]);
            f.printf(" pc=0x%08x bt=", (unsigned)sm.exc_pc);
            for (uint32_t i = 0; i < sm.exc_bt_info.depth && i < 16; i++) f.printf("0x%08x ", (unsigned)sm.exc_bt_info.bt[i]);
            f.print("\n");
            Serial.printf("[crash] task=%s pc=0x%08x %s\n", sm.exc_task, (unsigned)sm.exc_pc, reason);
            esp_core_dump_image_erase();  // logged: don't report this one again after a normal reset
          }
          f.close();
        }
      }
    }
  }
  memLog("boot");
  openApp(appHome);
  if (sdOK && esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_EXT0) {  // woke from deep sleep: back to the same app
    File f = SD.open("/waveos/resume.txt");
    String n = f ? f.readString() : String();
    if (f) f.close();
    SD.remove("/waveos/resume.txt");
    for (App* a : {appMusic, appSynth, appDrums, appIR, appNotes, appTools, appGames, appFun, appSettings, appCalc, appGraph, appResistor, appElec,
                   appTimer, appMetro, appFlash, appMorse, appLevel, appConvert, appDecide, appMeter, appFiles, appClock, appQr, appPong, appFireworks, appSand, appFractal, appLava, appShapes, appSnake, app2048, appBlocks, appBreakout,
                   appFlappy, appTyping, appRhythm, appStarfall, appMines, appDuel, appEcho, appRunner, appMaze, appFour, appTanks, appRocks,
                   appHopper, appSudoku, appWords, appPet, appDoodle, appTtt, appBubbles, appOracle, appFive, appCode, appLights, appSlide,
                   appReflex, appLife, appMic, appRecorder, appTuner, appSoundMeter, appVoiceFx, appJumper, appSkyAce, appNitro, appGems, appAquarium,
                   appDaily, appTrophies, appGalaxy, appPendulum, appVisualizer, appElements, appSlits, appNfc})
      if (a && n == a->name) { openApp(a); break; }
  }
  if (showWhatsNew()) openWhatsNew();
  // draw the first home frame while the backlight is off, then fade in
  cur->draw();
  cv.pushSprite(0, 0);
  invalidateFrame();
  M5Cardputer.Display.waitDisplay();
  for (int i = 1; i <= 8; i++) { M5Cardputer.Display.setBrightness(cfg.bright * i / 8); delay(18); }
  lastInput = millis();
}

// ------------------------------------------------------------------ USB dev commands (for screenshots / testing from a PC)
//   SHOT           -> "SHOT 240 135\n" + raw RGB565 big-endian frame
//   K<c>           -> press key c        KENT KESC KTAB KDEL KUP KDN KLT KRT
static void serialDev(std::vector<KeyEv>& keys) {
  static char line[24];
  static int n = 0;
  static char holdC[4]; static uint32_t holdUntil[4]; static int holdN = 0;  // H<c><ms>: hold a key down
  for (int i = 0; i < holdN; i++) if (millis() < holdUntil[i]) heldKeys.push_back(holdC[i]);
  while (Serial.available()) {
    int c = Serial.read();
    if (c == '\r') continue;
    if (c != '\n') { if (n < 23) line[n++] = c; continue; }
    line[n] = 0; n = 0;
    if (line[0] == 'H' && line[1]) {
      int slot = holdN < 4 ? holdN++ : 0;
      for (int i = 0; i < holdN; i++) if (millis() >= holdUntil[i]) { slot = i; break; }
      holdC[slot] = line[1]; holdUntil[slot] = millis() + (line[2] ? atoi(line + 2) : 1500);
      continue;
    }
    if (!strcmp(line, "CRASHLOG")) {  // dev: print /waveos/crash.txt (the last 4 KB)
      File f = sdOK ? SD.open("/waveos/crash.txt") : File();
      if (!f) { Serial.println("[crashlog] none"); continue; }
      if (f.size() > 4096) f.seek(f.size() - 4096);
      Serial.println("[crashlog] begin");
      while (f.available()) Serial.write(f.read());
      f.close();
      Serial.println("\n[crashlog] end");
      continue;
    }
    if (!strcmp(line, "CRASH")) {  // dev: print the crash dump kept in flash
      Serial.printf("[crash] last reset reason=%d\n", (int)esp_reset_reason());
      static esp_core_dump_summary_t s0;
      if (esp_core_dump_get_summary(&s0) == ESP_OK) {
        char r0[120] = ""; esp_core_dump_get_panic_reason(r0, sizeof(r0));
        Serial.printf("[crash] task=%s pc=0x%08x reason=%s\n[crash] elf=", s0.exc_task, (unsigned)s0.exc_pc, r0);
        for (int i = 0; i < 8; i++) Serial.printf("%02x", s0.app_elf_sha256[i]);
        Serial.print(" bt=");
        for (uint32_t i = 0; i < s0.exc_bt_info.depth && i < 16; i++) Serial.printf("0x%08x ", (unsigned)s0.exc_bt_info.bt[i]);
        Serial.println();
      } else Serial.println("[crash] none");
      continue;
    }
    if (!strcmp(line, "BENCH")) {  // dev: time the drawing helpers (20 runs each)
      auto T0 = [](const char* n, std::function<void()> f) { uint32_t t = micros(); for (int i = 0; i < 20; i++) f(); Serial.printf("[bench] %s %uus\n", n, (unsigned)((micros() - t) / 20)); };
      extern int bgFast; Serial.printf("[bench] bgFast=%d\n", bgFast);
      T0("background", [] { background(); });
      T0("statusBar", [] { statusBar("HOME", T.cyan); });
      T0("hintBar", [] { hintBar({{"<>", "MOVE"}, {"OK", "OPEN"}, {"0-9", "JUMP"}, {"A-Z", "SEARCH"}}); });
      T0("icon1", [] { drawIcon(10, 40, 0, 1, T.cyan); });
      T0("icon2", [] { drawIcon(10, 40, 0, 2, T.cyan); });
      T0("text1x20", [] { text(10, 40, "HELLO WORLD 1234567", T.white, 1, true); });
      T0("text2", [] { textC(120, 80, "MUSIC", T.white, 2); });
      T0("panel52", [] { panel(10, 20, 52, 52, T.cyan, T.panel); });
      T0("homeDraw", [] { appHome->draw(); });
      T0("drawSprite", [] { cv.fillSprite(0); });
      continue;
    }
    bool logo = !strcmp(line, "LOGO");  // dev: screenshot of the boot screen
    if (logo) drawBootFrame(1.5f);
    if (logo || !strcmp(line, "SHOT")) {
      Serial.printf("SHOT 240 135\n");
      static uint8_t row[480];
      for (int y = 0; y < 135; y++) {
        for (int x = 0; x < 240; x++) { uint16_t v = cv.readPixel(x, y); row[x * 2] = v >> 8; row[x * 2 + 1] = v & 255; }
        Serial.write(row, 480);
      }
      Serial.flush();
    } else if (!strcmp(line, "NFCDIAG")) {
      extern void nfcDiag(); nfcDiag();
    } else if (line[0] == 'K' && line[1]) {
      KeyEv e;
      const char* k = line + 1;
      if (!strcmp(k, "ENT")) e.code = K_ENTER; else if (!strcmp(k, "ESC")) e.code = K_ESC;
      else if (!strcmp(k, "TAB")) e.code = K_TAB; else if (!strcmp(k, "DEL")) e.code = K_BACK;
      else if (!strcmp(k, "UP")) { e.code = K_CHAR; e.ch = ';'; } else if (!strcmp(k, "DN")) { e.code = K_CHAR; e.ch = '.'; }
      else if (!strcmp(k, "LT")) { e.code = K_CHAR; e.ch = ','; } else if (!strcmp(k, "RT")) { e.code = K_CHAR; e.ch = '/'; }
      else if (!strcmp(k, "~DEL")) { e.code = K_BACK; e.fn = true; }                 // Fn+Del
      else if (k[0] == '~' && k[1]) { e.code = K_CHAR; e.ch = k[1]; e.fn = true; }  // K~m = Fn+M
      else { e.code = K_CHAR; e.ch = k[0]; }
      keys.push_back(e);
    }
  }
}

static uint32_t perfN = 0, perfMax = 0; static uint64_t perfDraw = 0, perfPush = 0;
// push only the screen rows that changed since the last frame (the SPI bus is the slowest part:
// a full 240x135 frame takes ~20ms at 27MHz). A hash per row tells which rows differ.
static uint32_t rowHash[135];
static bool frameValid = false;
void invalidateFrame() { frameValid = false; }
static void pushFrame() {
  auto& D = M5Cardputer.Display;
  const uint32_t* p = (const uint32_t*)cv.getBuffer();
  if (!p) { cv.pushSprite(0, 0); return; }
  int runStart = -1;
  auto flush = [&](int y1) {
    if (runStart < 0) return;
    D.setClipRect(0, runStart, 240, y1 - runStart);
    cv.pushSprite(0, 0);
    runStart = -1;
  };
  bool all = !frameValid;
  for (int y = 0; y < 135; y++) {
    uint32_t h = 2166136261u;
    const uint32_t* r = p + y * 120;
    for (int i = 0; i < 120; i++) h = (h ^ r[i]) * 16777619u;
    bool changed = all || h != rowHash[y];
    rowHash[y] = h;
    if (changed) { if (runStart < 0) runStart = y; }
    else flush(y);
  }
  flush(135);
  D.clearClipRect();
  frameValid = true;
}
// ------------------------------------------------------------------ QUICK PANEL (Fn+Space from any app)
static bool qpOpen = false;
static int qpSel = 0;
enum { QP_VOL, QP_BRI, QP_MUTE, QP_LOCK, QP_THEME, QP_MICGAIN, QP_SCREEN, QP_SLEEP, QP_N };
static void quickAdjust(int d, bool ok) {
  switch (qpSel) {
    case QP_VOL: if (!ok) volumeChange(d); volT = 0; break;
    case QP_BRI: if (!ok) brightnessChange(d); briT = 0; break;
    case QP_MUTE: cfg.mute = !cfg.mute; applyVolume(); break;
    case QP_LOCK: keysLocked = !keysLocked; if (keysLocked) { qpOpen = false; toast("KEYS LOCKED  (FN+C TO UNLOCK)", 1200); } break;
    case QP_THEME: cfg.theme = themeNext(cfg.theme, ok ? 1 : d); cfg.mono = cfg.theme == 1; applyTheme(cfg.theme); break;
    case QP_MICGAIN: cfg.micGain = ok ? (cfg.micGain + 1) % 5 : constrain(cfg.micGain + d, 0, 4); if (Mic::active()) Mic::applyGain(); break;
    case QP_SCREEN: if (ok) { qpOpen = false; screenOff = true; M5Cardputer.Display.setBrightness(0); M5Cardputer.Display.sleep(); } break;
    case QP_SLEEP: if (ok) { qpOpen = false; lightSleep(); } break;
  }
  saveSettingsLater();
}
static bool quickKey(const KeyEv& e) {  // true = the panel used the key
  if (!qpOpen) return false;
  KeyCode k = e.nav();
  if (e.code == K_ESC || (e.fn && e.code == K_CHAR && e.ch == ' ')) { qpOpen = false; return true; }
  if (k == K_UP) { qpSel = (qpSel + QP_N - 1) % QP_N; return true; }
  if (k == K_DOWN) { qpSel = (qpSel + 1) % QP_N; return true; }
  if (k == K_LEFT || k == K_RIGHT) { quickAdjust(k == K_RIGHT ? 1 : -1, false); return true; }
  if (k == K_ENTER || (e.code == K_CHAR && e.ch == ' ')) { quickAdjust(1, true); return true; }
  return true;  // everything else is swallowed while the panel is open
}
static void drawQuick() {
  if (!qpOpen) return;
  for (int y = 13; y < 135; y += 2) cv.drawFastHLine(0, y, 240, T.bg0);  // dim what is behind
  panel(28, 14, 184, 112, T.cyan, T.bg1);
  String clk = clockString();
  char hd[48]; snprintf(hd, sizeof(hd), "QUICK  %s", clk.length() ? clk.c_str() : "");
  text(34, 18, hd, T.cyan, 1, false);
  char bt[16]; snprintf(bt, sizeof(bt), "%d%%%s", Batt::pct, Batt::charging ? "+" : "");
  text(206 - textW(bt), 18, bt, T.grey, 1, false);
  static const char* N[QP_N] = {"VOLUME", "BRIGHTNESS", "SOUND", "KEY LOCK", "THEME", "MIC GAIN", "SCREEN OFF", "SLEEP NOW"};
  static const char* G[5] = {"LOW", "QUIET", "NORMAL", "HIGH", "MAX"};
  for (int i = 0; i < QP_N; i++) {
    int y = 30 + i * 10;
    bool s = i == qpSel;
    if (s) { cv.fillRect(30, y - 1, 180, 10, lerpc(T.panel, T.cyan, 0.2f)); cv.fillRect(30, y - 1, 2, 10, T.cyan); }
    text(36, y, N[i], s ? T.white : T.grey, 1, false);
    char v[24] = "";
    auto bar = [&](float f) {
      cv.fillRect(118, y + 2, 60, 4, T.dim);
      for (int k = 0; k < (int)(60 * f); k++) cv.drawFastVLine(118 + k, y + 2, 4, gradc(k / 60.f));
    };
    switch (i) {
      case QP_VOL: bar(cfg.mute ? 0 : cfg.volume / 255.f); snprintf(v, sizeof(v), "%d", cfg.volume * 100 / 255); break;
      case QP_BRI: bar(cfg.bright / 255.f); snprintf(v, sizeof(v), "%d", cfg.bright * 100 / 255); break;
      case QP_MUTE: snprintf(v, sizeof(v), "%s", cfg.mute ? "MUTED" : "ON"); break;
      case QP_LOCK: snprintf(v, sizeof(v), "%s", keysLocked ? "ON" : "OFF"); break;
      case QP_THEME: snprintf(v, sizeof(v), "%s", themeName(cfg.theme)); break;
      case QP_MICGAIN: snprintf(v, sizeof(v), "%s", G[cfg.micGain]); break;
      default: snprintf(v, sizeof(v), "OK"); break;
    }
    text(206 - textW(v), y, v, s ? T.cyan : T.dim, 1, false);
  }
  text(34, 114, "^v PICK  <> CHANGE  ESC CLOSE", T.dim, 1, false);
}

// ------------------------------------------------------------------ WHAT'S NEW (first start of a new version)
struct WhatsNewApp : App {
  int page = 0;
  WhatsNewApp() { name = "WHATS NEW"; }
  bool key(const KeyEv& e) override {
    KeyCode k = e.nav();
    if (k == K_RIGHT || k == K_DOWN || e.code == K_ENTER || (e.code == K_CHAR && e.ch == ' ')) { if (++page > 4) goHome(); return true; }
    if (k == K_LEFT || k == K_UP) { if (page) page--; return true; }
    if (e.code == K_ESC) { goHome(); return true; }
    return true;
  }
  void draw() override {
    background();
    statusBar("WHAT'S NEW", T.cyan);
    if (page == 0) {
      textC(120, 18, "WAVE OS 2.2", T.white, 2);
      drawIcon(10, 36, IC_SLITS, 2, T.pink);
      text(48, 36, "LAB > SLITS: 1-10 SLITS,", T.white, 1, false);
      text(48, 46, "15 SETTINGS, WHITE LIGHT,", T.white, 1, false);
      text(48, 56, "ELECTRONS, DETECTOR", T.white, 1, false);
      drawIcon(10, 74, IC_NFC, 2, T.yel);
      text(48, 76, "NEW NFC SLOT: PN532 ON THE", T.white, 1, false);
      text(48, 86, "ANY GPIO (I2C): READ, DUMP,", T.white, 1, false);
      text(48, 96, "WRITE LINKS TO NTAG TAGS", T.white, 1, false);
    } else if (page == 1) {
      textC(120, 18, "WAVE OS 2.1", T.white, 2);
      textC(120, 36, "PERIODIC TABLE", T.cyan, 1, false);
      drawIcon(10, 52, IC_ELEMENTS, 2, T.green);
      text(48, 50, "TOOLS > ELEMENTS: ALL 118", T.white, 1, false);
      text(48, 60, "TYPE FE OR 26 TO JUMP,", T.white, 1, false);
      text(48, 70, "TAB: CATEGORY / EN / STATE", T.white, 1, false);
      text(48, 84, "MUSIC: FOLDERS A-Z, NO", T.yel, 1, false);
      text(48, 94, "STUTTER, SHUFFLE KEPT", T.yel, 1, false);
    } else if (page == 2) {
      textC(120, 18, "WAVE OS 2.0", T.white, 2);
      textC(120, 36, "THE BIG RENEWAL", T.cyan, 1, false);
      drawIcon(10, 52, IC_JUMPER, 2, T.blue);
      text(48, 50, "GAMES: JUMPER, SKY ACE,", T.white, 1, false);
      text(48, 60, "NITRO + PAUSE MENU AND", T.white, 1, false);
      text(48, 70, "EFFECTS IN EVERY GAME", T.white, 1, false);
      text(48, 84, "FUN: GEMS, AQUARIUM, DAILY", T.green, 1, false);
      text(48, 94, "LAB: GALAXY, PENDULUM, VIS", T.pink, 1, false);
    } else if (page == 3) {
      textC(120, 18, "THE MIC WORKS", T.white, 2);
      drawIcon(14, 44, IC_MIC, 2, T.red);
      text(54, 44, "NEW MIC CATEGORY:", T.grey, 1, false);
      text(54, 56, "RECORDER  TUNER", T.white, 1, false);
      text(54, 68, "SOUND METER  VOICE FX", T.white, 1, false);
      text(54, 82, "PET HEARS YOU (V)", T.white, 1, false);
      text(54, 94, "MIC GAIN IN SETUP", T.dim, 1, false);
    } else {
      textC(120, 18, "ALSO NEW", T.white, 2);
      text(12, 40, "FN+SPACE", T.cyan, 1, false); text(72, 40, "QUICK PANEL: VOLUME,", T.white, 1, false);
      text(72, 50, "BRIGHTNESS, THEME, SLEEP", T.white, 1, false);
      text(12, 64, "TROPHIES", T.yel, 1, false); text(72, 64, "34 TO UNLOCK + STATS", T.white, 1, false);
      text(12, 78, "PC", T.cyan, 1, false); text(72, 78, "SIMULATOR FOR LINUX", T.white, 1, false);
      text(12, 94, "V" FW_VER, T.dim, 1, false); text(72, 94, "SEE CHANGELOG.MD", T.dim, 1, false);
    }
    for (int i = 0; i < 5; i++) cv.fillRect(102 + i * 8, 106, page == i ? 6 : 3, 3, page == i ? T.cyan : T.dim);
    hintBar({{"OK", page < 4 ? "NEXT" : "DONE"}, {"ESC", "SKIP"}});
  }
};
void openWhatsNew() { static WhatsNewApp wn; openApp(&wn); }
bool showWhatsNew() {  // once per version
  if (!sdOK) return false;
  File f = SD.open("/waveos/version.txt");
  String v = f ? f.readStringUntil('\n') : String("");
  if (f) f.close();
  v.trim();
  if (v == FW_VER) return false;
  File w = SD.open("/waveos/version.txt", FILE_WRITE);
  if (w) { w.println(FW_VER); w.close(); }
  // a patch release (2.0.0 -> 2.0.1) only fixes things: the pages are about the 2.0 features, don't show them again
  String now = FW_VER;
  if (v.length() && v.substring(0, v.lastIndexOf('.')) == now.substring(0, now.lastIndexOf('.'))) return false;
  return true;
}

static void drawPause() {
  for (int y = 13; y < 135; y += 2) cv.drawFastHLine(0, y, 240, T.bg0);
  panel(66, 30, 108, 74, T.cyan, T.bg1);
  textC(120, 36, "PAUSED", T.white, 2);
  static const char* O[3] = {"RESUME", "RESTART", "QUIT"};
  for (int i = 0; i < 3; i++) {
    int y = 58 + i * 14;
    if (i == pauseSel) { cv.fillRoundRect(74, y - 3, 92, 13, 3, lerpc(T.panel, T.cyan, 0.3f)); }
    textC(120, y, O[i], i == pauseSel ? T.cyan : T.grey, 1, false);
  }
}

void loop() {
  uint32_t t0 = millis();
  M5Cardputer.update();
  auto keys = pollKeys();
  serialDev(keys);
  bool g0 = M5Cardputer.BtnA.wasPressed();
  // Fn+C key lock (pocket mode): only volume (- = _ +) and Fn+C itself get through
  for (size_t i = 0; i < keys.size(); i++) {
    const KeyEv& e = keys[i];
    if (e.fn && e.code == K_CHAR && tolower(e.ch) == 'c' && !e.rep) {
      keysLocked = !keysLocked;
      if (!screenOff) toast(keysLocked ? "KEYS LOCKED  (FN+C TO UNLOCK)" : "KEYS UNLOCKED", 1200);
      Audio::blip(keysLocked ? 660 : 990, 50);
      keys.erase(keys.begin() + i); i--;
      lastInput = millis();
      continue;
    }
    if (!keysLocked) continue;
    char c = e.code == K_CHAR ? e.ch : 0;
    if (c == '-' || c == '_' || c == '=' || c == '+') { if (!e.fn) keys[i].fn = true; continue; }  // volume, in every app
    if (!screenOff && !e.rep) { toast("LOCKED: FN+C TO UNLOCK", 900); lastInput = millis(); }
    keys.erase(keys.begin() + i); i--;
  }
  if (keysLocked) heldKeys.clear();  // games read held keys directly
  if (keysLocked && g0) { g0 = false; if (!screenOff) toast("LOCKED: FN+C TO UNLOCK", 900); }
  if (swallowKeys) {  // the key that woke the device does nothing
    if (M5Cardputer.Keyboard.keyList().empty() && !M5Cardputer.BtnA.isPressed()) swallowKeys = false;
    keys.clear(); g0 = false;
  }
  bool anyInput = !keys.empty() || g0 || (!heldKeys.empty() && !keysLocked);
  if (screenOff && !keys.empty()) {  // screen off: media keys work without waking the screen
    bool media = true;
    for (auto& e : keys) {
      char c = e.code == K_CHAR ? e.ch : 0;
      if (c == '-' || c == '_' || c == '.') volumeChange(-1);
      else if (c == '=' || c == '+' || c == ';') volumeChange(1);
      else if (c == ' ' && Music::active()) Music::pause(!Music::paused());
      else media = false;
    }
    if (media) { keys.clear(); anyInput = g0; }
  }
  if (anyInput) {
    lastInput = millis();
    if (saver || screenOff) {  // wake up, swallow the key
      if (screenOff) { M5Cardputer.Display.wakeup(); invalidateFrame(); }
      saver = false; screenOff = false;
      M5Cardputer.Display.setBrightness(cfg.bright);
      keys.clear(); g0 = false;
    }
  }
  for (auto& e : keys) {
    if (e.fn && e.code == K_CHAR && e.ch == ' ' && !qpOpen && !keysLocked) { qpOpen = true; qpSel = 0; continue; }  // quick panel
    if (quickKey(e)) continue;
    if (pausedGame) {  // RESUME / RESTART / QUIT
      KeyCode k = e.nav();
      if (k == K_UP) pauseSel = (pauseSel + 2) % 3;
      else if (k == K_DOWN) pauseSel = (pauseSel + 1) % 3;
      else if (e.code == K_ESC) pausedGame = false;
      else if (k == K_ENTER || (e.code == K_CHAR && e.ch == ' ')) {
        pausedGame = false;
        if (pauseSel == 1) { Fx::clear(); cur->restart(); toast("RESTART", 700); }
        if (pauseSel == 2) goBack();
      }
      continue;
    }
    if (e.code == K_ESC && !e.fn && cur->isGame()) { pausedGame = true; pauseSel = 0; Audio::blip(520, 40, Audio::W_TRI, 0.2f); continue; }
    if (e.fn && e.code == K_CHAR && tolower(e.ch) == 'p') { cur->draw(); screenshot(); continue; }
    if (e.code == K_CHAR && (e.ch == '-' || e.ch == '_' || e.ch == '=' || e.ch == '+') && (e.fn || !cur->ownsPlusMinus())) { volumeChange(e.ch == '-' || e.ch == '_' ? -1 : 1); continue; }
    if (e.fn && e.code == K_CHAR && (e.ch == '[' || e.ch == ']' || e.ch == '{' || e.ch == '}')) { brightnessChange(e.ch == '[' || e.ch == '{' ? -1 : 1); continue; }
    if (e.fn && e.code == K_CHAR && tolower(e.ch) == 'm') { cfg.mute = !cfg.mute; applyVolume(); toast(cfg.mute ? "MUTED (FN+M)" : "SOUND ON", 900); continue; }
    if (e.fn && e.code == K_CHAR && tolower(e.ch) == 'q') {  // boss key: instant calculator, press again to go back
      static App* before = nullptr;
      if (cur == appCalc && before) { App* b = before; before = nullptr; openApp(b); }
      else { before = cur; openApp(appCalc); }
      continue;
    }
    if (e.fn && e.code == K_CHAR && tolower(e.ch) == 'l') { lightSleep(); keys.clear(); break; }  // SLEEP, keeps everything
    if (e.fn && e.code == K_CHAR && tolower(e.ch) == 'b') { screenOff = true; M5Cardputer.Display.setBrightness(0); M5Cardputer.Display.sleep(); continue; }
    if (cfg.click && !cur->wantsAllKeys() && !e.rep) keyClick();
    bool handled = false;
    try { handled = cur->key(e); }
    catch (std::bad_alloc&) { char b[40]; snprintf(b, sizeof(b), "OUT OF MEMORY (%uK)", (unsigned)(ESP.getMaxAllocHeap() / 1024)); toast(b, 2500); memLog("oom-key"); handled = true; }
    if (handled && cur->saveKey()) { cur->stateDirty = true; cur->stateT = millis(); }
    if (!handled && e.code == K_ESC) goBack();
  }
  if (cur->stateDirty && millis() - cur->stateT > 1000) appStateSave(cur);  // progress survives a reboot / crash
  if (g0) goHome();
  musicTick();
  settingsAutosave();
  timerTick();
  extern void clockTick(); clockTick();  // alarm
  extern void scoreTick(); scoreTick();
  static uint32_t memT = 0;
  if (millis() - memT > 5000) {  // heartbeat over USB serial (for debugging memory)
    memT = millis();
    Serial.printf("[mem] tick free=%u maxblock=%u minfree=%u app=%s music=%d\n", (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getMaxAllocHeap(),
                  (unsigned)ESP.getMinFreeHeap(), cur->name, Music::active() && !Music::paused());
    Serial.printf("[audio] underruns=%u sdretries=%u\n", (unsigned)Music::underrunCount(), (unsigned)Music::sdRetryCount());
    if (perfN) Serial.printf("[perf] app=%s frames=%u draw=%uus push=%uus worst=%ums\n", cur->name, (unsigned)perfN, (unsigned)(perfDraw / perfN),
                             (unsigned)(perfPush / perfN), (unsigned)perfMax);
    perfN = 0; perfDraw = perfPush = 0; perfMax = 0;
  }
  lowBatteryTick();
  irTick();
  if (!pausedGame) { try { cur->tick(); } catch (std::bad_alloc&) { toast("OUT OF MEMORY", 2500); } }
  Trophy::tick();

  uint32_t idle = millis() - lastInput;
  bool busy = (Music::active() && !Music::paused()) || Looper::playing || Looper::counting || cur == appFlash || cur == appClock || Mic::active();
  if (cfg.sleepMin && !busy && idle > cfg.sleepMin * 60000UL) lightSleep();  // auto sleep: same as Fn+L
  if (!Batt::usb && Batt::pct >= 0 && Batt::mv > 2500 && Batt::mv < 3320 && millis() > 30000) deepSleep();  // protect the battery
  if (!saver && !screenOff && cfg.dimSec && idle > cfg.dimSec * 1000UL && cur != appMetro && cur != appFlash && cur != appClock) {
    saver = true;
    M5Cardputer.Display.setBrightness(std::max(10, cfg.bright / 4));
  }
  // music playing + idle: switch the screen off (the backlight is the biggest power draw)
  bool musicOn = Music::active() && !Music::paused();
  if (!screenOff && musicOn && cfg.musicOff && idle > cfg.musicOff * 1000UL && cur != appMetro) {
    saver = false; screenOff = true; M5Cardputer.Display.setBrightness(0); M5Cardputer.Display.sleep();
  }
  powerTick(screenOff);
  uint32_t offAfter = busy ? 30000UL : 120000UL;
  if (saver && idle > cfg.dimSec * 1000UL + offAfter) { saver = false; screenOff = true; M5Cardputer.Display.setBrightness(0); M5Cardputer.Display.sleep(); }

  if (screenOff) { delay(70); return; }  // keys are still polled, audio keeps running
  if (saver) drawSaver();
  else {
    uint32_t d0 = micros();
#ifdef CLIP_LOG
    { extern bool clipQuiet; clipQuiet = cur == appHome || cur == appTools || cur == appGames || cur == appFun; }
#endif
    try { cur->draw(); } catch (std::bad_alloc&) { cv.fillSprite(T.bg0); textC(120, 60, "OUT OF MEMORY", T.red); }
    Fx::draw();
    {  // app switch: the new screen slides in (about 140 ms)
      uint32_t el = millis() - transT;
      if (el < 140) { float k = 1 - el / 140.f; int dx = (int)(k * k * 120) * transDir; cv.scroll(dx, 0); invalidateFrame(); }
    }
    if (pausedGame) drawPause();
    drawToast(); drawVolume(); drawQuick();
    perfDraw += micros() - d0;
  }
  uint32_t p0 = micros();
  pushFrame();
  perfPush += micros() - p0; perfN++;
  uint32_t ft = millis() - t0; if (ft > perfMax) perfMax = ft;
  if (ft > 150) Serial.printf("[perf] slow frame %ums app=%s\n", (unsigned)ft, cur->name);
  uint32_t frame = saver ? 125 : (cur == appMusic || cur == appHome || cur == appNotes || cur == appSettings) ? 50 : 33;
  uint32_t dt = millis() - t0;
  if (dt < frame) delay(frame - dt);
}

String clockString() {  // "HH:MM" once the time was set (CLOCK app), else ""
  time_t t = time(nullptr);
  if (t < 1700000000) return String();
  struct tm tm; localtime_r(&t, &tm);
  char b[10];
  if (cfg.h12) snprintf(b, sizeof(b), "%d:%02d%s", (tm.tm_hour + 11) % 12 + 1, tm.tm_min, tm.tm_hour < 12 ? "A" : "P");
  else snprintf(b, sizeof(b), "%02d:%02d", tm.tm_hour, tm.tm_min);
  return String(b);
}
App* appWifi = nullptr;
