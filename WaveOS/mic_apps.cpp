// WAVE OS 2 - MIC apps: RECORDER (voice memos as WAV), TUNER (guitar / chromatic), SOUND METER
// (level, spectrum, clap counter) and VOICE FX (record a line, play it back as a chipmunk / robot ...)
#include "common.h"
#include "audio.h"

static const char* GAIN_NAMES[5] = {"LOW", "QUIET", "NORMAL", "HIGH", "MAX"};
static const char* NOTE_NAMES[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};

// level bar: -60 dBFS .. 0 dBFS, green / yellow / red
static void levelBar(int x, int y, int w, int h, float db, float pk) {
  cv.fillRect(x, y, w, h, T.bg1);
  float v = constrain((db + 60) / 60.f, 0.f, 1.f);
  int n = (int)(w * v);
  for (int i = 0; i < n; i += 3) {
    float f = i / (float)w;
    cv.fillRect(x + i, y, 2, h, f > 0.9f ? T.red : f > 0.75f ? T.yel : T.green);
  }
  int px = x + (int)(w * constrain((pk + 60) / 60.f, 0.f, 1.f));
  cv.drawFastVLine(std::min(px, x + w - 1), y - 1, h + 2, T.white);
}

static void micError(const char* title) {
  background();
  statusBar(title, T.red);
  textC(120, 50, "MICROPHONE NOT AVAILABLE", T.red);
  textC(120, 66, Mic::error(), T.grey, 1, false);
  hintBar({{"OK", "RETRY"}, {"ESC", "BACK"}});
}

static void wavHeader(File& f, uint32_t rate, uint32_t dataBytes) {
  uint8_t h[44];
  auto w32 = [&](int o, uint32_t v) { h[o] = v; h[o + 1] = v >> 8; h[o + 2] = v >> 16; h[o + 3] = v >> 24; };
  auto w16 = [&](int o, uint16_t v) { h[o] = v; h[o + 1] = v >> 8; };
  memcpy(h, "RIFF", 4); w32(4, 36 + dataBytes); memcpy(h + 8, "WAVEfmt ", 8);
  w32(16, 16); w16(20, 1); w16(22, 1); w32(24, rate); w32(28, rate * 2); w16(32, 2); w16(34, 16);
  memcpy(h + 36, "data", 4); w32(40, dataBytes);
  f.seek(0);
  f.write(h, 44);
}

