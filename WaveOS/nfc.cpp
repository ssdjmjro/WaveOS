// WAVE OS - NFC (its own home slot), a PN532 reader/writer on the Grove port (I2C: SDA = G2, SCL = G1, address 0x24).
// Scans 13.56 MHz tags (ISO 14443A): shows UID / type, reads NTAG + Ultralight pages and their NDEF
// message (links, text), reads MIFARE Classic sectors that use well-known default keys, writes a link or
// text to an NTAG, and saves dumps to /nfc on the SD card.
#include "common.h"
#include "audio.h"

namespace {
constexpr uint8_t PN_ADDR = 0x24;
constexpr uint32_t PN_FREQ = 100000;

// ---------------------------------------------------------------- PN532 link (I2C frames)
struct PN532 {
  bool up = false;
  bool rd(uint8_t* b, int n) {
    auto& I = M5.Ex_I2C;
    if (!I.start(PN_ADDR, true, PN_FREQ)) { I.stop(); return false; }
    bool ok = I.read(b, n, true);
    I.stop();
    return ok;
  }
  bool wr(const uint8_t* b, int n) {
    auto& I = M5.Ex_I2C;
    if (!I.start(PN_ADDR, false, PN_FREQ)) { I.stop(); return false; }
    bool ok = I.write(b, n);
    I.stop();
    return ok;
  }
  bool waitReady(uint32_t ms) {
    uint32_t t = millis();
    do {
      uint8_t s = 0;
      if (rd(&s, 1) && (s & 1)) return true;
      delay(1);
    } while (millis() - t < ms);
    return false;
  }
  // sends a command (data[0] = command code) and waits for the ACK frame
  bool send(const uint8_t* d, int n) {
    uint8_t f[48];
    if (n > 38) return false;
    int k = 0;
    uint8_t len = n + 1, sum = 0xD4;
    f[k++] = 0; f[k++] = 0; f[k++] = 0xFF; f[k++] = len; f[k++] = (uint8_t)(-len); f[k++] = 0xD4;
    for (int i = 0; i < n; i++) { f[k++] = d[i]; sum += d[i]; }
    f[k++] = (uint8_t)(-sum); f[k++] = 0;
    if (!wr(f, k)) return false;
    if (!waitReady(30)) return false;
    uint8_t a[7];
    if (!rd(a, 7)) return false;
    static const uint8_t ACK[6] = {0, 0, 0xFF, 0, 0xFF, 0};
    return !memcmp(a + 1, ACK, 6);
  }
  // reads the answer to command `cmd`: returns the data length after D5 cmd+1, or -1
  int answer(uint8_t cmd, uint8_t* out, int max, uint32_t ms) {
    if (!waitReady(ms)) return -1;
    uint8_t b[64];
    int n = std::min(max + 10, (int)sizeof(b));
    if (!rd(b, n)) return -1;
    int i = 1;
    while (i < 4 && !(b[i] == 0 && b[i + 1] == 0xFF)) i++;  // preamble (some modules skip a 00)
    if (i >= 4) return -1;
    i += 2;
    uint8_t len = b[i], lcs = b[i + 1];
    if ((uint8_t)(len + lcs) || len < 2 || b[i + 2] != 0xD5 || b[i + 3] != cmd + 1) return -1;
    int dl = std::min((int)len - 2, max);
    if (i + 4 + dl > n) return -1;
    memcpy(out, b + i + 4, dl);
    return dl;
  }
  int cmd(const uint8_t* d, int n, uint8_t* out, int max, uint32_t ms = 100) {
    if (!send(d, n)) return -1;
    return answer(d[0], out, max, ms);
  }
  // I2C on any two GPIOs (Grove G2/G1 by default, or the EXT header)
  static i2c_port_t port() { int p = M5.Ex_I2C.getPort(); return p >= 0 ? (i2c_port_t)p : I2C_NUM_0; }
  static bool there(int sda, int scl) {  // anything answering at 0x24 on these pins?
    if (!M5.Ex_I2C.begin(port(), sda, scl)) return false;
    return M5.Ex_I2C.scanID(PN_ADDR, PN_FREQ);
  }
  bool begin(uint8_t ver[4], int sda, int scl) {
    M5.Ex_I2C.begin(port(), sda, scl);
    for (int tries = 0; tries < 3; tries++) {  // the first frame only wakes it up
      uint8_t c = 0x02;
      if (cmd(&c, 1, ver, 4) == 4) {
        const uint8_t sam[] = {0x14, 0x01, 0x14, 0x01};  // normal mode, no IRQ pin
        uint8_t r[4];
        cmd(sam, sizeof(sam), r, sizeof(r));
        const uint8_t retry[] = {0x32, 0x05, 0xFF, 0x01, 0x01};  // give up quickly when no tag is there
        cmd(retry, sizeof(retry), r, sizeof(r));
        return up = true;
      }
      delay(20);
    }
    return up = false;
  }
  void end() { M5.Ex_I2C.release(); up = false; }
  // one ISO 14443A tag: SENS_RES (ATQA), SEL_RES (SAK), UID
  bool list(uint8_t& sak, uint16_t& atqa, uint8_t* uid, uint8_t& ulen) {
    const uint8_t c[] = {0x4A, 0x01, 0x00};
    uint8_t r[40];
    int n = cmd(c, sizeof(c), r, sizeof(r), 120);
    if (n < 6 || r[0] < 1) return false;
    atqa = (r[2] << 8) | r[3]; sak = r[4]; ulen = std::min<uint8_t>(r[5], 10);
    if (n < 6 + ulen) return false;
    memcpy(uid, r + 6, ulen);
    return true;
  }
  // a command to the tag (through the PN532): returns the tag's answer length, -1 = error
  int exchange(const uint8_t* d, int n, uint8_t* out, int max) {
    uint8_t c[40] = {0x40, 0x01};
    if (n > 36) return -1;
    memcpy(c + 2, d, n);
    uint8_t r[24];
    int k = cmd(c, n + 2, r, sizeof(r), 120);
    if (k < 1 || (r[0] & 0x3F)) return -1;
    int dl = std::min(k - 1, max);
    memcpy(out, r + 1, dl);
    return dl;
  }
};
PN532 pn;

// common default keys (factory, MAD, NFC Forum) for reading your own MIFARE Classic tags
const uint8_t KEYS[][6] = {{0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF}, {0xA0, 0xA1, 0xA2, 0xA3, 0xA4, 0xA5}, {0xD3, 0xF7, 0xD3, 0xF7, 0xD3, 0xF7},
                           {0x00, 0x00, 0x00, 0x00, 0x00, 0x00}, {0xB0, 0xB1, 0xB2, 0xB3, 0xB4, 0xB5}, {0xAA, 0xBB, 0xCC, 0xDD, 0xEE, 0xFF}};
constexpr int NKEYS = sizeof(KEYS) / 6;
const char* const URI_PREFIX[] = {"", "http://www.", "https://www.", "http://", "https://", "tel:", "mailto:"};
}  // namespace

