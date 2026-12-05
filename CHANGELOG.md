# Changelog

WAVE OS uses [semantic versioning](https://semver.org) from 2.0.0 on: MAJOR.MINOR.PATCH.
A new major version adds a whole new part of the device (or changes how it is used); minor versions add
apps and features; patch versions fix bugs.

## 2.2.0 — slits and NFC

### New: SLITS (LAB)
- **The slit experiment** as a ripple tank: a plane wave hits a wall with **1-10 slits**; every point of every
  slit sends out a circular wave (Huygens) and they add up or cancel.
- **Smooth, sharp waves at full resolution**: the waves are worked out on a small grid as a slowly changing
  envelope and every pixel adds its own exact wave phase, so there are no blocks (5 KB of RAM, ~30 fps).
  Brightness follows the wave's strength: the lines where the slits cancel stay dark.
- **The screen** on the right shows the light as you would see it, plus a brightness graph.
- **15 settings** (TAB opens the menu; outside it ^v picks one and < > changes it): SLITS, SLIT WIDTH, GAP,
  COLOR (400-700 nm), SOURCE (laser / white light with rainbow fringes / electrons), SCREEN AT, VIEW
  (waves / brightness / particles), DETECTOR, CLOSE SLIT, PHASE STEP (steers the beam, like a phased array),
  COLOR MAP (light / heat / ice / mono), CONTRAST, SPEED, GRAPH, PRESET.
- **8 presets** (OK): Young, single slit, grating, white light, electrons one by one, which path, beam steer,
  one slit closed. Keys: `0`-`9` slit count, V view, W source, C colours, D detector, X close a slit, G graph.

### New: NFC (its own home slot)
- For a **PN532** module over I2C (address 0x24) on **any two GPIOs**: Grove (SDA G2, SCL G1, the default)
  or the EXT header (G3 G4 G5 G6 G13 G15). **P** picks the pins, **A** finds the module by trying every pair.
  Shows how to wire it and keeps checking until it answers; the pins are remembered.
- **Scan**: hold a 13.56 MHz tag (ISO 14443A) on the reader: UID, ATQA / SAK, type (NTAG213/215/216,
  Ultralight, MIFARE Classic 1K/4K/Mini, ISO-DEP cards and phones) and the last 5 tags seen.
- **NTAG / Ultralight**: reads the pages and decodes the NDEF message (links and text); **OK** reads all pages,
  then a hex + text dump.
- **MIFARE Classic**: OK reads the sectors that use well-known default keys (factory, MAD, NFC Forum), one
  step per frame so the screen keeps moving; locked sectors are marked.
- **W writes a link or text** to an NTAG (from page 4, checks the capability container and write protection).
- **S saves** the dump to `/nfc/<UID>.txt`.
- New trophies: TAG READER, WAVE OR PARTICLE (34 in total).
- Simulator: a pretend PN532 with a virtual NTAG215 or MIFARE Classic tag (`WAVEOS_SIM_NFC=ntag|classic`,
  stdin `!nfc ntag|classic|none|off`); blue colours no longer show as black in the simulator window.

## 2.1.0 — periodic table

### New: ELEMENTS (TOOLS)
- **The periodic table**: all 118 elements in the real layout (lanthanides and actinides in their own rows),
  coloured by category. An info box in the gap of the table shows the selected element's symbol, name, number,
  atomic mass and category; the line below shows its electron configuration and electronegativity.
- **TAB changes the colours** to show trends: CATEGORY, ELECTRONEGATIVITY (blue -> red heat map), STATE at 20 °C
  (solid / liquid / gas) and BLOCK (s / p / d / f), each with a legend.
- **Find by typing**: a symbol (`F` `E` -> Fe, `Z` -> Zn) or an atomic number (`2` `6` -> iron).
- **OK opens the element card**: big tile, full category, group / period / block, electron configuration,
  electrons per shell, electronegativity, state, protons / electrons / neutrons. `< >` steps through all 118.
- Electron configurations are computed from the filling order plus the 20 known exceptions (Cr, Cu, Pd, Gd, U, Lr...),
  checked to add up for every element. Remembers the last element and colour mode.
- Also found from the home search ("periodic", "elements", "chemistry").

### Other
- A "What's new" page for 2.1.

## 2.0.1 — fixes and more free memory

### Music
- **Shuffling a playlist now survives a reboot.** On start-up the player saved an empty "ALL SONGS" list over the
  saved one (`/waveos/source.txt`) just before reading it back, so after a restart shuffle played the whole card.
- **Songs no longer stop and restart by themselves.** A single failed SD card read in the middle of a song made
  the MP3 decoder think the file had ended; WAVE OS then reopened the song at that spot. A failed read is now
  tried again (and the file reopened at the same place) before giving up, so at most there is a short gap.

- **FOLDERS is one A–Z list of artists** (with letter headers and A–Z jump), instead of being grouped by genre.
- **No more stutter when leaving MUSIC or while it saves.** Saving a file emptied it first ("w"), and the next write
  then searched the card's FAT for a free cluster: up to 1.5 s with the card locked, so the decoder ran dry
  (~90 dropouts every time the play stats were saved). Files are now overwritten in place and cut to length:
  play stats save in 74 ms instead of 2.1 s, 0 dropouts. Same for the song position (every 15 s), favourites,
  settings and NOTES autosave. Background writes also wait for the music buffer to be full.

### Memory (the "not enough memory" message)
- SYNTH kept its 12.8 KB echo buffer for good once it had been opened. It is now freed a few seconds after you
  leave SYNTH (kept while a loop plays).
- MUSIC gives the RAM of its song / folder / playlist lists back when you leave it (rebuilt when it opens).
- The music library gives back the spare room of its lists after a scan (~3 KB with 400 songs, and a bigger
  largest free block).
- Smaller fixed buffers in IR (search, raw signals: -3.5 KB) and PENDULUM (trails: -1 KB).
- `/waveos/mem.txt` now records which app was open; the USB heartbeat shows audio underruns and SD read retries.

### IR
- Flipper `NEC42ext` signals are sent (they were "not supported").
- A signal that can't be sent now says which protocol it uses.

### Other
- The "What's new" pages only appear for a new major / minor version, not after a patch.

## 2.0.0 — the big renewal

### Games: 3 new, and every game feels better
- **JUMPER** — a platformer: run, jump (hold for higher), stomp enemies, break bricks, hit coin blocks,
  avoid spikes, reach the flag. Every world is generated and gets harder; 50 coins = an extra life.
- **SKY ACE** — a shoot-'em-up: endless waves of darts, wobblers and gunships, power-ups (spread shot,
  shield, bombs on SPACE / B) and a boss every 5th wave.
