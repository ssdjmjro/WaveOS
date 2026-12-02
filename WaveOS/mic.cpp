// WAVE OS - microphone (ES8311 codec on the Cardputer ADV)
//
// The codec has one I2S port for both directions, so while the mic runs the speaker is released
// (Audio::suspend) and music pauses. A small task keeps two capture buffers queued with M5.Mic and
// copies every finished one into a ring buffer that the apps read from.
//
// Why the mic used to read a constant: M5Unified 0.3.0 drives GPIO46 high as a power-hold pin during
// begin() and never lets it go on the Cardputer ADV - but GPIO46 is the codec's ADC data line (ASDOUT).
// The pad fought the codec and every sample read the same. releaseDataPin() hands the pin back
// (the same fix as M5Unified 0.3.1, m5stack/M5Unified#456).
#include "common.h"
#include "audio.h"
#include <driver/gpio.h>

namespace Mic {
static constexpr int BLK = 512;            // samples per capture buffer (32 ms at 16 kHz)
static int RING = 8192;                    // ring size in samples: as big as fits (8k = 0.5 s)
static int16_t* ring = nullptr;
static volatile uint32_t wr = 0;           // total samples written
static uint32_t rd = 0;                    // total samples read
static int16_t* blk[3] = {};
static volatile bool running = false, taskAlive = false;
static uint32_t rate = 16000;
static bool resumeMusic = false;
static float lvl = -90, pk = -90;
static const char* err = "";

void releaseDataPin() {
  gpio_set_direction(GPIO_NUM_46, GPIO_MODE_INPUT);
  gpio_pulldown_en(GPIO_NUM_46);
  gpio_pullup_dis(GPIO_NUM_46);
}

static void push(const int16_t* s, int n) {
  uint32_t w = wr;
  double sum = 0;
  int peak = 0;
  for (int i = 0; i < n; i++) {
    ring[(w + i) % RING] = s[i];
    sum += (double)s[i] * s[i];
    peak = std::max(peak, abs((int)s[i]));
  }
  wr = w + n;
  float db = 10 * log10f((float)(sum / n) / (32768.0f * 32768.0f) + 1e-10f);
  lvl = db;
  float pdb = 20 * log10f(peak / 32768.0f + 1e-6f);
  pk = std::max(pdb, pk - 0.6f);
}

static void task(void*) {
  taskAlive = true;
  int i = 0;
  M5.Mic.record(blk[0], BLK, rate);
  M5.Mic.record(blk[1], BLK, rate);
  while (running) {
    // queuing a 3rd buffer waits until the oldest one is full
    if (!M5.Mic.record(blk[(i + 2) % 3], BLK, rate)) { vTaskDelay(2); continue; }
    push(blk[i % 3], BLK);
    i++;
  }
  while (M5.Mic.isRecording()) vTaskDelay(1);
  taskAlive = false;
  vTaskDelete(nullptr);
}

void applyGain() {
  auto c = M5.Mic.config();
  static const uint8_t mag[] = {4, 8, 16, 32, 64};
  c.magnification = mag[std::min<int>(cfg.micGain, 4)];
  c.noise_filter_level = 0;
  c.over_sampling = 2;
  c.sample_rate = rate;
  M5.Mic.config(c);
}

bool start(uint32_t sr) {
  if (running) return true;
  err = "";
  rate = sr;
  if (!ring) {  // the heap is fragmented on the device: take the biggest ring that fits
    for (int n : {8192, 4096, 2048}) { ring = (int16_t*)malloc(n * 2); if (ring) { RING = n; break; } }
  }
  for (auto& b : blk) if (!b) b = (int16_t*)malloc(BLK * 2);
  if (!ring || !blk[0] || !blk[1] || !blk[2]) { err = "NO MEMORY"; stop(); return false; }
  resumeMusic = Music::active() && !Music::paused();
  if (resumeMusic) Music::pause(true);
  Audio::suspend(true);  // the codec's I2S port goes to the mic
  releaseDataPin();
  applyGain();
  if (!M5.Mic.begin()) { err = "MIC FAILED TO START"; Audio::suspend(false); return false; }
  releaseDataPin();
  wr = rd = 0;
  lvl = pk = -90;
  running = true;
  if (xTaskCreatePinnedToCore(task, "mic", 4096, nullptr, 3, nullptr, 0) != pdPASS) {
    running = false; M5.Mic.end(); Audio::suspend(false); err = "NO TASK"; return false;
  }
  Serial.printf("[mic] on %u Hz gain %d\n", (unsigned)rate, cfg.micGain);
  return true;
}

void stop() {
  if (running) {
    running = false;
    for (int i = 0; i < 200 && taskAlive; i++) delay(2);
    M5.Mic.end();
    Audio::suspend(false);
    Audio::setVolume(cfg.mute ? 0 : cfg.volume);
    if (resumeMusic && Music::active()) Music::pause(false);
    resumeMusic = false;
    Serial.println("[mic] off");
  }
  free(ring); ring = nullptr;
  for (auto& b : blk) { free(b); b = nullptr; }
  lvl = pk = -90;
}

bool active() { return running; }
uint32_t sampleRate() { return rate; }
const char* error() { return err; }
float level() { return running ? lvl : -90; }
float peak() { return running ? pk : -90; }
size_t available() {
  uint32_t w = wr;
  if (w - rd > RING) rd = w - RING;  // fell behind: drop the oldest
  return w - rd;
}
size_t read(int16_t* out, size_t n) {
  size_t a = available();
  n = std::min(n, a);
  for (size_t i = 0; i < n; i++) out[i] = ring[(rd + i) % RING];
  rd += n;
  return n;
}
// the newest n samples (for scopes / pitch), without consuming them
size_t latest(int16_t* out, size_t n) {
  uint32_t w = wr;
  n = std::min<size_t>(n, std::min<uint32_t>(w, RING));
  for (size_t i = 0; i < n; i++) out[i] = ring[(w - n + i) % RING];
  return n;
}
void skipToNow() { rd = wr; }
}  // namespace Mic