struct NfcApp : App {
  enum Mode { NOMOD, SCAN, CARD, READING, DUMP, WRITE } mode = NOMOD;
  enum Kind { K_NONE, K_NTAG, K_CLASSIC, K_ISODEP, K_OTHER } kind = K_NONE;
  uint8_t ver[4] = {}, uid[10] = {}, ulen = 0, sak = 0;
  uint16_t atqa = 0;
  bool present = false, help = false;
  int pages = 0;           // NTAG / Ultralight: pages (4 bytes each); Classic: blocks (16 bytes each)
  uint8_t* mem = nullptr;  // the dump (1 KB)
  static constexpr int MEM = 1024;
  uint8_t ok[64] = {};     // per page/block: read?   Classic per sector: key index + 1 (0 = locked)
  int job = 0, jobN = 0, scroll = 0, misses = 0;
  uint32_t lastPoll = 0, found = 0;
  char ndef[3][44] = {};   // the first NDEF records, as text
  char hist[5][22] = {};   // recent UIDs
  char txt[100] = "https://";
  char msg[40] = "";

  NfcApp() { name = "NFC"; }
  const char* saveKey() override { return "nfc2"; }
  void persist(Persist& p) override { p.io(txt); txt[99] = 0; p.io(sda); p.io(scl); if (p.loading) { sda = pinOk(sda) ? sda : 2; scl = pinOk(scl) && scl != sda ? scl : 1; } }
  // ---- which GPIOs the PN532 is on (I2C)
  static constexpr int NPINS = 8;
  static constexpr uint8_t PINS[NPINS] = {2, 1, 3, 4, 5, 6, 13, 15};
  static const char* pinWhere(int g) {
    switch (g) { case 1: case 2: return "GROVE"; case 3: return "EXT 1"; case 4: return "EXT 3"; case 6: return "EXT 5"; case 5: return "EXT 13"; case 13: return "EXT 12"; case 15: return "EXT 14"; }
    return "?";
  }
  static bool pinOk(int g) { for (int i = 0; i < NPINS; i++) if (PINS[i] == g) return true; return false; }
  int sda = 2, scl = 1, pinSel = 0;
  bool pinMenu = false;
  int nextPin(int g, int dir, int avoid) {
    int i = 0; while (i < NPINS && PINS[i] != g) i++;
    for (int k = 0; k < NPINS; k++) { i = (i + NPINS + dir) % NPINS; if (PINS[i] != avoid) return PINS[i]; }
    return g;
  }
  // tries every pair of pins; the PN532 answers at 0x24
  bool autoFind() {
    for (int i = 0; i < NPINS; i++)
      for (int j = 0; j < NPINS; j++) {
        if (i == j) continue;
        if (PN532::there(PINS[i], PINS[j])) {
          uint8_t v[4];
          if (pn.begin(v, PINS[i], PINS[j])) { sda = PINS[i]; scl = PINS[j]; memcpy(ver, v, 4); stateDirty = true; return true; }
        }
        M5.Ex_I2C.release();
      }
    return false;
  }
  bool wantsAllKeys() override { return mode == WRITE; }
  void enter() override {
    help = false;
    if (!mem) mem = (uint8_t*)malloc(MEM);
    connect();
  }
  void leave() override { pn.end(); free(mem); mem = nullptr; if (mode != NOMOD) mode = SCAN; }
  void connect() {
    mode = pn.begin(ver, sda, scl) ? SCAN : NOMOD;
    lastPoll = millis();
  }
  bool classic() const { return kind == K_CLASSIC; }
  int sectors() const { return std::min(16, pages / 4); }
  void uidStr(char* b, int n) const { int k = 0; for (int i = 0; i < ulen && k + 3 < n; i++) k += snprintf(b + k, n - k, i ? ":%02X" : "%02X", uid[i]); if (!ulen) b[0] = 0; }
  const char* kindName() const {
    if (kind == K_NTAG) {
      switch (pages) { case 45: return "NTAG213"; case 135: return "NTAG215"; case 231: return "NTAG216"; case 16: return "ULTRALIGHT"; case 48: return "ULTRALIGHT C"; default: return "NTAG / ULTRALIGHT"; }
    }
    if (kind == K_CLASSIC) return sak == 0x18 ? "MIFARE CLASSIC 4K" : sak == 0x09 ? "MIFARE MINI" : "MIFARE CLASSIC 1K";
    if (kind == K_ISODEP) return "ISO-DEP (DESFIRE/BANK/PHONE)";
    return "ISO 14443A TAG";
  }

