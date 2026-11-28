# CHUM v1.2
<p align="center">
  <img src="docs/images/1.png">
  <img src="docs/images/2.png">
  <img src="docs/images/3.png">
</p>
**chum** (n.): bloody bait thrown in the water to pull sharks in. This bait is for Attack Shark keyboards, plus about 500 other magnetic boards.

CHUM is an offline trainer for Rongyuan **RY5088 magnetic (Hall-effect) keyboards** (USB VID 3151). It replaces the qmk.top web driver and the stock X98 software.

| File | What it is |
|---|---|
| `CHUM.exe` | GUI, keygen/cracktro style |
| `chum-cli.exe` | Command line, same engine, scriptable |
| `README.NFO.txt` | The in-app guide (also opened by the **[?]** button) |
| `PRIVACY-REPORT.md` | What the vendor software, the web driver and the keyboard do with your data |
| `PROTOCOL.md` | The decoded USB protocol |

There's no installer, internet access, updater, autostart, background process or firmware flashing.

---

## The window, piece by piece

### Header
- **CHUM logo:** clean most of the time, with random glitch bursts (RGB split, slice shifts, dropouts). Every burst is different, and they come faster while the shark is feeding.
- **The tank (the background tells you the link state):**

  | Colour | Status line | Meaning |
  |---|---|---|
  | Blue: starfield and copper bars | `OFFLINE` | No keyboard linked. |
  | Teal and underwater: light shafts, bubbles, a fin on the surface | `CHUM IN THE WATER` | Link is up. The bait drops in when the link starts. So far, everything has only been read. |
  | Red: blood clouds | `SHARK FEEDING` | A write is going to the keyboard right now (inject, transmit, kill stream or restore). |
  | Pale red | `PHANTOM FEED (DRY)` | The same write, but simulated in dry-run mode. |

- **[ ESTABLISH LINK ] / [ CUT THE LINE ]:**
  - Finds the keyboard on USB and **reads** everything; nothing is written.
  - The header then shows the model, its ID, the firmware version, the travel resolution, and a support level:
    - **SUPPORTED:** standard RY5088 protocol, full read/write.
    - **GENERIC:** the ID isn't in the catalogue; the standard protocol is used.
    - **READ-ONLY:** YC500-chip boards, where CHUM never writes.
  - Once linked, the button becomes **[ CUT THE LINE ]**. It closes the USB channel and the tank goes back to blue. Nothing is written.
- **[?]:** README.NFO, the full guide.
- **[♫]:** built-in chiptune, synthesised in code at startup (no files, no network). **On by default at 25% volume.** Click to toggle.
- **[_] [X]:** minimise and quit. Drag the window by the header.

### ▓▒░ KEY MAP
- **What it shows:**
  - The X98HE is drawn from its own user manual, lightly glitched and kept legible.
  - **Any other board gets art generated from its part number (model ID).** The ID seeds the marble pattern, colour and glitch bands. The keys are laid out from the key matrix read off the board, with real widths (Space, Shift, Enter...). The same board always gets the same art.
  - If the key matrix can't be read, a plain matrix grid is shown.
- **Controls:**
  - **Click** a key to select or unselect it; **right-click** to select only that key.
  - **ALL / WASD / NONE / INVERT** are quick selections.
- **Markings:**
  - The **bar** under a key shows its actuation depth (longer = deeper).
  - An **RT** tag means rapid trigger is on for that key.
  - **Hover** a key to see its actuation, release, rapid-trigger values and dead zone on the INFO line.
- **Nothing selected means changes go to ALL keys.**