// =====================================================================================================
// RECORDER
// =====================================================================================================
struct RecorderApp : App {
  struct Rec { String name; uint32_t bytes; };
  std::vector<Rec> list;
  int sel = 0, top = 0;
  bool recording = false, confirmDel = false, help = false;
  File f;
  String path;
  uint32_t bytes = 0, recT0 = 0;
  uint8_t wave[200] = {};  // scrolling peaks while recording
  int waveN = 0;
  RecorderApp() { name = "RECORDER"; }
  void scan() {
    list.clear();
    ensureDir("/recordings");
    File d = SD.open("/recordings");
    while (d) {
      bool dir = false;
      String p = d.getNextFileName(&dir);
      if (!p.length()) break;
      String n = p.substring(p.lastIndexOf('/') + 1);  // file name with its extension
      String l = n; l.toLowerCase();
      if (dir || !l.endsWith(".wav") || n.startsWith("_") || n.startsWith(".")) continue;
      File x = SD.open(p);
      list.push_back({n, x ? (uint32_t)x.size() : 0});
    }
    std::sort(list.begin(), list.end(), [](const Rec& a, const Rec& b) { return a.name > b.name; });  // newest first
    sel = constrain(sel, 0, (int)list.size());
  }
  void enter() override { help = false; confirmDel = false; scan(); }
  void leave() override { if (recording) stopRec(); Mic::stop(); }
  String nextName() {
    for (int i = 1; i < 1000; i++) {
      char b[40]; snprintf(b, sizeof(b), "/recordings/REC%03d.wav", i);
      if (!SD.exists(b)) return b;
    }
    return "/recordings/REC999.wav";
  }
  void startRec() {
    if (!sdOK) { toast("NO SD CARD", 1200); return; }
    path = nextName();
    f = SD.open(path, FILE_WRITE);
    if (!f) { toast("CAN'T WRITE TO SD", 1400); return; }
    if (!Mic::start(16000)) { f.close(); SD.remove(path); toast(Mic::error(), 1600); return; }
    wavHeader(f, 16000, 0);
    bytes = 0; recT0 = millis(); waveN = 0; recording = true;
    Mic::skipToNow();
  }
  void stopRec() {
    pump();
    recording = false;
    wavHeader(f, Mic::sampleRate(), bytes);
    f.close();
    Mic::stop();
    char b[48]; snprintf(b, sizeof(b), "SAVED %s  %s", baseName(path).c_str(), fmtTime(bytes / 32000).c_str());
    toast(b, 1600);
    if (bytes < 3200) { SD.remove(path); toast("TOO SHORT - NOT SAVED", 1200); }
    else Trophy::unlock("VOICE MEMO");
    scan();
    sel = 1;
  }
  void pump() {  // move what the mic captured into the file
    static int16_t buf[1024];
    size_t n;
    while ((n = Mic::read(buf, 1024)) > 0) {
      f.write((const uint8_t*)buf, n * 2);
      bytes += n * 2;
      for (size_t i = 0; i < n; i += 160) {  // one peak per 10 ms
        int p = 0;
        for (size_t k = i; k < std::min(n, i + 160); k++) p = std::max(p, abs((int)buf[k]));
        memmove(wave, wave + 1, sizeof(wave) - 1);
        wave[sizeof(wave) - 1] = (uint8_t)std::min(255, p >> 6);
        waveN++;
      }
    }
  }
  void tick() override {
    if (!recording) return;
    pump();
    if (bytes > 32000u * 60 * 30) stopRec();  // 30 minutes max per file
  }
  bool key(const KeyEv& e) override {
    if (help) { help = false; return true; }
    if (recording) {
      if (e.code == K_ENTER || e.code == K_ESC || (e.code == K_CHAR && (e.ch == ' ' || tolower(e.ch) == 'r'))) { stopRec(); return true; }
      return true;
    }
    if (confirmDel) {
      confirmDel = false;
      if (e.code == K_CHAR && tolower(e.ch) == 'y' && sel > 0) {
        SD.remove(String("/recordings/") + list[sel - 1].name);
        toast("DELETED", 900);
        scan();
      }
      return true;
    }
    if (e.code == K_CHAR && e.ch == '?') { help = true; return true; }
    KeyCode k = e.nav();
    int n = list.size() + 1;
    if (k == K_UP) { sel = (sel + n - 1) % n; return true; }
    if (k == K_DOWN) { sel = (sel + 1) % n; return true; }
    if (e.code == K_CHAR && tolower(e.ch) == 'r') { startRec(); return true; }
    if (e.code == K_CHAR && tolower(e.ch) == 'g') { cfg.micGain = (cfg.micGain + 1) % 5; saveSettingsLater(); toast((String("MIC GAIN ") + GAIN_NAMES[cfg.micGain]).c_str(), 900); return true; }
    if (k == K_ENTER) {
      if (sel == 0) startRec();
      else if (!playFileOnce((String("/recordings/") + list[sel - 1].name).c_str())) toast("CAN'T PLAY THIS FILE", 1200);
      else toast("PLAYING  (SPACE PAUSES)", 1000);
      return true;
    }
    if (e.code == K_CHAR && e.ch == ' ' && Music::active()) { Music::pause(!Music::paused()); return true; }
    if ((e.code == K_BACK || (e.code == K_CHAR && tolower(e.ch) == 'd')) && sel > 0) { confirmDel = true; return true; }
    return false;
  }
  void draw() override {
    background();
    if (recording) {
      statusBar("RECORDING", T.red);
      uint32_t s = (millis() - recT0) / 1000;
      if ((millis() / 500) % 2) cv.fillCircle(16, 28, 5, T.red);
      text(28, 22, fmtTime(s).c_str(), T.white, 2);
      char b[40]; snprintf(b, sizeof(b), "%s  %uK", baseName(path).c_str(), (unsigned)(bytes / 1024));
      text(236 - textW(b), 26, b, T.grey, 1, false);
      panel(4, 42, 232, 54, T.red, T.bg1);
      for (int i = 0; i < (int)sizeof(wave); i++) {
        int h = wave[i] * 24 / 255 + (wave[i] ? 1 : 0);
        cv.drawFastVLine(20 + i, 69 - h, h * 2 + 1, lerpc(T.red, T.yel, wave[i] / 255.f));
      }
      levelBar(8, 102, 224, 6, Mic::level(), Mic::peak());
      hintBar({{"OK", "STOP + SAVE"}, {"ESC", "STOP"}});
      return;
    }
    statusBar("RECORDER", T.red);
    panel(4, 15, 232, 92, T.edge);
    int n = list.size() + 1, rows = 7;
    if (sel < top) top = sel;
    if (sel >= top + rows) top = sel - rows + 1;
    for (int r = 0; r < rows && top + r < n; r++) {
      int i = top + r, y = 19 + r * 12;
      bool s = i == sel;
      if (s) { cv.fillRect(6, y - 2, 228, 12, lerpc(T.panel, T.red, 0.18f)); cv.fillRect(6, y - 2, 2, 12, T.red); }
      if (i == 0) { cv.fillCircle(15, y + 3, 3, T.red); text(24, y, "NEW RECORDING", s ? T.white : T.grey, 1, false); continue; }
      const Rec& rc = list[i - 1];
      text(12, y, rc.name.c_str(), s ? T.white : T.grey, 1, false);
      String d = fmtTime(rc.bytes > 44 ? (rc.bytes - 44) / 32000 : 0);
      text(232 - textW(d.c_str()), y, d.c_str(), s ? T.red : T.dim, 1, false);
    }
    if (list.empty()) textC(120, 70, "NO RECORDINGS YET", T.dim, 1, false);
    char g[40]; snprintf(g, sizeof(g), "GAIN %s  (G)", GAIN_NAMES[cfg.micGain]);
    text(8, 110, g, T.dim, 1, false);
    if (confirmDel) {
      panel(40, 44, 160, 34, T.red, T.bg1);
      textC(120, 50, "DELETE THIS RECORDING?", T.white, 1, false);
      textC(120, 63, "Y = YES   ANY KEY = NO", T.grey, 1, false);
    }
    hintBar({{"R", "REC"}, {"OK", "PLAY"}, {"D", "DELETE"}, {"?", "HELP"}});
    if (help) helpOverlay("RECORDER", {"R / OK ON NEW  START RECORDING", "OK / ESC  STOP AND SAVE", "OK ON A FILE  PLAY IT", "SPACE  PAUSE PLAYBACK",
                                       "D / DEL  DELETE (Y TO CONFIRM)", "G  MIC GAIN", "FILES: /recordings/RECnnn.wav", "16 KHZ MONO, ~2 MB PER MINUTE"});
  }
};
App* appRecorder = new RecorderApp();