  // ---- identify a tag that just showed up
  void identify() {
    memset(ok, 0, sizeof(ok)); memset(ndef, 0, sizeof(ndef)); pages = 0; scroll = 0;
    if (mem) memset(mem, 0, MEM);
    if ((sak & 0x7F) == 0x00 && (atqa & 0xFF) == 0x44) {
      kind = K_NTAG;
      uint8_t r[16] = {};
      const uint8_t rd3[] = {0x30, 3};
      pages = 16;
      if (pn.exchange(rd3, 2, r, 16) == 16 && r[0] == 0xE1) {  // capability container: data size / 8
        int sz = r[2];
        pages = sz == 0x12 ? 45 : sz == 0x3E ? 135 : sz == 0x6D ? 231 : sz == 0x06 ? 16 : 4 + sz * 2;
        pages = std::min(MEM / 4, pages);
      }
      readNtag(std::min(pages, 40));  // the start (where the NDEF message lives), more on OK
    } else if (sak == 0x08 || sak == 0x18 || sak == 0x09 || sak == 0x88) {
      kind = K_CLASSIC; pages = sak == 0x09 ? 20 : 64;
    } else if (sak & 0x20) kind = K_ISODEP;
    else kind = K_OTHER;
    char u[32]; uidStr(u, sizeof(u));
    if (strcmp(hist[0], u)) { for (int i = 4; i > 0; i--) strcpy(hist[i], hist[i - 1]); strlcpy(hist[0], u, sizeof(hist[0])); }
    Trophy::unlock("TAG READER");
  }
  bool readNtag(int upto) {
    if (!mem) return false;
    for (int p = 0; p < upto; p += 4) {
      if (ok[p / 4 < 64 ? p / 4 : 63] & 2) continue;
      uint8_t c[2] = {0x30, (uint8_t)p}, r[16];
      if (pn.exchange(c, 2, r, 16) != 16) return false;
      memcpy(mem + p * 4, r, std::min(16, MEM - p * 4));
      ok[p / 4] |= 2;
    }
    parseNdef();
    return true;
  }
  // NDEF: TLV 0x03 at page 4, then records (URI 'U' and text 'T' shown as text)
  void parseNdef() {
    memset(ndef, 0, sizeof(ndef));
    int i = 16, end = std::min(MEM, pages * 4), len = 0;
    while (i < end) {
      uint8_t t = mem[i++];
      if (t == 0x00) continue;
      if (t == 0xFE) return;
      if (i >= end) return;
      len = mem[i++];
      if (len == 0xFF) { if (i + 2 > end) return; len = (mem[i] << 8) | mem[i + 1]; i += 2; }
      if (t == 0x03) break;
      i += len;
    }
    if (i >= end) return;
    int stop = std::min(end, i + len), r = 0;
    while (i < stop && r < 3) {
      uint8_t h = mem[i++];
      if (i + 2 > stop) return;
      uint8_t tl = mem[i++];
      uint32_t pl;
      if (h & 0x10) pl = mem[i++];
      else { if (i + 4 > stop) return; pl = ((uint32_t)mem[i] << 24) | (mem[i + 1] << 16) | (mem[i + 2] << 8) | mem[i + 3]; i += 4; }
      uint8_t il = (h & 0x08) ? mem[i++] : 0;
      const uint8_t* type = mem + i; i += tl + il;
      const uint8_t* pay = mem + i; i += pl;
      if (i > stop) pl = std::max(0, stop - (int)(pay - mem));
      char* o = ndef[r++];
      int tnf = h & 7;
      if (tnf == 1 && tl == 1 && type[0] == 'U' && pl) {
        snprintf(o, 44, "LINK %s", pay[0] < 7 ? URI_PREFIX[pay[0]] : "");
        int k = strlen(o);
        for (uint32_t j = 1; j < pl && k < 43; j++) o[k++] = pay[j] >= 32 && pay[j] < 127 ? pay[j] : '?';
        o[k] = 0;
      } else if (tnf == 1 && tl == 1 && type[0] == 'T' && pl) {
        int skip = 1 + (pay[0] & 0x3F);
        strcpy(o, "TEXT ");
        int k = 5;
        for (uint32_t j = skip; j < pl && k < 43; j++) o[k++] = pay[j] >= 32 && pay[j] < 127 ? pay[j] : '?';
        o[k] = 0;
      } else {
        int k = snprintf(o, 44, "%s ", tnf == 2 ? "MIME" : tnf == 4 ? "EXT" : "RECORD");
        for (int j = 0; j < tl && k < 43; j++) o[k++] = type[j] >= 32 && type[j] < 127 ? type[j] : '?';
        o[k] = 0;
      }
      if (h & 0x40) return;  // ME: the last record
    }
  }
  // ---- reading everything: one step per frame so the screen stays alive
  void startRead() {
    if (!present) { toast("HOLD THE TAG ON THE READER", 1000); return; }
    if (kind != K_NTAG && kind != K_CLASSIC) { toast("THIS TAG HAS NO READABLE MEMORY", 1200); return; }
    mode = READING; job = 0; jobN = classic() ? sectors() * NKEYS : (pages + 3) / 4;
    if (classic()) memset(ok, 0, sizeof(ok));
  }
  void stepRead() {
    if (kind == K_NTAG) {
      if (job * 4 >= pages) return finishRead();
      uint8_t c[2] = {0x30, (uint8_t)(job * 4)}, r[16];
      if (pn.exchange(c, 2, r, 16) != 16) { failRead(); return; }
      memcpy(mem + job * 16, r, std::min(16, MEM - job * 16));
      ok[job] |= 2;
      job++;
      if (job * 4 >= pages) finishRead();
      return;
    }
    // Classic: job = sector * NKEYS + key; try key A, on success read the sector's 4 blocks
    int s = job / NKEYS, k = job % NKEYS;
    if (s >= sectors()) return finishRead();
    uint8_t c[12] = {0x60, (uint8_t)(s * 4)};
    memcpy(c + 2, KEYS[k], 6); memcpy(c + 8, uid + (ulen > 4 ? ulen - 4 : 0), 4);
    uint8_t r[16];
    bool good = pn.exchange(c, 12, r, 0) >= 0;
    if (good) {
      for (int b = 0; b < 4; b++) {
        uint8_t q[2] = {0x30, (uint8_t)(s * 4 + b)};
        if (pn.exchange(q, 2, r, 16) == 16) memcpy(mem + (s * 4 + b) * 16, r, 16); else good = false;
      }
      if (good) memcpy(mem + (s * 4 + 3) * 16, KEYS[k], 6);  // the tag hides key A: show the one that worked
      ok[s] = k + 1;
      job = (s + 1) * NKEYS;
    } else {
      job++;
    }
    if (!good) { uint8_t sk; uint16_t aq; uint8_t u[10], ul; pn.list(sk, aq, u, ul); }  // a failed login drops the tag: select it again
    if (job >= jobN) finishRead();
  }
  void finishRead() {
    mode = DUMP; scroll = 0;
    if (kind == K_NTAG) parseNdef();
    int good = 0;
    if (classic()) for (int s = 0; s < sectors(); s++) good += ok[s] ? 1 : 0;
    if (classic()) snprintf(msg, sizeof(msg), "%d / %d SECTORS READ", good, sectors());
    else snprintf(msg, sizeof(msg), "%d PAGES READ", pages);
    Audio::blip(1320, 80, Audio::W_SQUARE, 0.25f);
  }
  void failRead() { mode = CARD; toast("TAG MOVED - TRY AGAIN", 1200); Audio::blip(200, 150, Audio::W_SAW, 0.3f); }

