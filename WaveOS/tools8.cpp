// WAVE OS - ELEMENTS: the periodic table (TOOLS)
// 18 x 7 grid + the lanthanide / actinide rows, coloured by category, electronegativity, state or block.
// Arrows move, typing a symbol (F, E -> Fe) or a number (26) jumps, OK opens the element card.
// Electron configurations are computed (filling order + the known exceptions), not typed in.
#include "common.h"
#include <algorithm>

namespace {

enum Cat : uint8_t { C_ALK, C_ALKE, C_TRANS, C_POST, C_MLOID, C_NONM, C_NOBLE, C_LANTH, C_ACT, C_UNK, C_N };
const char* const CAT_SHORT[C_N] = {"ALKALI METAL", "ALK. EARTH", "TRANSITION", "POST-TRANS.", "METALLOID",
                                    "NONMETAL", "NOBLE GAS", "LANTHANIDE", "ACTINIDE", "UNKNOWN"};
const char* const CAT_LONG[C_N] = {"ALKALI METAL", "ALKALINE EARTH METAL", "TRANSITION METAL", "POST-TRANSITION METAL",
                                   "METALLOID", "REACTIVE NONMETAL", "NOBLE GAS", "LANTHANIDE", "ACTINIDE", "UNKNOWN PROPERTIES"};
const uint16_t CAT_COL[C_N] = {RGB(255, 102, 102), RGB(255, 168, 80), RGB(235, 205, 95), RGB(130, 205, 140), RGB(80, 205, 180),
                               RGB(90, 170, 255), RGB(185, 125, 255), RGB(255, 130, 200), RGB(235, 105, 150), RGB(140, 140, 155)};

struct El { const char* s; const char* n; const char* m; uint8_t cat; uint16_t en; };  // en = Pauling x100, 0 = none
const El E[118] = {
  {"H", "HYDROGEN", "1.008", C_NONM, 220},        {"He", "HELIUM", "4.0026", C_NOBLE, 0},
  {"Li", "LITHIUM", "6.94", C_ALK, 98},           {"Be", "BERYLLIUM", "9.0122", C_ALKE, 157},
  {"B", "BORON", "10.81", C_MLOID, 204},          {"C", "CARBON", "12.011", C_NONM, 255},
  {"N", "NITROGEN", "14.007", C_NONM, 304},       {"O", "OXYGEN", "15.999", C_NONM, 344},
  {"F", "FLUORINE", "18.998", C_NONM, 398},       {"Ne", "NEON", "20.180", C_NOBLE, 0},
  {"Na", "SODIUM", "22.990", C_ALK, 93},          {"Mg", "MAGNESIUM", "24.305", C_ALKE, 131},
  {"Al", "ALUMINIUM", "26.982", C_POST, 161},     {"Si", "SILICON", "28.085", C_MLOID, 190},
  {"P", "PHOSPHORUS", "30.974", C_NONM, 219},     {"S", "SULFUR", "32.06", C_NONM, 258},
  {"Cl", "CHLORINE", "35.45", C_NONM, 316},       {"Ar", "ARGON", "39.95", C_NOBLE, 0},
  {"K", "POTASSIUM", "39.098", C_ALK, 82},        {"Ca", "CALCIUM", "40.078", C_ALKE, 100},
  {"Sc", "SCANDIUM", "44.956", C_TRANS, 136},     {"Ti", "TITANIUM", "47.867", C_TRANS, 154},
  {"V", "VANADIUM", "50.942", C_TRANS, 163},      {"Cr", "CHROMIUM", "51.996", C_TRANS, 166},
  {"Mn", "MANGANESE", "54.938", C_TRANS, 155},    {"Fe", "IRON", "55.845", C_TRANS, 183},
  {"Co", "COBALT", "58.933", C_TRANS, 188},       {"Ni", "NICKEL", "58.693", C_TRANS, 191},
  {"Cu", "COPPER", "63.546", C_TRANS, 190},       {"Zn", "ZINC", "65.38", C_TRANS, 165},
  {"Ga", "GALLIUM", "69.723", C_POST, 181},       {"Ge", "GERMANIUM", "72.630", C_MLOID, 201},
  {"As", "ARSENIC", "74.922", C_MLOID, 218},      {"Se", "SELENIUM", "78.971", C_NONM, 255},
  {"Br", "BROMINE", "79.904", C_NONM, 296},       {"Kr", "KRYPTON", "83.798", C_NOBLE, 300},
  {"Rb", "RUBIDIUM", "85.468", C_ALK, 82},        {"Sr", "STRONTIUM", "87.62", C_ALKE, 95},
  {"Y", "YTTRIUM", "88.906", C_TRANS, 122},       {"Zr", "ZIRCONIUM", "91.224", C_TRANS, 133},
  {"Nb", "NIOBIUM", "92.906", C_TRANS, 160},      {"Mo", "MOLYBDENUM", "95.95", C_TRANS, 216},
  {"Tc", "TECHNETIUM", "[98]", C_TRANS, 190},     {"Ru", "RUTHENIUM", "101.07", C_TRANS, 220},
  {"Rh", "RHODIUM", "102.91", C_TRANS, 228},      {"Pd", "PALLADIUM", "106.42", C_TRANS, 220},
  {"Ag", "SILVER", "107.87", C_TRANS, 193},       {"Cd", "CADMIUM", "112.41", C_TRANS, 169},
  {"In", "INDIUM", "114.82", C_POST, 178},        {"Sn", "TIN", "118.71", C_POST, 196},
  {"Sb", "ANTIMONY", "121.76", C_MLOID, 205},     {"Te", "TELLURIUM", "127.60", C_MLOID, 210},
  {"I", "IODINE", "126.90", C_NONM, 266},         {"Xe", "XENON", "131.29", C_NOBLE, 260},
  {"Cs", "CAESIUM", "132.91", C_ALK, 79},         {"Ba", "BARIUM", "137.33", C_ALKE, 89},
  {"La", "LANTHANUM", "138.91", C_LANTH, 110},    {"Ce", "CERIUM", "140.12", C_LANTH, 112},
  {"Pr", "PRASEODYMIUM", "140.91", C_LANTH, 113}, {"Nd", "NEODYMIUM", "144.24", C_LANTH, 114},
  {"Pm", "PROMETHIUM", "[145]", C_LANTH, 113},    {"Sm", "SAMARIUM", "150.36", C_LANTH, 117},
  {"Eu", "EUROPIUM", "151.96", C_LANTH, 120},     {"Gd", "GADOLINIUM", "157.25", C_LANTH, 120},
  {"Tb", "TERBIUM", "158.93", C_LANTH, 110},      {"Dy", "DYSPROSIUM", "162.50", C_LANTH, 122},
  {"Ho", "HOLMIUM", "164.93", C_LANTH, 123},      {"Er", "ERBIUM", "167.26", C_LANTH, 124},
  {"Tm", "THULIUM", "168.93", C_LANTH, 125},      {"Yb", "YTTERBIUM", "173.05", C_LANTH, 110},
  {"Lu", "LUTETIUM", "174.97", C_LANTH, 127},     {"Hf", "HAFNIUM", "178.49", C_TRANS, 130},
  {"Ta", "TANTALUM", "180.95", C_TRANS, 150},     {"W", "TUNGSTEN", "183.84", C_TRANS, 236},
  {"Re", "RHENIUM", "186.21", C_TRANS, 190},      {"Os", "OSMIUM", "190.23", C_TRANS, 220},
  {"Ir", "IRIDIUM", "192.22", C_TRANS, 220},      {"Pt", "PLATINUM", "195.08", C_TRANS, 228},
  {"Au", "GOLD", "196.97", C_TRANS, 254},         {"Hg", "MERCURY", "200.59", C_TRANS, 200},
  {"Tl", "THALLIUM", "204.38", C_POST, 162},      {"Pb", "LEAD", "207.2", C_POST, 233},
  {"Bi", "BISMUTH", "208.98", C_POST, 202},       {"Po", "POLONIUM", "[209]", C_POST, 200},
  {"At", "ASTATINE", "[210]", C_MLOID, 220},      {"Rn", "RADON", "[222]", C_NOBLE, 220},
  {"Fr", "FRANCIUM", "[223]", C_ALK, 70},         {"Ra", "RADIUM", "[226]", C_ALKE, 90},
  {"Ac", "ACTINIUM", "[227]", C_ACT, 110},        {"Th", "THORIUM", "232.04", C_ACT, 130},
  {"Pa", "PROTACTINIUM", "231.04", C_ACT, 150},   {"U", "URANIUM", "238.03", C_ACT, 138},
  {"Np", "NEPTUNIUM", "[237]", C_ACT, 136},       {"Pu", "PLUTONIUM", "[244]", C_ACT, 128},
  {"Am", "AMERICIUM", "[243]", C_ACT, 130},       {"Cm", "CURIUM", "[247]", C_ACT, 130},
  {"Bk", "BERKELIUM", "[247]", C_ACT, 130},       {"Cf", "CALIFORNIUM", "[251]", C_ACT, 130},
  {"Es", "EINSTEINIUM", "[252]", C_ACT, 130},     {"Fm", "FERMIUM", "[257]", C_ACT, 130},
  {"Md", "MENDELEVIUM", "[258]", C_ACT, 130},     {"No", "NOBELIUM", "[259]", C_ACT, 130},
  {"Lr", "LAWRENCIUM", "[266]", C_ACT, 0},        {"Rf", "RUTHERFORDIUM", "[267]", C_TRANS, 0},
  {"Db", "DUBNIUM", "[268]", C_TRANS, 0},         {"Sg", "SEABORGIUM", "[269]", C_TRANS, 0},
  {"Bh", "BOHRIUM", "[270]", C_TRANS, 0},         {"Hs", "HASSIUM", "[269]", C_TRANS, 0},
  {"Mt", "MEITNERIUM", "[278]", C_UNK, 0},        {"Ds", "DARMSTADTIUM", "[281]", C_UNK, 0},
  {"Rg", "ROENTGENIUM", "[282]", C_UNK, 0},       {"Cn", "COPERNICIUM", "[285]", C_UNK, 0},
  {"Nh", "NIHONIUM", "[286]", C_UNK, 0},          {"Fl", "FLEROVIUM", "[289]", C_UNK, 0},
  {"Mc", "MOSCOVIUM", "[290]", C_UNK, 0},         {"Lv", "LIVERMORIUM", "[293]", C_UNK, 0},
  {"Ts", "TENNESSINE", "[294]", C_UNK, 0},        {"Og", "OGANESSON", "[294]", C_UNK, 0},
};

// ---- electron configuration: Madelung filling order + the measured exceptions
const char* const SUB[19] = {"1s", "2s", "2p", "3s", "3p", "4s", "3d", "4p", "5s", "4d", "5p", "6s", "4f", "5d", "6p", "7s", "5f", "6d", "7p"};
int subCap(int i) { char l = SUB[i][1]; return l == 's' ? 2 : l == 'p' ? 6 : l == 'd' ? 10 : 14; }
int subIdx(const char* s) { for (int i = 0; i < 19; i++) if (!strcmp(SUB[i], s)) return i; return -1; }
struct Exc { uint8_t z; const char* a; uint8_t na; const char* b; uint8_t nb; };
const Exc EXC[] = {{24, "3d", 5, "4s", 1},  {29, "3d", 10, "4s", 1}, {41, "4d", 4, "5s", 1}, {42, "4d", 5, "5s", 1},
                   {44, "4d", 7, "5s", 1},  {45, "4d", 8, "5s", 1},  {46, "4d", 10, "5s", 0}, {47, "4d", 10, "5s", 1},
                   {57, "4f", 0, "5d", 1},  {58, "4f", 1, "5d", 1},  {64, "4f", 7, "5d", 1},  {78, "5d", 9, "6s", 1},
                   {79, "5d", 10, "6s", 1}, {89, "5f", 0, "6d", 1},  {90, "5f", 0, "6d", 2},  {91, "5f", 2, "6d", 1},
                   {92, "5f", 3, "6d", 1},  {93, "5f", 4, "6d", 1},  {96, "5f", 7, "6d", 1},  {103, "6d", 0, "7p", 1}};
void occupancy(int z, uint8_t o[19]) {
  int left = z;
  for (int i = 0; i < 19; i++) { o[i] = (uint8_t)std::min(subCap(i), left); left -= o[i]; }
  for (auto& x : EXC) if (x.z == z) { o[subIdx(x.a)] = x.na; o[subIdx(x.b)] = x.nb; }
}
String config(int z) {
  static const uint8_t NG[] = {86, 54, 36, 18, 10, 2};
  int core = 0;
  for (uint8_t g : NG) if (g < z) { core = g; break; }
  uint8_t o[19], c[19] = {0};
  occupancy(z, o);
  if (core) occupancy(core, c);
  String s = core ? String("[") + E[core - 1].s + "] " : String();
  // in shell order (3d before 4s), the usual way of writing it
  for (int n = 1; n <= 7; n++)
    for (const char* l = "spdf"; *l; l++)
      for (int i = 0; i < 19; i++)
        if (SUB[i][0] - '0' == n && SUB[i][1] == *l && o[i] > c[i]) { s += SUB[i]; s += String(o[i] - c[i]); s += ' '; }
  s.trim();
  return s;
}
String shells(int z) {
  uint8_t o[19]; occupancy(z, o);
  int per[8] = {0};
  for (int i = 0; i < 19; i++) per[SUB[i][0] - '0'] += o[i];
  String s;
  for (int n = 1; n <= 7; n++) if (per[n]) { if (s.length()) s += ' '; s += String(per[n]); }
  return s;
}

// ---- where an element sits: rows 0-6 = periods, rows 7-8 = lanthanides / actinides (columns 2..16)
void place(int z, int& row, int& col) {
  static const int start[8] = {1, 3, 11, 19, 37, 55, 87, 119};
  int p = 0;
  while (z >= start[p + 1]) p++;
  int k = z - start[p];  // 0-based position in the period
  row = p;
  if (p == 0) { col = z == 1 ? 0 : 17; return; }
  if (p <= 2) { col = k < 2 ? k : k + 10; return; }
  if (p <= 4) { col = k; return; }
  if (z >= 57 && z <= 71) { row = 7; col = 2 + z - 57; return; }
  if (z >= 89 && z <= 103) { row = 8; col = 2 + z - 89; return; }
  col = k < 2 ? k : k - 14;  // after the 15 f-elements: groups 4..18
}
uint8_t cellZ[9][18];  // atomic number per cell, 0 = empty
bool cellsReady = false;
void buildCells() {
  if (cellsReady) return;
  memset(cellZ, 0, sizeof(cellZ));
  for (int z = 1; z <= 118; z++) { int r, c; place(z, r, c); cellZ[r][c] = z; }
  cellsReady = true;
}
int groupOf(int z) { int r, c; place(z, r, c); return r >= 7 ? 0 : c + 1; }
int periodOf(int z) { int r, c; place(z, r, c); return r >= 7 ? r - 1 : r + 1; }
char blockOf(int z) {
  int r, c; place(z, r, c);
  if (r >= 7) return 'F';
  if (z == 2 || c < 2) return 'S';
  return c >= 12 ? 'P' : 'D';
}
enum State { ST_SOLID, ST_LIQUID, ST_GAS, ST_UNKNOWN };
State stateOf(int z) {
  static const uint8_t gas[] = {1, 2, 7, 8, 9, 10, 17, 18, 36, 54, 86};
  for (uint8_t g : gas) if (g == z) return ST_GAS;
  if (z == 35 || z == 80) return ST_LIQUID;
  return z >= 104 ? ST_UNKNOWN : ST_SOLID;
}
const char* const STATE_N[4] = {"SOLID", "LIQUID", "GAS", "UNKNOWN"};
const uint16_t STATE_COL[4] = {RGB(150, 160, 190), RGB(80, 200, 255), RGB(255, 215, 90), RGB(90, 90, 105)};
uint16_t blockCol(char b) { return b == 'S' ? RGB(255, 110, 110) : b == 'P' ? RGB(255, 210, 90) : b == 'D' ? RGB(90, 160, 255) : RGB(110, 220, 130); }
uint16_t enCol(uint16_t en) {  // blue (0.7) -> green -> yellow -> red (4.0)
  if (!en) return RGB(75, 75, 90);
  float t = constrain((en - 70) / 330.f, 0.f, 1.f);
  if (t < 0.33f) return lerpc(RGB(70, 110, 255), RGB(70, 220, 140), t / 0.33f);
  if (t < 0.66f) return lerpc(RGB(70, 220, 140), RGB(255, 220, 70), (t - 0.33f) / 0.33f);
  return lerpc(RGB(255, 220, 70), RGB(255, 70, 70), (t - 0.66f) / 0.34f);
}

constexpr int X0 = 3, CW = 13, Y0 = 12, CH = 11, FGAP = 3;
int cellX(int c) { return X0 + c * CW; }
int cellY(int r) { return r < 7 ? Y0 + r * CH : Y0 + 7 * CH + FGAP + (r - 7) * CH; }

}  // namespace

