# 〰️ WAVE OS 2

Custom firmware for the **M5Stack Cardputer ADV** (ESP32-S3), with a polished pixel-art look and a neon wave theme.

## Features
- **Music player:** MP3, FLAC, AAC and WAV, fast and memory-light for large libraries (400+ songs). Songs, folders (by genre/artist), favourites, M3U playlists, queue, most played and recently played. Album art from tags or cover.jpg, synced `.lrc` lyrics, shuffle, repeat, 8 EQ presets, A-B repeat, speed 0.5–2×, sleep timer, bookmarks and resume. Power-saving screen-off and 80 MHz playback mode.
- **Synth:** 5 waveforms, ADSR, resonant filter, delay, arpeggiator, octave layering and hold. Keys are labelled relative to the key you pick (1 2b 2 3b 3 4 5b 5 6b 6 7b 7), and there are 20 chord types (maj, min, 7, maj7, min7, sus2, sus4, 7sus4, aug, dim, dim7, m7b5, mMaj7, 6, m6, add9, 9, maj9, m9, power).
- **4-track looper:** count-in, overdub, quantize and metronome. Saves to SD and exports `.mid`.
- **Drum machine:** 16 steps, 8 synthesized drums, 4 patterns, preset beats and swing. Syncs with the looper.
- **IR remote:** built-in TV codes, learn mode via a Grove IR receiver (any remote, raw capture), a live RECEIVE screen with the signal's waveform that saves to `.ir`, and macros. The Flipper-format `.ir` browser walks folders (works with the whole Flipper-IRDB), can send every signal in a file, and has **POWER SCAN**: it fires the POWER code of every remote file in a folder one by one, and you press OK when your device reacts. **F** searches all remotes by brand, model or device type (e.g. `samsung tv`, `daikin`) using `/ir/_index.txt`; Fn+R rebuilds that index on the device. Kaseikyo (Panasonic/Denon) and NEC42 signals are supported too. The receiver pin (G1/G2) is found automatically.
- **Tools:** scientific calculator, graphing calculator (type `y=x^2`, `sin x`, `|x-1|+|x+1|`, or any equation with y such as `x^2+y^2=4`; `A` fits the view; always radians), resistor color codes, electronics helper (Ohm, LED, divider, 555, capacitor codes), stopwatch/countdown, metronome with tap tempo, bubble **level** (motion sensor, also on its edge) and a **unit converter** (length, weight, temperature, volume, speed, data, area, time) and **DECIDE**: type your options, then spin a wheel (eliminate winners until one is left) or run a this-or-that knockout. Options are saved to `/waveos/decide.txt`. **CLOCK**: desk clock with 4 looks (big digits, Matrix rain, warp stars, analog), set the time by hand (it then also shows in the status bar), and an alarm that rings in any app and wakes the Cardputer from sleep (`Z` snoozes). **QR CODE**: type text or a link and show it as a QR code; `TAB` makes a Wi-Fi login QR (the password is not saved). **FILES**: SD card file manager — browse, sort by name/size/date, view text, play songs, rename, delete files or folders (Y to confirm, twice for `/waveos`) and clean junk files (`._*`, `.DS_Store`, 0-byte) with `J`. **METER** (press `ENTER` in any mode for a step-by-step wiring guide; it also opens the first time you use each mode): a simple multimeter on the Grove port or the 14-pin EXT header with dupont wires (probe pin G1, G2, G3, G4, G5, G6, G13 or G15, picked with `P`; `M` shows the header map; GND is EXT pin 4): DC volts (0–3.1 V, or ×2 / ×11 through a resistor divider), ohms and a continuity beep (drive pin → reference resistor → probe pin → part → GND; `D` picks the drive pin), a diode test (forward voltage, tells silicon / Schottky / LED apart), capacitance (about 1 nF to a few thousand µF, measured in the background so the device never freezes), a logic probe (HIGH / LOW / FLOATING plus frequency up to ~300 kHz, counted by the hardware pulse counter) and the battery voltage, with min/avg/max, a bar graph, REL zeroing (`0`), hold and a 10 s trace. Never put more than 3.3 V on a probe pin (5VIN, 5VOUT and the red Grove wire are 5 V). G8/G9 (keyboard I2C) and G14/G39/G40 (SD card) are not offered.
- **Notes:** Markdown editor on SD with autosave; `Fn+Z` undoes the last run of deletes.
- **Flashlight** (white/warm/red/strobe/SOS) and **Morse** (type text, hear and see it).
- **21 games:** Jumper, Sky Ace, Nitro, Starfall, Runner, Snake, Blocks, Merge, Mines, Bricks, Duel, Glider, Echo, Typing, Rhythm, Rocks, Tanks, Four, Hopper, Maze. Blocks has hold, a fair 7-bag, lock delay and combos; Merge slides and pops; Rocks has debris, waves and hyperspace. Beating a best score plays a fanfare.
- **PONG** (in GAMES): vs CPU (easy / normal / hard) or two players on one keyboard (Q/A and ; .), first to 7.
- **FUN (quiet, class-friendly):** Sudoku, Words, Pixel Pet (a room to live in: feed it apples, pet it, throw a ball it fetches, a CATCH mini game that earns coins for hats, poop to clean, sickness and medicine, naming, shake to make it dizzy), Doodle (saves BMP, `Fn+Del` clears the picture, `Fn+Z` brings it back), Tic Tac Toe (vs CPU / 2 players), Bubbles, Oracle (dice, coin, ask, random picker), Five (word in 6), Code (crack the colours), Lights, Slide (15 puzzle), Reflex and Life. **Fn+M** mutes everything, **Fn+Q** is a boss key that jumps to the calculator.
- **New in 2.0 — games:** **JUMPER** (platformer, generated worlds), **SKY ACE** (shoot-'em-up with power-ups and bosses), **NITRO** (3D road racer). Every game has a pause menu (ESC: resume / restart / quit) and particles, floating points and screen shake.
- **New in 2.0 — FUN:** **GEMS** (match-3), **AQUARIUM** (feed fish, tap the glass, tilt), **DAILY** (word of the day + streak), **TROPHIES** (32 achievements + play stats). **LAB:** **GALAXY**, **PENDULUM** (chaos), **VISUALIZER** (reacts to music or the mic).
- **MIC (new in 2.0):** the microphone works (see [CHANGELOG](CHANGELOG.md) for the GPIO46 fix). **RECORDER** (voice memos as WAV in `/recordings/`, waveform + level meter, play / delete), **TUNER** (guitar E A D G B E or chromatic, cents needle, A4 430–450 Hz), **SOUND METER** (rough dB with max/avg/min and history, 28-band spectrum, clap counter) and **VOICE FX** (hold SPACE and talk, hear it back as chipmunk, monster, robot, reverse, echo or alien). Pixel Pet hears you too (`V`). Mic gain in SETUP or `G`. While the mic listens the speaker is off and music pauses (the codec has one I2S port).
- **Quick panel `Fn+Space`** (any app): volume, brightness, mute, key lock, theme, mic gain, screen off, sleep.
- **LAB:** interactive visual toys. **FIREWORKS** (every key launches a rocket from its spot on the keyboard, SPACE = finale, auto show), **SAND** (falling-sand physics with sand, water, stone, fire, plants and smoke; tilt the Cardputer to change gravity), **FRACTAL** (Mandelbrot / Julia explorer with zoom and 4 palettes), **LAVA** (a lava lamp that flows when you tilt it) and **SHAPES** (3D cube, pyramid, diamond, donut and hypercube; spin with the arrows or by tilting).
- **Customise (SETUP):** 8 themes (Neon, Sunset, Ocean, Forest, Candy, Lava, Mono, Custom), 5 wallpapers (Glow, Stars, retro Grid, Dots, Plain), your name as a greeting on the home screen, key click sound (Tick, Beep, Soft, Typewriter or off), 12 / 24-hour clock, battery % on/off. Home: `0` opens SETUP.
- **System:** smooth 30 fps UI (only changed screen rows are sent to the display), SD saves happen in the background, global search, Neon/Mono/Custom themes, smoothed Li-ion battery gauge, screensaver, **sleep with `Fn+L`** (screen and CPU off, everything kept in memory, any key wakes it; auto sleep does the same), screen off with `Fn+B` (music keeps playing), screenshots (`Fn+P`), **key lock `Fn+C`** (pocket mode: only `-` / `=` volume work, a padlock shows in the status bar). Song changes you didn't ask for (shake, a song cut short) are logged to `/waveos/skips.txt`; a song that stops early (e.g. an SD read glitch) carries on from the same spot once. Shake-to-shuffle needs 4 hard shakes and is off while the screen is off or the keys are locked, so walking doesn't skip songs. The ADV keyboard queue is read fully every frame, so a lost key release can't make backspace repeat forever. Game progress (Sudoku, Merge, Mines, Slide, Lights, Five, Code, Words, Doodle) is saved to `/waveos/save/` and survives reboots and crashes. Crash log with the crashing task and code addresses (`tools/crash.sh` decodes it).

## Build & flash
Requires `arduino-cli` with the `esp32:esp32` core (3.3.x) and the libraries **M5Cardputer**, **M5Unified**, **M5GFX**, **IRremote** and **ESP8266Audio**.

```bash
arduino-cli compile -b "esp32:esp32:m5stack_cardputer:FlashSize=8M,PartitionScheme=default_8MB,USBMode=hwcdc,CDCOnBoot=cdc" --output-dir build WaveOS
./flash.sh            # backs up the current firmware the first time, then flashes
./flash.sh --restore  # put the backed-up firmware back
```
If flashing fails, hold **G0** while plugging in USB.

## Try it on a PC (simulator)
[Cardputer-ADV-Simulator](https://github.com/ssdjmjro/Cardputer-ADV-Simulator) opens a Cardputer ADV on a
Linux PC that runs this same firmware source, with the real graphics, sound, keyboard layout and (2.0) the
PC's microphone:
```bash
git clone https://github.com/ssdjmjro/Cardputer-ADV-Simulator.git sim   # inside this repo
cd sim && make run
```

## SD card layout
```
/music/<Genre>/<Artist>/*.mp3   /playlists/*.m3u   /midi/*.mid   /ir/**/*.ir
/notes/*.md   /loops   /drums   /themes/custom.txt   /screenshots   /waveos (settings, stats)
```
`tools/organize_music.py` tidies an MP3 collection into this layout, and `tools/add_music.py` adds new songs to an existing card without touching what is already there. `tools/copy_to_sd.sh` syncs it to the card. WiFi file transfer is kept in `extras/`; it is not built in, so more RAM is free for music.

## Keys
`; , . /` are arrows (also with **Fn**). `` ` `` is back. **G0** goes home. **- / =** change the volume anywhere (apps that need those keys, like the calculator, keep them; **Fn + - / =** always works) and **Fn + [ / ]** changes brightness. Press `H`, `\` or `?` inside apps for help.