  // ---- write a link or text to an NTAG (from page 4, the NDEF area)
  bool writeNdef() {
    if (!present || kind != K_NTAG) { toast("PUT AN NTAG ON THE READER", 1200); return false; }
    uint8_t cc[16];
    const uint8_t rd3[] = {0x30, 3};
    if (pn.exchange(rd3, 2, cc, 16) != 16 || cc[0] != 0xE1) { toast("NOT NDEF FORMATTED", 1200); return false; }
    if ((cc[3] & 0xF0)) { toast("TAG IS WRITE PROTECTED", 1200); return false; }
    int capacity = cc[2] * 8;
    uint8_t rec[120]; int n = 0;
    int pre = 0, best = 0;
    for (int i = 1; i < 7; i++) { int l = strlen(URI_PREFIX[i]); if (!strncasecmp(txt, URI_PREFIX[i], l) && l > best) { best = l; pre = i; } }
    int tl = strlen(txt);
    if (pre) {
      int pl = 1 + tl - best;
      rec[n++] = 0xD1; rec[n++] = 1; rec[n++] = pl; rec[n++] = 'U'; rec[n++] = pre;
      memcpy(rec + n, txt + best, tl - best); n += tl - best;
    } else {
      rec[n++] = 0xD1; rec[n++] = 1; rec[n++] = 3 + tl; rec[n++] = 'T'; rec[n++] = 2; rec[n++] = 'e'; rec[n++] = 'n';
      memcpy(rec + n, txt, tl); n += tl;
    }
    uint8_t out[128]; int m = 0;
    out[m++] = 0x03; out[m++] = n; memcpy(out + m, rec, n); m += n; out[m++] = 0xFE;
    if (m > capacity) { toast("TOO LONG FOR THIS TAG", 1200); return false; }
    while (m % 4) out[m++] = 0;
    for (int p = 0; p < m / 4; p++) {
      uint8_t c[6] = {0xA2, (uint8_t)(4 + p)};
      memcpy(c + 2, out + p * 4, 4);
      uint8_t r[4];
      if (pn.exchange(c, 6, r, 0) < 0) { toast("WRITE FAILED - HOLD IT STILL", 1400); return false; }
    }
    memset(ok, 0, sizeof(ok));
    readNtag(std::min(pages, 40));
    Audio::blip(1568, 120, Audio::W_SQUARE, 0.25f);
    toast("WRITTEN!", 1000);
    return true;
  }