// =====================================================================================================
// TUNER: YIN pitch detection on the newest 2048 samples
// =====================================================================================================
struct TunerApp : App {
  static constexpr int N = 2048, W = 1024, TMIN = 12, TMAX = 440;  // 36 Hz .. 1330 Hz at 16 kHz
  struct Tuning { const char* name; int8_t m[6]; };                // MIDI notes, low string first
  static constexpr int NT = 7;
  const Tuning TUN[NT] = {{"STANDARD", {40, 45, 50, 55, 59, 64}}, {"DROP D", {38, 45, 50, 55, 59, 64}},
                          {"HALF DOWN", {39, 44, 49, 54, 58, 63}}, {"DROP C", {36, 43, 48, 53, 57, 62}},
                          {"DADGAD", {38, 45, 50, 55, 57, 62}},    {"OPEN G", {38, 43, 50, 55, 59, 62}},
                          {"OPEN D", {38, 45, 50, 54, 57, 62}}};
  int16_t* buf = nullptr;
  float* d = nullptr;
  float freq = 0, shown = 0, midi = 0, cents = 0, needle = 0;
  int played = -1;        // the note actually played (nearest semitone)
  int target = -1;        // the string being tuned (MIDI note), -1 in chromatic mode
  int lockStr = -1;       // 0..5 = the user picked the string, -1 = automatic
  uint32_t lastHeard = 0;
  int tuning = 0;         // 0..NT-1, NT = chromatic
  bool help = false;
  int a4 = 440;
  float hist[7] = {};
  int hn = 0;
  TunerApp() { name = "TUNER"; }
  const char* saveKey() override { return "tuner2"; }
  void persist(Persist& p) override { p.io(tuning); p.io(a4); if (p.loading) tuning = constrain(tuning, 0, NT); }
  bool chromatic() const { return tuning >= NT; }
  void enter() override {
    help = false; lockStr = -1;
    buf = (int16_t*)malloc(N * 2);
    d = (float*)malloc((TMAX + 2) * sizeof(float));
    freq = shown = 0; played = target = -1; hn = 0;
    if (buf && d) Mic::start(16000);
  }
  void leave() override { Mic::stop(); free(buf); free(d); buf = nullptr; d = nullptr; }
  float detect() {
    if (Mic::latest(buf, N) < (size_t)N) return 0;
    if (Mic::level() < -55) return 0;
    for (int tau = TMIN; tau <= TMAX; tau++) {  // difference function
      int64_t s = 0;
      const int16_t* a = buf;
      const int16_t* b = buf + tau;
      for (int i = 0; i < W; i += 2) { int v = (a[i] - b[i]); s += (int64_t)v * v; }
      d[tau] = (float)s;
    }
    float run = 0;  // cumulative mean normalised difference
    for (int tau = TMIN; tau <= TMAX; tau++) {
      run += d[tau];
      d[tau] = run > 0 ? d[tau] * (tau - TMIN + 1) / run : 1;
    }
    int best = -1;
    for (int tau = TMIN + 1; tau < TMAX; tau++)
      if (d[tau] < 0.12f && d[tau] <= d[tau - 1] && d[tau] <= d[tau + 1]) { best = tau; break; }
    if (best < 0) {  // no clear dip: take the deepest one if it is good enough
      float m = 1; for (int tau = TMIN + 1; tau < TMAX; tau++) if (d[tau] < m) { m = d[tau]; best = tau; }
      if (m > 0.3f) return 0;
    }
    float x0 = d[best - 1], x1 = d[best], x2 = d[best + 1];  // parabolic interpolation
    float den = x0 + x2 - 2 * x1;
    float t = best + (fabsf(den) > 1e-6f ? 0.5f * (x0 - x2) / den : 0);
    return Mic::sampleRate() / t;
  }
  void tick() override {
    if (!Mic::active()) return;
    float f = detect();
    if (f > 30 && f < 1400) {
      // octave slips (a string's harmonics fool the detector): keep the octave we were in
      if (freq > 0) {
        float r = f / freq;
        if (r > 1.85f && r < 2.15f) f *= 0.5f;
        else if (r > 0.465f && r < 0.54f) f *= 2.f;
      }
      hist[hn++ % 7] = f;
      float s[7]; int k = std::min(hn, 7);
      memcpy(s, hist, sizeof(float) * k);
      std::sort(s, s + k);
      freq = s[k / 2];
      lastHeard = millis();
    }
    if (millis() - lastHeard > 1500) { freq = 0; hn = 0; played = -1; }
    if (freq <= 0) return;
    midi = 69 + 12 * log2f(freq / a4);
    played = (int)lroundf(midi);
    if (chromatic()) target = played;
    else if (lockStr >= 0) target = TUN[tuning].m[lockStr];
    else {  // the string you are probably tuning: the nearest one in this tuning
      int bestS = TUN[tuning].m[0];
      for (int s : TUN[tuning].m) if (fabsf(midi - s) < fabsf(midi - bestS)) bestS = s;
      target = bestS;
    }
    cents = (midi - target) * 100;
    shown += (freq - shown) * 0.4f;
    needle += (constrain(cents, -50.f, 50.f) - needle) * 0.35f;
    static uint32_t tuneT = 0;
    if (fabsf(cents) < 5) { if (!tuneT) tuneT = millis(); else if (millis() - tuneT > 1500) Trophy::unlock("IN TUNE"); } else tuneT = 0;
  }
  bool key(const KeyEv& e) override {
    if (help) { help = false; return true; }
    if (!Mic::active() && e.code == K_ENTER) { Mic::start(16000); return true; }
    if (e.code == K_CHAR && e.ch == '?') { help = true; return true; }
    if (e.code == K_TAB || (e.code == K_CHAR && tolower(e.ch) == 't')) {
      tuning = (tuning + 1) % (NT + 1); lockStr = -1;
      toast(chromatic() ? "CHROMATIC (ANY NOTE)" : TUN[tuning].name, 900);
      return true;
    }
    if (e.code == K_CHAR && e.ch >= '1' && e.ch <= '6' && !chromatic()) {
      int sidx = e.ch - '1';
      lockStr = lockStr == sidx ? -1 : sidx;
      toast(lockStr < 0 ? "AUTO STRING" : "STRING LOCKED", 700);
      return true;
    }
    if (e.code == K_CHAR && e.ch == '0') { lockStr = -1; toast("AUTO STRING", 700); return true; }
    KeyCode k = e.nav();
    if (k == K_LEFT || k == K_RIGHT) { a4 = constrain(a4 + (k == K_RIGHT ? 1 : -1), 430, 450); return true; }
    if (e.code == K_CHAR && tolower(e.ch) == 'g') { cfg.micGain = (cfg.micGain + 1) % 5; Mic::stop(); Mic::start(16000); saveSettingsLater(); toast((String("MIC GAIN ") + GAIN_NAMES[cfg.micGain]).c_str(), 900); return true; }
    return false;
  }
  static void noteName(char* b, int n) { snprintf(b, 8, "%s%d", NOTE_NAMES[((n % 12) + 12) % 12], n / 12 - 1); }
  void draw() override {
    if (!Mic::active()) { micError("TUNER"); return; }
    background();
    statusBar(chromatic() ? "TUNER  CHROMATIC" : (String("TUNER  ") + TUN[tuning].name).c_str(), T.green);
    bool live = freq > 0 && played >= 0;
    bool inTune = live && fabsf(cents) < 5;
    float semis = cents / 100;
    uint16_t col = !live ? T.dim : inTune ? T.green : fabsf(cents) < 20 ? T.yel : T.red;
    int cx = 120, cy = 104, r = 74;
    for (int c = -50; c <= 50; c += 5) {  // gauge
      float a = (c / 50.f) * 1.0f - 1.5708f;
      int l = c % 25 == 0 ? 9 : 4;
      cv.drawLine(cx + cosf(a) * r, cy + sinf(a) * r, cx + cosf(a) * (r - l), cy + sinf(a) * (r - l), abs(c) <= 5 ? T.green : T.dim);
    }
    cv.fillArc(cx, cy, r + 3, r + 1, 270 - 3, 270 + 3, T.green);
    if (live) {
      float a = (needle / 50.f) * 1.0f - 1.5708f;
      cv.drawWideLine(cx + cosf(a) * (r - 22), cy + sinf(a) * (r - 22), cx + cosf(a) * (r - 4), cy + sinf(a) * (r - 4), 2, col);
      cv.fillCircle(cx + cosf(a) * (r - 4), cy + sinf(a) * (r - 4), 2, col);
      // the note you are actually playing, big
      char b[8]; snprintf(b, sizeof(b), "%s", NOTE_NAMES[((played % 12) + 12) % 12]);
      uint16_t pc = played == target ? col : T.white;
      textC(cx, 42, b, pc, 4);
      char o[8]; snprintf(o, sizeof(o), "%d", played / 12 - 1);
      text(cx + textW(b, 4) / 2 + 3, 62, o, pc, 2);
      char f[24]; snprintf(f, sizeof(f), "%.1f HZ", shown);
      text(6, 18, f, T.grey, 1, false);
      char c[20];
      if (fabsf(semis) >= 1) snprintf(c, sizeof(c), "%+.1f SEMI", semis);
      else snprintf(c, sizeof(c), "%+d CENTS", (int)lroundf(cents));
      text(234 - textW(c), 18, c, col, 1, false);
      // what to do, relative to the target string
      char t[40], tn[8]; noteName(tn, target);
      if (inTune) snprintf(t, sizeof(t), "%s IN TUNE", tn);
      else if (chromatic()) snprintf(t, sizeof(t), "%s", cents < 0 ? "FLAT - TIGHTEN" : "SHARP - LOOSEN");
      else snprintf(t, sizeof(t), "%s %s %s", cents < 0 ? "TIGHTEN UP TO" : "LOOSEN DOWN TO", tn, fabsf(semis) >= 1 ? "(FAR OFF)" : "");
      textC(cx, 84, t, col, 1, false);
    } else {
      textC(cx, 46, "PLAY A STRING", T.dim, 2);
      levelBar(60, 84, 120, 4, Mic::level(), Mic::peak());
    }
    if (!chromatic()) {  // the strings of this tuning; the one being tuned lights up
      for (int i = 0; i < 6; i++) {
        int m = TUN[tuning].m[i];
        bool on = live && m == target, locked = lockStr == i;
        int x = 6 + i * 21, y = 106;
        cv.fillRoundRect(x, y, 19, 13, 2, on ? col : locked ? T.edge : T.panel);
        if (locked) cv.drawRoundRect(x, y, 19, 13, 2, T.cyan);
        char n[4]; snprintf(n, sizeof(n), "%s", NOTE_NAMES[m % 12]);
        textC(x + 10, y + 3, n, on ? T.bg0 : T.grey, 1, false);
      }
    } else text(8, 110, "ANY NOTE", T.grey, 1, false);
    char a[16]; snprintf(a, sizeof(a), "A4=%d", a4);
    text(234 - textW(a), 110, a, T.dim, 1, false);
    hintBar({{"TAB", "TUNING"}, {"1-6", "STRING"}, {"<>", "A4"}, {"?", "HELP"}});
    if (help) helpOverlay("TUNER", {"BIG LETTER = THE NOTE YOU PLAY", "BOTTOM = THE STRINGS OF THE TUNING", "  THE LIT ONE IS BEING TUNED", "TAB  TUNING: STANDARD, DROP D,",
                                    "  HALF DOWN, DROP C, DADGAD,", "  OPEN G, OPEN D, CHROMATIC", "1-6  LOCK A STRING (WAY OFF)", "0  AUTO STRING  < >  A4  G  GAIN"});
  }
};
App* appTuner = new TunerApp();