struct ElementsApp : App {
  uint8_t sel = 26;  // Fe
  uint8_t mode = 0;  // 0 category, 1 electronegativity, 2 state, 3 block
  bool card = false;
  int wantCol = -1;
  String typed; uint32_t typedT = 0;
  ElementsApp() { name = "ELEMENTS"; }
  const char* saveKey() override { return "elements"; }
  void persist(Persist& p) override { p.io(sel); p.io(mode); }
  void enter() override { buildCells(); card = false; wantCol = -1; typed = ""; if (sel < 1 || sel > 118) sel = 26; mode %= 4; }

  uint16_t colorOf(int z) {
    switch (mode) {
      case 1: return enCol(E[z - 1].en);
      case 2: return STATE_COL[stateOf(z)];
      case 3: return blockCol(blockOf(z));
      default: return CAT_COL[E[z - 1].cat];
    }
  }
  void moveH(int d) {
    int r, c; place(sel, r, c);
    for (int k = 0; k < 18; k++) { c = (c + d + 18) % 18; if (cellZ[r][c]) { sel = cellZ[r][c]; break; } }
    wantCol = -1;
  }
  void moveV(int d) {
    int r, c; place(sel, r, c);
    if (wantCol < 0) wantCol = c;
    r = (r + d + 9) % 9;
    int best = -1, bd = 99;
    for (int cc = 0; cc < 18; cc++) if (cellZ[r][cc] && abs(cc - wantCol) < bd) { bd = abs(cc - wantCol); best = cc; }
    if (best >= 0) sel = cellZ[r][best];
  }
  void findTyped(char ch) {  // "F" then "e" -> Fe; digits -> atomic number
    if (millis() - typedT > 1200) typed = "";
    typedT = millis();
    bool digit = isdigit((unsigned char)ch);
    if (typed.length() && (isdigit((unsigned char)typed[0]) != digit)) typed = "";
    typed += ch;
    if (digit) {
      if (typed.length() > 3) typed = String(ch);
      int z = typed.toInt();
      if (z >= 1 && z <= 118) sel = z;
      wantCol = -1;
      return;
    }
    if (typed.length() > 2) typed = String(ch);
    for (int pass = 0; pass < 2; pass++) {
      for (int z = 1; z <= 118; z++) if (!strcasecmp(E[z - 1].s, typed.c_str())) { sel = z; wantCol = -1; return; }
      for (int z = 1; z <= 118; z++) if (toupper(E[z - 1].s[0]) == toupper(typed[0]) && typed.length() == 1) { sel = z; wantCol = -1; return; }
      typed = String(ch);  // "Fx": no such symbol, start again from the new letter
    }
  }