### ▓▒░ MAGNETIC: switch behaviour
| Control | What it does |
|---|---|
| **ACTUATION** (mm) | How deep the key goes before it registers. 0.1 = hair trigger, about 2.0 = normal, 4.0 = very deliberate. |
| **RELEASE** (mm) | Where the key counts as released again (fixed-point mode). |
| **RAPID TRIG** | **ARMED** means the key resets the moment it starts rising and fires again the moment it goes down, anywhere in the stroke. |
| **RT PRESS / RT REL** (mm) | With rapid trigger on: how far down to fire, and how far up to reset. Smaller = more sensitive (0.1–0.3 is typical). |
| **POLL** | Reports per second: 8000 / 4000 / 2000 / 1000 / 500 / 250 / 125 Hz. Right-click steps backwards. |
| **[ INJECT ]** | Sends **only the values you changed** to the selected keys. It confirms, backs up, writes, then reads back to verify. |
| **[ READ BACK ]** | Reloads everything from the keyboard (read-only). |

### ▓▒░ PHOTONS: lighting stored on the keyboard
| Control | What it does |
|---|---|
| **MODE** | Off, Static, Breath, Neon, Wave, Ripple, Raindrop, Snake, Reactive, Converge, SineWave, Kaleidoscope, LineWave, Laser, CircleWave, Dazzle, RainDown, Meteor, ReactiveOff, Train, Fireworks |
| **BRIGHT / SPEED** | 5-step bars: click or drag. |
| **SPECTRUM** | RAINBOW cycles colours; MONO uses one colour. |
| **Colour swatch** | Picks the MONO colour. |
| **[ TRANSMIT ]** | Writes the lighting. |

### ▓▒░ COUNTER-INTEL: privacy and safety
| Control | What it does |
|---|---|
| **[ SNIFF 15s ]** | Listens on the keyboard's hidden vendor channels while you type. If key data appears there, the analog key-travel stream is on, and any program can read it. |
| **[ KILL STREAM ]** | Sends "stream off" (`0x1B 00`) to close that side channel. |
| **[ BACKUP ]** | Saves keys, Fn layers, magnetic settings, lighting, polling and options to a readable `.txt` file. |
| **[ RESTORE ]** | Writes a backup back. Refuses a backup taken from a different model. |
| **[ DRY RUN ]** | When on, nothing is sent; the exact packets are printed in the terminal instead. |

### Terminal, INFO line, scroller
- The **terminal** logs every action.
- The **INFO** line explains whatever is under the mouse.
- The **scroller** is greetz.

## Safety nets
- Linking and every read are read-only.
- The first real write of a session saves an automatic backup to `backups\` next to `CHUM.exe`.
- Values are range-checked; only the selected keys change; every travel write is verified by reading it back.
- **Per-model limits:**
  - YC500 boards are read-only.
  - 12 boards that store the top dead zone differently get no top-dead-zone writes.
  - 2 boards whose vendor uses custom lighting or polling commands get no writes for those.

## Supported boards
526 magnetic boards from the GearHub/qmk.top catalogue:
- 495 on the standard protocol
- 12 with a 16-bit top dead zone
- 19 on the YC500 chip (read-only)

The full list, with flags, is in `data/models.txt`. The USB PID is shared by hundreds of models, so CHUM goes by the **model ID** the keyboard reports.

## Command line
```
chum-cli list | info | keys | mag [--keys SPEC] | backup FILE | privacy [--seconds N] [--show]
chum-cli actuation 1.2 --keys all --apply
chum-cli rt on --press 0.15 --release 0.20 --keys WASD --apply
chum-cli rate 1000 --apply
chum-cli light Wave --bright 3 --speed 2 --color 2E9BFF --apply
chum-cli restore FILE --apply
```
Without `--apply`, every change is a dry run that prints the packets.

## Build
`./build.sh` uses mingw-w64 on Linux or MSYS2 on Windows. Host-side tests run against a simulated keyboard:
`gcc tests/test.c tests/mock_kb.c src/app.c src/ry.c -lm -o test && ./test`

The art is regenerated by `tools/make_art.py` (the manual drawing goes through a marble and glitch filter) and `tools/make_logo.py` (chrome wordmark and icon).