// =====================================================================================================
// SOUND METER: loudness, history, spectrum, clap counter
// =====================================================================================================
void fft(float* re, float* im, int n) {  // in place, n = power of 2 (also used by LAB VISUALIZER)
  for (int i = 1, j = 0; i < n; i++) {
    int bit = n >> 1;
    for (; j & bit; bit >>= 1) j ^= bit;
    j ^= bit;
    if (i < j) { std::swap(re[i], re[j]); std::swap(im[i], im[j]); }
  }
  for (int len = 2; len <= n; len <<= 1) {
    float a = -2 * PI / len, wr = cosf(a), wi = sinf(a);
    for (int i = 0; i < n; i += len) {
      float cr = 1, ci = 0;
      for (int k = 0; k < len / 2; k++) {
        float ur = re[i + k], ui = im[i + k];
        float vr = re[i + k + len / 2] * cr - im[i + k + len / 2] * ci;
        float vi = re[i + k + len / 2] * ci + im[i + k + len / 2] * cr;
        re[i + k] = ur + vr; im[i + k] = ui + vi;
        re[i + k + len / 2] = ur - vr; im[i + k + len / 2] = ui - vi;
        float nr = cr * wr - ci * wi; ci = cr * wi + ci * wr; cr = nr;
      }
    }
  }
}