  // ---- save the dump to /nfc/<UID>.txt
  void save() {
    if (!sdOK) { toast("NO SD CARD", 1000); return; }
    ensureDir("/nfc");
    char u[32], path[48]; uidStr(u, sizeof(u));
    String s(u); s.replace(":", "");
    snprintf(path, sizeof(path), "/nfc/%s.txt", s.c_str());
    File f = SD.open(path, FILE_WRITE);
    if (!f) { toast("CAN'T WRITE", 1000); return; }
    f.printf("WAVE OS NFC dump\nType: %s\nUID: %s\nATQA: %04X  SAK: %02X\n", kindName(), u, atqa, sak);
    for (auto& r : ndef) if (r[0]) f.printf("NDEF: %s\n", r);
    if (kind == K_NTAG) {
      for (int p = 0; p < pages && p * 4 < MEM; p++) f.printf("page %3d: %02X %02X %02X %02X\n", p, mem[p * 4], mem[p * 4 + 1], mem[p * 4 + 2], mem[p * 4 + 3]);
    } else if (classic()) {
      for (int b = 0; b < sectors() * 4; b++) {
        if (b % 4 == 0) f.printf("sector %d: %s\n", b / 4, ok[b / 4] ? "read" : "locked (unknown key)");
        if (!ok[b / 4]) continue;
        f.printf("block %2d:", b);
        for (int i = 0; i < 16; i++) f.printf(" %02X", mem[b * 16 + i]);
        f.print("\n");
      }
    }
    f.close();
    char t[40]; snprintf(t, sizeof(t), "SAVED %s", path);
    toast(t, 1400);
  }