  bool key(const KeyEv& e) override {
    KeyCode k = e.nav();
    if (card) {
      if (e.code == K_ESC || e.code == K_ENTER || e.code == K_BACK) { card = false; return true; }
      if (k == K_LEFT || k == K_UP) { sel = sel > 1 ? sel - 1 : 118; return true; }
      if (k == K_RIGHT || k == K_DOWN) { sel = sel < 118 ? sel + 1 : 1; return true; }
      return true;
    }
    if (k == K_LEFT) { moveH(-1); return true; }
    if (k == K_RIGHT) { moveH(1); return true; }
    if (k == K_UP) { moveV(-1); return true; }
    if (k == K_DOWN) { moveV(1); return true; }
    if (e.code == K_ENTER) { card = true; return true; }
    if (e.code == K_TAB) { mode = (mode + 1) % 4; return true; }
    if (e.code == K_CHAR && !e.fn && (isalpha((unsigned char)e.ch) || isdigit((unsigned char)e.ch))) { findTyped(e.ch); return true; }
    return false;
  }

  void drawGrid() {
    for (int r = 0; r < 9; r++)
      for (int c = 0; c < 18; c++) {
        int z = cellZ[r][c], x = cellX(c), y = cellY(r);
        if (!z) {
          if (c == 2 && (r == 5 || r == 6)) {  // where the f-block rows belong
            cv.drawRect(x, y, CW - 1, CH - 1, lerpc(T.bg0, CAT_COL[r == 5 ? C_LANTH : C_ACT], 0.45f));
            textC(x + 6, y + 1, "*", lerpc(T.bg0, CAT_COL[r == 5 ? C_LANTH : C_ACT], 0.8f), 1, false);
          }
          continue;
        }
        uint16_t col = colorOf(z);
        bool s = z == sel;
        cv.fillRect(x, y, CW - 1, CH - 1, s ? col : lerpc(T.bg0, col, 0.32f));
        textC(x + 6, y + 1, E[z - 1].s, s ? T.bg0 : lerpc(col, T.white, 0.45f), 1, false);
      }
    int r, c; place(sel, r, c);
    cv.drawRect(cellX(c) - 1, cellY(r) - 1, CW + 1, CH + 1, T.white);
  }
  void drawBox() {
    const El& el = E[sel - 1];
    uint16_t col = CAT_COL[el.cat];
    panel(cellX(2) + 1, Y0, 10 * CW - 2, 3 * CH - 1, col, T.bg1);
    int x = cellX(2) + 6;
    text(x, Y0 + 5, el.s, col, 3);
    int tx = x + textW(el.s, 3) + 6, tw = cellX(12) - 4 - tx;
    textFit(tx, Y0 + 4, el.n, T.white, tw, false);
    char b[24]; snprintf(b, sizeof(b), "%d  %s", sel, el.m);
    textFit(tx, Y0 + 13, b, T.grey, tw, false);
    if (mode == 1) { if (el.en) snprintf(b, sizeof(b), "EN %d.%02d", el.en / 100, el.en % 100); else snprintf(b, sizeof(b), "EN --"); }
    else if (mode == 2) snprintf(b, sizeof(b), "%s", STATE_N[stateOf(sel)]);
    else if (mode == 3) snprintf(b, sizeof(b), "%c-BLOCK", blockOf(sel));
    else snprintf(b, sizeof(b), "%s", CAT_SHORT[el.cat]);
    textFit(tx, Y0 + 22, b, colorOf(sel), tw, false);
  }
  void legend(int y) {
    int x = 4;
    auto chip = [&](uint16_t c, const char* l) {
      cv.fillRect(x, y + 1, 6, 6, c);
      x = text(x + 9, y, l, T.grey, 1, false) + 8;
    };
    if (mode == 1) {
      text(4, y, "EN 0.7", T.grey, 1, false);
      for (int i = 0; i < 120; i++) cv.drawFastVLine(44 + i, y + 1, 6, enCol(70 + i * 330 / 119));
      text(168, y, "4.0", T.grey, 1, false);
      cv.fillRect(194, y + 1, 6, 6, RGB(75, 75, 90)); text(203, y, "N/A", T.grey, 1, false);
    } else if (mode == 2) {
      for (int i = 0; i < 4; i++) chip(STATE_COL[i], STATE_N[i]);
    } else if (mode == 3) {
      const char* n[4] = {"S", "P", "D", "F"};
      for (int i = 0; i < 4; i++) chip(blockCol(n[i][0]), (String(n[i]) + "-BLOCK").c_str());
    } else {
      String cf = config(sel);
      textFit(4, y, cf.c_str(), T.white, 160, false);
      char b[16];
      if (E[sel - 1].en) snprintf(b, sizeof(b), "EN %d.%02d", E[sel - 1].en / 100, E[sel - 1].en % 100); else snprintf(b, sizeof(b), "EN --");
      text(236 - textW(b), y, b, T.grey, 1, false);
    }
  }
  void drawCard() {
    const El& el = E[sel - 1];
    uint16_t col = CAT_COL[el.cat];
    statusBar("ELEMENTS", col);
    // the tile
    panel(5, 15, 74, 76, col, lerpc(T.bg0, col, 0.22f));
    char b[48];
    snprintf(b, sizeof(b), "%d", sel);
    text(10, 19, b, T.white, 1, false);
    textC(42, 36, el.s, col, 4);
    textC(42, 78, el.m, T.grey, 1, false);
    // facts
    int x = 86;
    if (textW(el.n, 2) <= 150) text(x, 15, el.n, T.white, 2); else text(x, 19, el.n, T.white, 1);
    text(x, 33, CAT_LONG[el.cat], col, 1, false);
    int g = groupOf(sel);
    if (g) snprintf(b, sizeof(b), "GROUP %d  PERIOD %d  %c", g, periodOf(sel), blockOf(sel));
    else snprintf(b, sizeof(b), "PERIOD %d  F-BLOCK", periodOf(sel));
    text(x, 45, b, T.grey, 1, false);
    String cf = config(sel);
    textFit(x, 55, cf.c_str(), T.white, 150, false);
    String sh = "SHELLS " + shells(sel);
    textFit(x, 65, sh.c_str(), T.grey, 150, false);
    if (el.en) snprintf(b, sizeof(b), "ELECTRONEG. %d.%02d", el.en / 100, el.en % 100); else snprintf(b, sizeof(b), "ELECTRONEG. --");
    text(x, 75, b, enCol(el.en), 1, false);
    State st = stateOf(sel);
    snprintf(b, sizeof(b), "%s AT 20 C", STATE_N[st]);
    text(x, 85, b, STATE_COL[st], 1, false);
    // particles (neutrons of the most common isotope, roughly: mass number - protons)
    int massNo = el.m[0] == '[' ? atoi(el.m + 1) : (int)lroundf(atof(el.m));
    snprintf(b, sizeof(b), "PROTONS %d ELECTRONS %d NEUTRONS ~%d", sel, sel, std::max(0, massNo - sel));
    textFit(4, 99, b, T.grey, 234, false);  // 39 chars: fits "PROTONS 118 ELECTRONS 118 NEUTRONS ~176"
    hintBar({{"<>", "PREV / NEXT"}, {"OK", "TABLE"}, {"ESC", "BACK"}});
  }
  void draw() override {
    background();
    if (card) { drawCard(); return; }
    static const char* const MODE_N[4] = {"CATEGORY", "ELECTRONEG", "STATE", "BLOCK"};
    statusBar("ELEMENTS", CAT_COL[E[sel - 1].cat]);
    drawGrid();
    drawBox();
    text(cellX(17) - 3 - textW(MODE_N[mode]), Y0 + 2, MODE_N[mode], T.dim, 1, false);
    legend(cellY(8) + CH + 1);
    hintBar({{"ARROWS", "MOVE"}, {"Fe/26", "FIND"}, {"TAB", "COLOUR"}, {"OK", "INFO"}});
  }
};

App* appElements = new ElementsApp();