struct SoundMeterApp : App {
  enum { METER, SPECTRUM, CLAPS, NMODE } mode = METER;
  static constexpr int FN = 512, BANDS = 28;
  float hist[220] = {};
  float bands[BANDS] = {}, bandPk[BANDS] = {};
  float mx = -90, mn = 0, sum = 0;
  int cnt = 0, claps = 0;
  uint32_t histT = 0, lastClap = 0, clapFlash = 0;
  float avg = -60;
  bool help = false;
  SoundMeterApp() { name = "SOUND METER"; }
  float* fbuf = nullptr;  // FFT work memory (only while the app is open)
  void enter() override { help = false; reset(); fbuf = (float*)malloc(FN * 2 * sizeof(float) + FN * 2); Mic::start(16000); }
  void leave() override { Mic::stop(); free(fbuf); fbuf = nullptr; }
  void reset() { for (auto& h : hist) h = -90; mx = -90; mn = 0; sum = 0; cnt = 0; claps = 0; }
  static float approxDb(float dbfs) { return constrain(dbfs + 100, 20.f, 120.f); }  // rough: depends on the gain setting
  void tick() override {
    if (!Mic::active()) return;
    float l = Mic::level();
    if (millis() - histT > 40) {
      histT = millis();
      memmove(hist, hist + 1, sizeof(hist) - sizeof(float));
      hist[219] = l;
      if (l > -85) { mx = std::max(mx, l); mn = cnt ? std::min(mn, l) : l; sum += l; cnt++; }
      // a clap: sharp jump well above the room level
      if (approxDb(l) > 100) Trophy::unlock("TOO LOUD");
      if (l > -30 && l > avg + 18 && millis() - lastClap > 180) { claps++; if (claps >= 10) Trophy::unlock("CLAPPER"); Fx::ring(120, 60, T.yel); lastClap = clapFlash = millis(); if (mode == CLAPS) Serial.printf("[mic] clap %d\n", claps); }
      avg += (l - avg) * 0.05f;
    }
    if (mode == SPECTRUM && fbuf) {
      int16_t* s = (int16_t*)(fbuf + 2 * FN);
      float* re = fbuf;
      float* im = fbuf + FN;
      if (Mic::latest(s, FN) < (size_t)FN) return;
      for (int i = 0; i < FN; i++) { float w = 0.5f - 0.5f * cosf(2 * PI * i / (FN - 1)); re[i] = s[i] * w / 32768.f; im[i] = 0; }
      fft(re, im, FN);
      for (int b = 0; b < BANDS; b++) {  // log spaced bands from 60 Hz to 8 kHz
        float f0 = 60 * powf(8000 / 60.f, b / (float)BANDS), f1 = 60 * powf(8000 / 60.f, (b + 1) / (float)BANDS);
        int k0 = std::max(1, (int)(f0 * FN / 16000)), k1 = std::max(k0 + 1, (int)(f1 * FN / 16000));
        float e = 0;
        for (int k = k0; k < k1 && k < FN / 2; k++) e += re[k] * re[k] + im[k] * im[k];
        float db = 10 * log10f(e / (k1 - k0) + 1e-9f);
        float v = constrain((db + 52) / 50.f, 0.f, 1.f);
        bands[b] = std::max(v, bands[b] * 0.85f);
        bandPk[b] = std::max(v, bandPk[b] - 0.01f);
      }
    }
  }
  bool key(const KeyEv& e) override {
    if (help) { help = false; return true; }
    if (!Mic::active() && e.code == K_ENTER) { Mic::start(16000); return true; }
    if (e.code == K_CHAR && e.ch == '?') { help = true; return true; }
    KeyCode k = e.nav();
    if (e.code == K_TAB || k == K_RIGHT) { mode = (decltype(mode))((mode + 1) % NMODE); return true; }
    if (k == K_LEFT) { mode = (decltype(mode))((mode + NMODE - 1) % NMODE); return true; }
    if (e.code == K_CHAR && (e.ch == ' ' || tolower(e.ch) == 'r')) { reset(); toast("RESET", 600); return true; }
    if (e.code == K_CHAR && tolower(e.ch) == 'g') { cfg.micGain = (cfg.micGain + 1) % 5; Mic::stop(); Mic::start(16000); saveSettingsLater(); toast((String("MIC GAIN ") + GAIN_NAMES[cfg.micGain]).c_str(), 900); return true; }
    return false;
  }
  void draw() override {
    if (!Mic::active()) { micError("SOUND METER"); return; }
    background();
    static const char* MN[NMODE] = {"SOUND METER", "SPECTRUM", "CLAP COUNTER"};
    statusBar(MN[mode], T.yel);
    float l = Mic::level();
    if (mode == METER) {
      char b[16]; snprintf(b, sizeof(b), "%d", (int)approxDb(l));
      uint16_t c = approxDb(l) > 85 ? T.red : approxDb(l) > 65 ? T.yel : T.green;
      text(10, 20, b, c, 4);
      text(10 + textW(b, 4) + 4, 36, "DB", c, 2);
      static const char* LBL[] = {"QUIET ROOM", "TALKING", "LOUD", "VERY LOUD"};
      float a = approxDb(l);
      text(10, 54, LBL[a < 45 ? 0 : a < 65 ? 1 : a < 85 ? 2 : 3], T.grey, 1, false);
      char st[64];
      snprintf(st, sizeof(st), "MAX %d", cnt ? (int)approxDb(mx) : 0); text(150, 22, st, T.grey, 1, false);
      snprintf(st, sizeof(st), "AVG %d", cnt ? (int)approxDb(sum / cnt) : 0); text(150, 34, st, T.grey, 1, false);
      snprintf(st, sizeof(st), "MIN %d", cnt ? (int)approxDb(mn) : 0); text(150, 46, st, T.grey, 1, false);
      levelBar(8, 64, 224, 6, l, Mic::peak());
      panel(4, 74, 232, 46, T.edge, T.bg1);
      for (int i = 0; i < 220; i++) {
        int h = (int)(constrain((hist[i] + 70) / 70.f, 0.f, 1.f) * 40);
        if (h) cv.drawFastVLine(10 + i, 117 - h, h, lerpc(T.green, T.red, h / 40.f));
      }
    } else if (mode == SPECTRUM) {
      panel(4, 16, 232, 104, T.edge, T.bg1);
      int bw = 224 / BANDS;
      for (int b = 0; b < BANDS; b++) {
        int h = (int)(bands[b] * 92), x = 8 + b * bw;
        for (int y = 0; y < h; y += 3) cv.fillRect(x, 115 - y, bw - 2, 2, gradc(y / 92.f));
        int py = 115 - (int)(bandPk[b] * 92);
        cv.drawFastHLine(x, py, bw - 2, T.white);
      }
      text(8, 108, "60", T.dim, 1, false);
      text(232 - textW("8K"), 108, "8K", T.dim, 1, false);
    } else {
      bool flash = millis() - clapFlash < 200;
      if (flash) cv.fillRect(0, 13, 240, 110, lerpc(T.bg0, T.yel, 0.25f));
      char b[12]; snprintf(b, sizeof(b), "%d", claps);
      textC(120, 34, b, flash ? T.yel : T.white, 5);
      textC(120, 82, claps == 1 ? "CLAP" : "CLAPS", T.grey, 2);
      levelBar(40, 104, 160, 4, l, Mic::peak());
    }
    hintBar({{"<>", "MODE"}, {"SPC", "RESET"}, {"G", "GAIN"}, {"?", "HELP"}});
    if (help) helpOverlay("SOUND METER", {"< > / TAB  METER, SPECTRUM, CLAPS", "SPACE  RESET MAX / AVG / COUNT", "G  MIC GAIN", "DB IS A ROUGH GUIDE, NOT", "  A CALIBRATED SOUND METER",
                                          "CLAPS: SHARP LOUD SOUNDS", "SPEAKER IS OFF WHILE LISTENING"});
  }
};
App* appSoundMeter = new SoundMeterApp();