  // ---- input
  bool key(const KeyEv& e) override {
    if (help) { help = false; return true; }
    if (mode == WRITE) {
      if (e.code == K_ESC) { mode = CARD; return true; }
      int n = strlen(txt);
      if (e.code == K_BACK) { if (e.fn) txt[0] = 0; else if (n) txt[n - 1] = 0; return true; }
      if (e.code == K_ENTER) { if (txt[0] && writeNdef()) mode = CARD; stateDirty = true; return true; }
      if (e.code == K_CHAR && !e.fn && e.ch >= 32 && e.ch < 127 && n < 98) { txt[n] = e.ch; txt[n + 1] = 0; }
      return true;
    }
    if (pinMenu) {
      KeyCode k = e.nav();
      if (e.code == K_ESC || e.is('p')) { pinMenu = false; return true; }
      if (k == K_UP || k == K_DOWN) { pinSel = (pinSel + (k == K_DOWN ? 1 : 2)) % 3; return true; }
      if ((k == K_LEFT || k == K_RIGHT) && pinSel < 2) {
        int dir = k == K_RIGHT ? 1 : -1;
        if (pinSel == 0) sda = nextPin(sda, dir, scl); else scl = nextPin(scl, dir, sda);
        stateDirty = true; return true;
      }
      if (e.code == K_ENTER || e.is('a')) {
        if (pinSel == 2 || e.is('a')) {
                    if (autoFind()) { pinMenu = false; mode = SCAN; char b[40]; snprintf(b, sizeof(b), "FOUND: SDA G%d  SCL G%d", sda, scl); toast(b, 1600); }
          else toast("NO PN532 ON ANY PIN", 1400);
        } else { pn.end(); connect(); pinMenu = false; toast(mode == SCAN ? "PN532 FOUND" : "NO PN532 ON THESE PINS", 1000); }
        return true;
      }
      return true;
    }
    if (e.code == K_CHAR && e.ch == '?') { help = true; return true; }
    if (e.is('p') && mode != WRITE && mode != READING) { pinMenu = true; pinSel = 0; return true; }
    if (mode == NOMOD && e.is('a')) { pinMenu = true; pinSel = 2; return key(e); }
    if (mode == NOMOD) { if (e.code == K_ENTER || e.is('r')) { connect(); if (mode == NOMOD) toast("NO PN532 FOUND", 800); return true; } return false; }
    if (mode == READING) { if (e.code == K_ESC) { mode = CARD; return true; } return true; }
    KeyCode k = e.nav();
    if (mode == DUMP) {
      int rows = classic() ? sectors() * 4 : pages;
      if (k == K_UP) { scroll = std::max(0, scroll - 1); return true; }
      if (k == K_DOWN) { scroll = std::min(std::max(0, rows - 8), scroll + 1); return true; }
      if (k == K_LEFT) { scroll = std::max(0, scroll - 8); return true; }
      if (k == K_RIGHT) { scroll = std::min(std::max(0, rows - 8), scroll + 8); return true; }
      if (e.code == K_ESC) { mode = CARD; return true; }
      if (e.is('s')) { save(); return true; }
      return true;
    }
    if (mode == CARD) {
      if (e.code == K_ESC) { mode = SCAN; return true; }
      if (e.code == K_ENTER || e.is('r')) { startRead(); return true; }
      if (e.is('d') && (kind == K_NTAG || kind == K_CLASSIC)) { mode = DUMP; return true; }
      if (e.is('s')) { save(); return true; }
      if (e.is('w')) { if (kind == K_NTAG) mode = WRITE; else toast("WRITING NEEDS AN NTAG", 1000); return true; }
      return false;
    }
    return false;
  }
  // ---- frame
  void tick() override {
    if (pinMenu) return;
    if (mode == NOMOD) { if (millis() - lastPoll > 2500) connect(); return; }
    if (mode == READING) { stepRead(); return; }
    if (mode == WRITE || mode == DUMP) return;
    if (millis() - lastPoll < (mode == SCAN ? 200u : 500u)) return;
    lastPoll = millis();
    uint8_t s, u[10], ul; uint16_t aq;
    if (pn.list(s, aq, u, ul)) {
      misses = 0;
      bool same = present && ul == ulen && !memcmp(u, uid, ul);
      present = true;
      if (!same || mode == SCAN) {
        sak = s; atqa = aq; ulen = ul; memcpy(uid, u, ul);
        identify();
        mode = CARD; found = millis();
        Audio::blip(1760, 60, Audio::W_SQUARE, 0.25f);
      }
    } else if (++misses >= 2) {
      present = false;
      uint8_t v[4];  // still there? (the module can be unplugged)
      if (misses > 6) { uint8_t c = 0x02; if (pn.cmd(&c, 1, v, 4) != 4) { mode = NOMOD; pn.end(); } misses = 2; }
    }
  }
  void drawPins();
  void draw() override {
    background();
    statusBar("NFC", T.cyan);
    if (mode == NOMOD) {
      textC(120, 15, "NO PN532 FOUND", T.red, 1, false);
      panel(6, 26, 104, 76, T.edge, T.bg1);
      text(12, 30, "WIRING (I2C)", T.cyan, 1, false);
      char l1[24], l2[24];
      snprintf(l1, sizeof(l1), "G%-2d SDA %s", sda, pinWhere(sda));
      snprintf(l2, sizeof(l2), "G%-2d SCL %s", scl, pinWhere(scl));
      const char* L[] = {l1, l2, "5V  VCC", "GND GND"};
      const uint16_t C[] = {T.white, T.yel, T.red, T.grey};
      for (int i = 0; i < 4; i++) { cv.fillRect(12, 44 + i * 12, 6, 6, C[i]); text(22, 44 + i * 12, L[i], T.white, 1, false); }
      bool grove = (sda == 2 && scl == 1);
      text(116, 30, grove ? "ON THE GROVE PORT." : "ON THE EXT HEADER.", T.white, 1, false);
      text(116, 44, "MODULE SWITCHES:", T.grey, 1, false);
      text(116, 54, "I2C = 1 ON, 2 OFF", T.grey, 1, false);
      text(116, 70, "P  CHOOSE PINS", T.white, 1, false);
      text(116, 80, "A  FIND IT ON ANY", T.white, 1, false);
      text(116, 90, "   PIN (AUTO)", T.white, 1, false);
      text(12, 108, "CHECKING AGAIN...", T.dim, 1, false);
      hintBar({{"OK", "RETRY"}, {"P", "PINS"}, {"A", "AUTO FIND"}, {"ESC", "BACK"}});
    } else if (mode == SCAN) {
      char b[48]; snprintf(b, sizeof(b), "PN532 V%d.%d  SDA G%d SCL G%d", ver[1], ver[2], sda, scl);
      text(6, 15, b, T.green, 1, false);
      // radar waves
      float ph = (millis() % 1500) / 1500.f;
      for (int i = 0; i < 3; i++) {
        float r = 8 + fmodf(ph + i / 3.f, 1.f) * 34;
        cv.drawCircle(56, 72, (int)r, lerpc(T.cyan, T.bg0, r / 42));
      }
      cv.fillRoundRect(46, 62, 20, 20, 3, T.cyan);
      textC(56, 106, "HOLD A TAG", T.white, 1, false);
      textC(56, 114, "ON THE READER", T.grey, 1, false);
      panel(118, 26, 116, 94, T.edge, T.bg1);
      text(124, 30, "LAST TAGS", T.dim, 1, false);
      for (int i = 0; i < 5; i++) if (hist[i][0]) text(124, 44 + i * 14, hist[i], i ? T.grey : T.white, 1, false);
      if (!hist[0][0]) text(124, 44, "NONE YET", T.grey, 1, false);
      hintBar({{"P", "PINS"}, {"?", "HELP"}, {"ESC", "BACK"}});
    } else if (mode == CARD || mode == READING) {
      char u[32]; uidStr(u, sizeof(u));
      text(6, 15, kindName(), T.cyan, 1, false);
      text(234 - textW(present ? "ON READER" : "REMOVED"), 15, present ? "ON READER" : "REMOVED", present ? T.green : T.dim, 1, false);
      textC(120, 28, u, T.white, ulen > 4 ? 1 : 2);
      char b[48]; snprintf(b, sizeof(b), "ATQA %04X  SAK %02X  UID %d BYTES", atqa, sak, ulen);
      textC(120, ulen > 4 ? 40 : 46, b, T.grey, 1, false);
      panel(4, 58, 232, 64, T.edge, T.bg1);
      if (mode == READING) {
        textC(120, 70, classic() ? "TRYING DEFAULT KEYS..." : "READING PAGES...", T.white, 1, false);
        float p = jobN ? (float)job / jobN : 0;
        cv.drawRect(20, 86, 200, 10, T.edge);
        cv.fillRect(22, 88, (int)(196 * std::min(1.f, p)), 6, T.cyan);
        textC(120, 104, "HOLD THE TAG STILL", T.dim, 1, false);
      } else if (kind == K_NTAG) {
        bool any = false;
        for (int i = 0; i < 3; i++) if (ndef[i][0]) { any = true; text(10, 64 + i * 12, ndef[i], i ? T.grey : T.white, 1, false); }
        if (!any) text(10, 64, "NO NDEF MESSAGE (EMPTY TAG)", T.grey, 1, false);
        snprintf(b, sizeof(b), "%d PAGES, %d BYTES", pages, pages * 4);
        text(10, 108, b, T.dim, 1, false);
      } else if (classic()) {
        text(10, 64, "16 SECTORS OF 4 BLOCKS.", T.white, 1, false);
        text(10, 76, "OK READS THE SECTORS THAT", T.grey, 1, false);
        text(10, 88, "USE WELL-KNOWN DEFAULT KEYS.", T.grey, 1, false);
      } else {
        text(10, 64, "A SMART CARD / PHONE (ISO-DEP).", T.white, 1, false);
        text(10, 76, "ONLY THE UID IS SHOWN - ITS DATA", T.grey, 1, false);
        text(10, 88, "IS PROTECTED. (PHONES CHANGE", T.grey, 1, false);
        text(10, 100, "THEIR UID EVERY TIME.)", T.grey, 1, false);
      }
      if (mode == CARD) {
        if (kind == K_NTAG) hintBar({{"OK", "READ ALL"}, {"W", "WRITE"}, {"S", "SAVE"}, {"ESC", "SCAN"}});
        else if (classic()) hintBar({{"OK", "READ"}, {"S", "SAVE"}, {"ESC", "SCAN"}});
        else hintBar({{"S", "SAVE"}, {"ESC", "SCAN"}});
      } else hintBar({{"ESC", "STOP"}});
    } else if (mode == DUMP) {
      text(6, 15, msg, T.cyan, 1, false);
      int rows = classic() ? sectors() * 4 : pages;
      for (int r = 0; r < 9 && scroll + r < rows; r++) {
        int i = scroll + r, y = 26 + r * 11;
        char b[64];
        if (classic()) {
          bool rd = ok[i / 4];
          bool trailer = i % 4 == 3;
          snprintf(b, sizeof(b), "%02d", i);
          text(2, y, b, i % 4 == 0 ? T.cyan : T.dim, 1, false);
          if (!rd) { text(18, y, "-- LOCKED --", T.red, 1, false); continue; }
          int k = 0;
          for (int j = 0; j < 16; j++) k += snprintf(b + k, sizeof(b) - k, "%02X", mem[i * 16 + j]);
          // 32 hex digits do not fit at full size: show them in two tones (key A / access / key B for trailers)
          for (int j = 0; j < 32; j++) {
            char ch[2] = {b[j], 0};
            uint16_t c = trailer ? (j < 12 ? T.yel : j < 20 ? T.pink : T.yel) : (j / 2) % 2 ? T.white : T.grey;
            text(18 + j * 6 + (j / 8) * 2, y, ch, c, 1, false);
          }
        } else {
          snprintf(b, sizeof(b), "%03d", i);
          text(2, y, b, i < 4 ? T.cyan : T.dim, 1, false);
          char h[16], a[6];
          for (int j = 0; j < 4; j++) { uint8_t v = i * 4 + j < MEM ? mem[i * 4 + j] : 0; snprintf(h + j * 3, 4, "%02X ", v); a[j] = v >= 32 && v < 127 ? v : '.'; }
          a[4] = 0;
          text(26, y, h, T.white, 1, false);
          text(104, y, a, T.grey, 1, false);
          if (i == 3) text(140, y, "CAPABILITY", T.dim, 1, false);
          else if (i < 3) text(140, y, "UID / LOCK", T.dim, 1, false);
        }
      }
      hintBar({{"^v", "SCROLL"}, {"S", "SAVE"}, {"ESC", "BACK"}});
    } else if (mode == WRITE) {
      text(6, 15, "WRITE TO THE NTAG", T.cyan, 1, false);
      panel(4, 28, 232, 40, T.cyan, T.bg1);
      int n = strlen(txt);
      const char* show = n > 37 ? txt + n - 37 : txt;
      text(8, 34, show, T.white, 1, false);
      if ((millis() / 400) % 2) cv.fillRect(8 + textW(show) + 2, 34, 5, 8, T.cyan);
      bool link = false;
      for (int i = 1; i < 7; i++) if (!strncasecmp(txt, URI_PREFIX[i], strlen(URI_PREFIX[i]))) link = true;
      text(8, 52, link ? "A LINK: PHONES OPEN IT" : "TEXT: PHONES SHOW IT", T.grey, 1, false);
      text(8, 80, "HTTPS:// TEL: MAILTO: = A LINK", T.dim, 1, false);
      text(8, 92, "KEEP THE TAG ON THE READER", T.dim, 1, false);
      hintBar({{"OK", "WRITE"}, {"FN+DEL", "CLEAR"}, {"ESC", "CANCEL"}});
    }
    if (pinMenu) drawPins();
    if (help) helpOverlay("NFC (PN532)", {"PN532 ON ANY 2 GPIOS (I2C), P = PINS", "HOLD A TAG: UID + TYPE SHOW UP",
                                         "OK  READ ALL (NTAG PAGES / CLASSIC", "    SECTORS WITH DEFAULT KEYS)",
                                         "W  WRITE A LINK / TEXT TO AN NTAG", "S  SAVE THE DUMP TO /nfc", "13.56 MHZ TAGS ONLY (NOT 125 KHZ)"});
  }
};
void NfcApp::drawPins() {
  panel(20, 18, 200, 104, T.cyan, T.bg1);
  text(28, 23, "PN532 PINS (I2C)", T.cyan, 1, false);
  const char* lab[3] = {"SDA", "SCL", ""};
  for (int i = 0; i < 3; i++) {
    int y = 40 + i * 18;
    bool on = i == pinSel;
    if (on) cv.fillRect(24, y - 3, 192, 15, lerpc(T.bg1, T.cyan, 0.3f));
    if (i < 2) {
      int g = i == 0 ? sda : scl;
      char b[32]; snprintf(b, sizeof(b), "< G%d >", g);
      text(30, y, lab[i], T.white, 1, false);
      text(70, y, b, on ? T.yel : T.white, 1, false);
      text(130, y, pinWhere(g), T.grey, 1, false);
    } else text(30, y, "AUTO FIND (TRIES ALL PINS)", on ? T.yel : T.white, 1, false);
  }
  text(30, 98, "GROVE: G2 SDA, G1 SCL", T.dim, 1, false);
  text(30, 108, "EXT: G3 G4 G5 G6 G13 G15", T.dim, 1, false);
  hintBar({{"^v", "PICK"}, {"<>", "PIN"}, {"OK", "CONNECT"}, {"ESC", "CLOSE"}});
}
App* appNfc = new NfcApp();