- **NITRO** — a 3D road racer: curves, hills, traffic, checkpoints that add time, a sunset sky.
- **Pause menu in every game** (ESC): RESUME / RESTART / QUIT.
- **Effects everywhere**: particles, floating "+points", screen shake and flashes in Snake, Merge,
  Blocks, Bricks, Glider, Typing, Starfall, Runner, Tanks, Rocks, Hopper, Pong and the new games — from a
  shared effects engine with a fixed pool (no slowdown, no memory churn).

### FUN: 4 new
- **GEMS** — match-3 with falling animations, chain combos and 30 moves a game.
- **AQUARIUM** — a living fish tank: feed them, add fish, tap the glass, tilt to slosh the water.
- **DAILY** — the same 5-letter word for everyone each day, with a daily streak.
- **TROPHIES** — 32 trophies to unlock across the whole system, plus play stats (time and opens per app,
  total play time, songs played).

### LAB: 3 new toys
- **GALAXY** — 360 stars orbiting black holes; every key drops a black hole where it sits on the keyboard,
  SPACE blows the galaxy apart, tilt to pull it around.
- **PENDULUM** — a double pendulum; TWIN mode runs two that start 0.001 apart and shows chaos pulling them
  apart. Earth / Mars / Moon gravity.
- **VISUALIZER** — bars, ring, tunnel and oscilloscope that react to the music player (or the microphone).

### Home and system
- Apps slide in and out; the home icon breathes; a "today" line with the date and your trophies.
- Quick panel, What's new, MIC category — see below.

### The microphone works

The Cardputer ADV's microphone (ES8311 codec) always read a constant value. The cause: M5Unified 0.3.0
drives GPIO46 high as a power-hold pin during `M5.begin()` and never releases it on the Cardputer ADV, but
GPIO46 is the codec's ADC data line (ASDOUT), so the pin fought the codec. WAVE OS now hands the pin back
right after start-up and before every recording (the same fix as M5Unified 0.3.1, m5stack/M5Unified#456).
The codec has a single I2S port, so while the mic listens the speaker is off and music pauses; both
come back when you leave the app.

### New: MIC category (home screen)
- **RECORDER** — voice memos as 16 kHz WAV files in `/recordings/` (`REC001.wav` …), live waveform and
  level meter, play back, delete. Up to 30 minutes per recording.
- **TUNER** — guitar tuner (E A D G B E, snaps to the nearest string) or chromatic, with a cents needle
  and an adjustable A4 reference (430–450 Hz). YIN pitch detection.
- **SOUND METER** — loudness (a rough dB guide) with max / avg / min and a 9-second history, a live
  28-band spectrum analyser, and a clap counter.
- **VOICE FX** — hold SPACE and talk, let go and hear it back as Chipmunk, Monster, Robot, Reverse, Echo
  or Alien.
- **PIXEL PET** can hear you: press `V` and talk to it — it answers, gets happier and wakes up if you are
  loud while it sleeps.
- **MIC GAIN** in SETUP (Low … Max); `G` changes it inside the MIC apps.

### New: quick panel (`Fn+Space`, from any app)
Volume, brightness, mute, key lock, theme, mic gain, screen off and sleep in one place.

### Also new
- **What's new** screen the first time a new version starts.
- **PC simulator** (separate repository,
  [Cardputer-ADV-Simulator](https://github.com/ssdjmjro/Cardputer-ADV-Simulator)): runs this firmware on a
  Linux PC in a drawn Cardputer ADV, including the microphone (the PC's mic).
- Mic apps count as "busy", so auto sleep doesn't stop a recording or the tuner.
- Version numbers are now MAJOR.MINOR.PATCH (`2.0.0`) and listed in this file.

## 1.26 and earlier
- **1.26** — LAB category (Fireworks, Sand, Fractal, Lava, Shapes), more customisation (8 themes,
  wallpapers, name, key click, 12/24 h, battery %), graph and Pixel Pet upgrades, CLOCK, QR CODE, PONG;
  then a GRAPH/CALC freeze fix and a 15 s loop watchdog.
- Key lock (`Fn+C`), FILES manager, stuck-key and song-skip fixes.
- **1.25** — sleep (`Fn+L`), saved game progress, crash log, IR hardening, METER.
- **1.24** — global volume keys, faster drawing, game polish, IR browser, level / convert / decide tools.
- **1.22** — relative-key synth, IR receive fix, metronome in tools, 6 new FUN apps.
- **1.18** — faster music menu, compact library.