// =====================================================================================================
// VOICE FX: hold SPACE to record (up to 4 s), let go to hear it back with an effect
// =====================================================================================================
struct VoiceFxApp : App {
  // The clip is streamed to the SD card while you talk and read back from it for the effect, so only a few
  // small buffers are needed (the Cardputer often has under 14 KB in one piece).
  static constexpr int SR = 8000, MAXS = SR * 6;
  static constexpr const char* RAW = "/recordings/_vfx_raw.pcm";
  int len = 0, fx = 1, peak = 1;
  uint8_t env[300] = {};  // one peak per 160 samples (20 ms), for the picture
  bool rec = false, help = false;
  uint32_t recT = 0;
  File rf;
  static constexpr int NFX = 7;
  const char* FXN[NFX] = {"NORMAL", "CHIPMUNK", "MONSTER", "ROBOT", "REVERSE", "ECHO", "ALIEN"};
  VoiceFxApp() { name = "VOICE FX"; }
  const char* saveKey() override { return "voicefx"; }
  void persist(Persist& p) override { p.io(fx); }
  bool wantsAllKeys() override { return true; }
  void enter() override { help = false; }
  void leave() override { if (rec) { rec = false; rf.close(); Mic::stop(); } }
  void startRec() {
    if (!sdOK) { toast("NEEDS THE SD CARD", 1200); return; }
    ensureDir("/recordings");
    rf = SD.open(RAW, FILE_WRITE);
    if (!rf) { toast("CAN'T WRITE TO SD", 1200); return; }
    if (Music::active() && !Music::paused()) Music::pause(true);
    if (!Mic::start(16000)) { rf.close(); toast(Mic::error(), 1400); return; }
    Mic::skipToNow();
    len = 0; peak = 1; memset(env, 0, sizeof(env)); rec = true; recT = millis();
  }
  void collect() {
    int16_t b[256], o[128];
    size_t n;
    while ((n = Mic::read(b, 256)) > 0) {
      int k = 0;
      for (size_t i = 0; i + 1 < n && len < MAXS; i += 2) {   // 16 -> 8 kHz
        int v = (b[i] + b[i + 1]) / 2;
        o[k++] = v;
        int a = abs(v);
        peak = std::max(peak, a);
        uint8_t& e = env[std::min(len / 160, (int)sizeof(env) - 1)];
        e = std::max<int>(e, std::min(255, a >> 6));
        len++;
      }
      rf.write((const uint8_t*)o, k * 2);
    }
  }
  void stopRec() {
    collect();
    rec = false;
    rf.close();
    Mic::stop();
    if (len < SR / 4) { toast("HOLD SPACE WHILE YOU TALK", 1400); len = 0; return; }
    play();
  }
  // reads the raw clip back from the SD card through a small window
  struct Reader {
    File f; int16_t buf[256]; int start = -1, n = 0;
    int16_t at(int i) {
      if (i < start || i >= start + n) {
        start = i & ~255;
        f.seek(start * 2);
        n = f.read((uint8_t*)buf, sizeof(buf)) / 2;
        if (n <= 0) { n = 0; return 0; }
      }
      return i - start < n ? buf[i - start] : 0;
    }
  };
  void play() {
    if (!len || !sdOK) return;
    Reader r1, r2;
    r1.f = SD.open(RAW); r2.f = SD.open(RAW);
    File f = SD.open("/recordings/_voicefx.wav", FILE_WRITE);
    if (!r1.f || !f) { toast("SD CARD ERROR", 1000); return; }
    wavHeader(f, SR, 0);
    uint32_t out = 0;
    int16_t ob[128];
    int on = 0;
    auto emit = [&](float v) {
      ob[on++] = (int16_t)constrain((int)v, -32767, 32767);
      if (on == 128) { f.write((const uint8_t*)ob, on * 2); out += on * 2; on = 0; }
    };
    float g = std::min(8.f, 26000.f / peak);  // normalise to a healthy level
    auto at = [&](Reader& r, float p) { int i = (int)p; float t = p - i; if (i + 1 >= len || i < 0) return 0.f; return (r.at(i) * (1 - t) + r.at(i + 1) * t) * g; };
    float rate = fx == 1 ? 1.6f : fx == 2 ? 0.65f : 1.0f;
    if (fx == 4) { for (int i = len - 1; i >= 0; i--) emit(r1.at(i) * g); }
    else if (fx == 5) {
      const int dl = SR / 4, total = len + dl * 4;
      int16_t* y = (int16_t*)calloc(dl, sizeof(int16_t));  // the last quarter second, for the feedback (4 KB)
      if (y) for (int i = 0; i < total; i++) {
        float x = i < len ? r1.at(i) * g : 0;
        float v = constrain(x + y[i % dl] * 0.5f, -32767.f, 32767.f);
        y[i % dl] = (int16_t)v;
        emit(v * 0.8f);
      }
      free(y);
    } else {
      float ringHz = fx == 3 ? 55 : fx == 6 ? 420 : 0;
      for (float p = 0; p < len - 1; p += rate) {
        float v = at(r1, p);
        if (ringHz) v *= sinf(2 * PI * ringHz * (p / SR));
        if (fx == 3) v = roundf(v / 2048) * 2048;  // a little crunch
        if (fx == 6) v = v * 0.7f + at(r2, p * 0.98f) * 0.3f;
        emit(v);
      }
    }
    if (on) { f.write((const uint8_t*)ob, on * 2); out += on * 2; }
    wavHeader(f, SR, out);
    f.close(); r1.f.close(); r2.f.close();
    playFileOnce("/recordings/_voicefx.wav");
    if (fx >= 1) Trophy::unlock("ROBOT VOICE");
  }
  void tick() override {
    if (!rec) return;
    collect();
    bool held = std::find(heldKeys.begin(), heldKeys.end(), ' ') != heldKeys.end();
    if ((!held && millis() - recT > 250) || len >= MAXS) stopRec();
  }
  bool key(const KeyEv& e) override {
    if (help) { help = false; return true; }
    if (e.code == K_ESC) return false;
    if (rec) return true;
    if (e.code == K_CHAR && e.ch == '?') { help = true; return true; }
    if (e.code == K_CHAR && e.ch == ' ' && !e.rep) { startRec(); return true; }
    if (e.code == K_CHAR && e.ch >= '1' && e.ch <= '0' + NFX) { fx = e.ch - '1'; play(); return true; }
    KeyCode k = e.nav();
    if (k == K_LEFT || k == K_RIGHT || k == K_UP || k == K_DOWN) { fx = (fx + (k == K_RIGHT || k == K_DOWN ? 1 : NFX - 1)) % NFX; play(); return true; }
    if (k == K_ENTER) { play(); return true; }
    if (e.code == K_CHAR && (e.ch == '-' || e.ch == '=' || e.ch == '_' || e.ch == '+')) { volumeChange(e.ch == '-' || e.ch == '_' ? -1 : 1); return true; }
    return true;
  }
  void draw() override {
    background();
    statusBar("VOICE FX", T.purp);
    panel(4, 16, 232, 50, rec ? T.red : T.edge, T.bg1);
    if (rec) {
      cv.fillRect(6, 62, (int)(228 * len / (float)MAXS), 2, T.red);
      levelBar(10, 22, 220, 6, Mic::level(), Mic::peak());
      textC(120, 38, "RECORDING... LET GO OF SPACE", T.red, 1, false);
    }
    int bins = std::min((int)sizeof(env), len / 160 + 1);
    if (len && !rec) {
      for (int x = 0; x < 220; x++) {
        int e = env[std::min(bins - 1, x * bins / 220)];
        int h = std::min(22, e * 22 / 190);
        cv.drawFastVLine(10 + x, 41 - h, h * 2 + 1, gradc(x / 220.f));
      }
      char b[24]; snprintf(b, sizeof(b), "%.1f S", len / (float)SR);
      text(232 - textW(b), 18, b, T.dim, 1, false);
    } else if (!rec) {
      textC(120, 32, "HOLD SPACE AND TALK", T.grey, 1, false);
      textC(120, 44, sdOK ? "UP TO 6 SECONDS" : "NEEDS THE SD CARD", sdOK ? T.dim : T.red, 1, false);
    }
    for (int i = 0; i < NFX; i++) {
      int x = 6 + (i % 4) * 58, y = 72 + (i / 4) * 20;
      bool s = i == fx;
      panel(x, y, 54, 16, s ? T.purp : T.edge, s ? lerpc(T.panel, T.purp, 0.25f) : T.panel);
      textC(x + 27, y + 4, FXN[i], s ? T.white : T.grey, 1, false);
    }
    hintBar({{"SPC", "HOLD=REC"}, {"1-7", "EFFECT"}, {"OK", "REPLAY"}, {"?", "HELP"}});
    if (help) helpOverlay("VOICE FX", {"HOLD SPACE AND SAY SOMETHING", "LET GO: IT PLAYS BACK", "1-7 / ARROWS  PICK AN EFFECT", "OK  PLAY AGAIN", "UP TO 6 SECONDS",
                                       "- =  VOLUME", "LAST CLIP: /recordings/_voicefx.wav"});
  }
};
App* appVoiceFx = new VoiceFxApp();