// USB serial "NFCDIAG": what is on the pins? (levels with a pull-down, I2C devices, a PN532 in UART mode)
void nfcDiag() {
#ifdef SIM_BUILD
  Serial.println("[nfc] diag done (not in the simulator)");
#else
  static const uint8_t P[] = {2, 1, 3, 4, 5, 6, 13, 15};
  pn.end();
  Serial.print("[nfc] levels with pull-down (1 = something pulls it up):");
  for (uint8_t g : P) { pinMode(g, INPUT_PULLDOWN); delay(2); Serial.printf(" G%d=%d", g, digitalRead(g)); }
  Serial.println();
  Serial.printf("[nfc] ports: In_I2C=%d Ex_I2C=%d (sda %d scl %d)\n", (int)M5.In_I2C.getPort(), (int)M5.Ex_I2C.getPort(), (int)M5.Ex_I2C.getSDA(), (int)M5.Ex_I2C.getSCL());
  // bit-banged probe (no driver involved): start, address + W, read the ACK bit, stop
  auto probe = [](int sda, int scl, uint8_t addr) {
    auto H = [](int p) { pinMode(p, INPUT_PULLUP); };
    auto L = [](int p) { pinMode(p, OUTPUT); digitalWrite(p, LOW); };
    H(sda); H(scl); delayMicroseconds(20);
    if (!digitalRead(sda) || !digitalRead(scl)) return -1;  // bus stuck low
    L(sda); delayMicroseconds(10); L(scl); delayMicroseconds(10);
    uint8_t b = addr << 1;
    for (int i = 7; i >= 0; i--) { if (b >> i & 1) H(sda); else L(sda); delayMicroseconds(10); H(scl); uint32_t t = micros(); while (!digitalRead(scl) && micros() - t < 2000) {} delayMicroseconds(10); L(scl); }
    H(sda); delayMicroseconds(10); H(scl); { uint32_t t = micros(); while (!digitalRead(scl) && micros() - t < 2000) {} }
    delayMicroseconds(5);
    int ack = !digitalRead(sda);
    L(scl); delayMicroseconds(10); L(sda); delayMicroseconds(10); H(scl); delayMicroseconds(10); H(sda); delayMicroseconds(20);
    return ack;
  };
  for (uint8_t sda : P)
    for (uint8_t scl : P) {
      if (sda == scl) continue;
      String hits; int stuck = 0;
      for (int a = 8; a < 0x78; a++) { int r = probe(sda, scl, a); if (r < 0) { stuck = 1; break; } if (r) hits += String(" 0x") + String(a, HEX); }
      if (stuck) Serial.printf("[nfc] soft sda=G%d scl=G%d: a line is held low\n", sda, scl);
      else if (hits.length()) Serial.printf("[nfc] soft sda=G%d scl=G%d:%s\n", sda, scl, hits.c_str());
    }
  for (uint8_t sda : P)
    for (uint8_t scl : P) {
      if (sda == scl) continue;
      int port = M5.Ex_I2C.getPort(); if (port < 0) port = 0;
      if (!M5.Ex_I2C.begin((i2c_port_t)port, sda, scl)) { Serial.printf("[nfc] begin failed sda=%d scl=%d\n", sda, scl); continue; }
      String hits;
      for (int a = 8; a < 0x78; a++) if (M5.Ex_I2C.scanID(a, 100000)) hits += String(" 0x") + String(a, HEX);
      if (hits.length()) Serial.printf("[nfc] I2C sda=G%d scl=G%d:%s\n", sda, scl, hits.c_str());
      M5.Ex_I2C.release();
    }
  // UART (HSU) mode: wake-up + GetFirmwareVersion, look for the ACK
  static const uint8_t wake[] = {0x55, 0x55, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
  static const uint8_t fw[] = {0, 0, 0xFF, 0x02, 0xFE, 0xD4, 0x02, 0x2A, 0};
  for (uint8_t rx : P)
    for (uint8_t tx : P) {
      if (rx == tx) continue;
      Serial1.begin(115200, SERIAL_8N1, rx, tx);
      delay(5);
      while (Serial1.available()) Serial1.read();
      Serial1.write(wake, sizeof(wake)); Serial1.write(fw, sizeof(fw)); Serial1.flush();
      uint32_t t = millis(); uint8_t b[24]; int n = 0;
      while (millis() - t < 60 && n < 24) if (Serial1.available()) b[n++] = Serial1.read();
      Serial1.end();
      if (n) {
        Serial.printf("[nfc] UART rx=G%d tx=G%d got %d bytes:", rx, tx, n);
        for (int i = 0; i < n; i++) Serial.printf(" %02X", b[i]);
        Serial.println();
      }
    }
  for (uint8_t g : P) pinMode(g, INPUT);
  Serial.println("[nfc] diag done");
#endif
}
