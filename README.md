# CHUM v1.9.0
<p align="center">
  <img src="docs/1.png">
  <img src="docs/2.png">
  <img src="docs/3.png">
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
- **Layout:** link status, target and the **P1-P4 profile buttons** on the left, the **live music meter** in the middle, the CHUM wordmark on the right under the window buttons.
- **P1 P2 P3 P4:** the keyboard's four onboard profiles, each with its own key map. The lit one is active, and remaps go to it. An amber dot marks a profile with ABNT2 keys and a cyan dot a remapped one. Click one to switch the keyboard to it. `PROFILES :: AUTO` means CHUM is following the Windows layout (see the REMAP section).
- **CHUM wordmark:** flat, bold, with a faint film grain. Now and then it hits analog trouble: heavier grain, a few pixels of tracking jitter, brightness flicker and a rolling dark band. Bursts come faster while the shark is feeding.
- **Music meter:** eight segmented columns, one per layer of the score (BASS, HATS, DRUM, CHRD, PAD, LEAD, FEED, SONR), plus a beat lamp. You can watch the arrangement change as you link, write, switch tabs or test keys.
- **The tank (the background tells you the link state):**

  | Colour | Status line | Meaning |
  |---|---|---|
  | Blue: starfield and copper bars | `OFFLINE` | No keyboard linked. |
  | Teal and underwater: light shafts, bubbles, a fin on the surface | `CHUM IN THE WATER` | Link is up. The bait drops in when the link starts. So far, everything has only been read. The fin is curious: hover the water in the header and it drifts toward your cursor. |
  | Red: blood clouds | `SHARK FEEDING` | A write is going to the keyboard right now (inject, transmit, kill stream, restore, a remap or a profile change). The shark thrashes at the surface throwing spray, then dives: its silhouette darts under the water and across the key map, biting chunks of chum. When the write is done it swims back up and becomes the fin again; it has eaten most of the chum, but the blood stays. A failed write spooks it and it bolts. |
  | Pale red | `PHANTOM FEED (DRY)` | The same write, but simulated in dry-run mode. |

- **[ ESTABLISH LINK ] / [ CUT THE LINE ]:**
  - Finds the keyboard on USB and **reads** everything; nothing is written.
  - The header then shows the model, its ID, the firmware version, the travel resolution, and a support level:
    - **SUPPORTED:** standard RY5088 protocol, full read/write.
    - **GENERIC:** the ID isn't in the catalogue; the standard protocol is used.
    - **READ-ONLY:** YC500-chip boards, where CHUM never writes.
  - Once linked, the button becomes **[ CUT THE LINE ]**. It closes the USB channel and the tank goes back to blue. Nothing is written.
- **[?]:** README.NFO, the full guide.
- **[♫]:** sound. Click to cycle **music + interface sounds** (default, 25% volume) → **sounds only** → **silent**. Everything is synthesised in code at startup: no files, no samples, no network.
  - **The tune, "Depth Charge",** is an original D-major piece at 136 BPM in the old-school tracker / keygen style. It has a resonant filter bass with slides and accents, a PWM pulse lead with vibrato and a dotted echo, chip chords, an FM bell, a pad, noise drums and a sonar ping layer.
  - **It plays what the screen shows:**

  | On screen | In your ears |
  |---|---|
  | Offline: blue, starfield | Dry, bright cracktro intro. |
  | Link up: the bait hits the water | A splash, a burst of bubbles, the upward "cracked!" arp, then the full band. |
  | Linked: teal, underwater | The whole mix goes **underwater**: a slowly sweeping low-pass, a wobbling chorus, and bubbles blooping up through it. |
  | Writing: red, the shark feeds | A bite (snap, thud, crunch), then the chip band drops out for a **djent / math-rock riff**: drop-D palm-muted chugs grouped in 7s against the 4/4 snare, the kick locked to every chug, a china cymbal, a tapped arpeggio in groups of 5 on top, and a stop-start break every 4 bars. It stays for about 2.5 s after the write so you hear it. The mix saturates and **throbs with the red pulse**. |
  | A big logo glitch (rare, at most once a minute) | A short stutter. |
  | The score's sonar ping | A sonar ring rolls out from the fin in the background. |
  | Drums on the beat | The copper bars and light shafts pulse with them. |
  | REMAP tab | Bells and bass, tiptoeing. |
  | TEST tab | A quiet bed; **every key you press plays a note** in key. |
  | Write OK / swap / failed | Two bleeps / a blip-blop / a buzzy "access denied" drop. |
  | Cut the line / quit | A power-down dive while the water drains. |
  | CHUM not focused, or a prompt open | Muffled and quieter. |

  - **Every button has its own sound, and the actions have a matching animation:**

  | Button | Sound | On screen |
  |---|---|---|
  | ESTABLISH LINK | The throw (whoosh). | The bait drops into the water. |
  | SNIFF | A sonar ping with two echoes. | A radar scope over the key map: range rings, a rotating sweep, ping rings in time with the echoes, and keys blipping as contacts. |
  | INJECT | A charge-up. | Current runs around the map's frame, then discharges. |
  | READ BACK | A scan. | A scan line sweeps down; keys flash as it passes. |
  | TRANSMIT | A modem chirp. | A colour wave washes across the keys. |
  | KILL STREAM | A zap. | A lightning bolt across the header and a white flash. |
  | BACKUP / RESTORE | A save chime / a rewind. | A frame closes in with "BACKUP SAVED" / VHS rewind streaks. |
  | Write OK / swap / failed | Two bleeps / a blip-blop / an "access denied" drop. | A green ripple / an amber arc between the two swapped keys / the map shakes and flashes red. |
  | Key press in TEST | A note. | A ripple from that key. |
  | Toggles | Up / down. | |
  | Cyclers and sliders | Step in pitch. | |
  | Tabs | A tab blip. | |
  | Picking and dropping keys in REMAP | A pluck up / a pluck down. | |

  Layer changes land on the beat, so the music never cuts mid-phrase.

- **Popups use the theme too.** The write confirmations, the remap prompt, the colour picker (a swatch grid, or type `#RRGGBB`), the right-click and LAYOUT menus and the README.NFO window all follow the current colours. Only the Windows file Open/Save dialogs for BACKUP / RESTORE stay native.
- **[_] [X]:** minimise and quit. Drag the window by the header.

### ▓▒░ KEY MAP
- **What it shows:** a clean drawing of your keyboard, keycap by keycap, in the current theme colours.
  - The X98HE uses the key positions from its user manual.
  - Any other board is laid out from the key matrix read off the board itself, with real widths (Space, Shift, Enter...).
  - If the key matrix can't be read, a plain matrix grid is shown.
- **Three tabs under the map decide what clicking does.** The strip at the bottom of the map always says what to do next.

  | Tab | Clicking a key... | Buttons |
  |---|---|---|
  | **TUNE** (default) | selects it for ACTUATION / RAPID TRIGGER | ALL / WASD / NONE / INVERT |
  | **REMAP** | picks it; clicking a second key **swaps** them. You can also **drag** one key onto another. | REMAP TO... / DISABLE / RESET KEY / RESET ALL / UNDO / LAYOUT > |
  | **TEST** | nothing, just type | CLEAR |

- **Right-click** any key in any tab for the full remap menu.
- **Markings:**
  - The **bar** under a key shows its actuation depth (longer = deeper).
  - An **RT** tag means rapid trigger is on for that key.
  - An **amber tag** (→P, →/?, →OFF…) means the key has been remapped and now types something other than its printed legend. The map label counts the remapped keys.
  - **Hover** a key to see its actuation, release, rapid-trigger values and dead zone on the INFO line.
- **Nothing selected means changes go to ALL keys.**

### ▓▒░ REMAP: the REMAP tab, or right-click any key
Remaps go to the keyboard's own memory for the **active profile**, so they work in every app and on every PC, with no software running. Key names always mean the key **as printed**, even after you've remapped it (swap O and P, and "O" is still the key with O printed on it).

**Any key can be swapped with, or remapped to, any other key, combo or code.** ABNT2 is just one preset. Some examples:
- Swap O ↔ P.
- Caps Lock → LCtrl.
- Disable the Win key.
- Esc ↔ the backtick key.
- RAlt → Menu.
- A key → `LCtrl+LShift+Esc`.

**Swap two keys:** open the **REMAP** tab, click the first key (it turns amber and pulses), then click the second. Or drag the first key onto the second. The two trade places at once; **UNDO** puts them back.

**Change one key:** pick it, then use the buttons:
- **REMAP TO...** opens a prompt where you type the target.
- **DISABLE** makes the key send nothing.
- **RESET KEY** puts it back to its printed legend.
- **LAYOUT >** holds the ABNT2 and any-layout presets.

The same actions are on the right-click menu:

| Menu item | What it does |
|---|---|
| **Remap to...** | Opens a prompt. Type what the key should send: `P`, `LCtrl+C`, `Esc`, `Intl1`, `Fn`, `disable` or a raw code like `0x87`. ENTER writes it, ESC cancels. |
| **Swap with...** | Switches to the REMAP tab with this key picked. Click (or drop onto) a second key and the two trade places. Click the picked key again to drop it. |
| **Disable this key** | The key sends nothing. |
| **ABNT2 ›** | Fixes for an ANSI board used with the Windows layout **Portuguese (Brazil ABNT2)**. See below. |
| **Reset this key / Reset ALL** | Puts keys back to the factory layout. Needs a known factory layout, so it works on the X98HE. Other boards can use RESTORE. |
| **List remaps** | Prints every key that no longer types its legend to the terminal. |
| **Undo last ...** | Puts back the keys the last remap, swap or reset changed. One level of undo. |

Safety:
- An automatic backup is written before the first real change.
- Every write is read back to verify it landed.
- **DRY RUN** simulates the change without writing.
- CHUM won't remap the last **Fn** key without asking, because that would lose every Fn shortcut.

**ABNT2 on an ANSI keyboard.** With the Windows layout set to Portuguese (Brazil ABNT2), an ANSI board has two problems:
- The printed `/` key types `;`.
- There is no key at all for `/ ?` or `\ |`, because ABNT2 boards have two extra keys that ANSI boards lack.

The ABNT2 submenu fixes this one key at a time:

| ABNT2 item | Sends | Result with ABNT2 active |
|---|---|---|
| types `/ ?` | `Intl1` (0x87) | `/`, and `?` with Shift. This is the "Quick fix" for the printed `/` key. |
| types `/` | `RAlt+Q` (AltGr+Q) | `/` only. Use this if your firmware ignores Intl1 and the key goes dead. |
| types `\ \|` | `NonUSBackslash` (0x64) | `\`, and `\|` with Shift. |
| types `; :` | the ANSI slash code (0x38) | `;`, and `:` with Shift. Put it on a key you don't need, such as Scroll Lock. |

The numpad `/` always types `/` in any layout.

**Why a key can't change with the Windows layout.** A keyboard never sends characters. It sends key *codes*, and Windows turns each code into a character using the layout you selected. So:
- `Intl1` (0x87) types `/ ?` under ABNT2, but the US / ANSI layout maps that code to nothing, so the key looks blank.
- The keyboard can't know which layout Windows is using; nothing tells it.

What you can do:

| Option | Result | Trade-off |
|---|---|---|
| **LAYOUT > "types / in ANY layout"** (sends the **numpad slash**, `KP/`) | `/` under ABNT2, US, US-Intl and every other layout. | Shift+key won't give `?`. |
| **ABNT2 on its own profile** (LAYOUT > PROFILES) | One profile stays ANSI, a copy gets the ABNT2 fixes. Switch with **P1-P4**, or turn on **Follow the Windows layout** and CHUM switches for you. | Auto-switching works only while CHUM is open. |
| **Stay on ABNT2 in Windows** | Use the Intl1 fix plus a spare key for `; :`. | Needs Windows on ABNT2. |

**Profiles: one per Windows layout.** The keyboard stores four key maps (P1-P4). In **REMAP › LAYOUT >**, under **PROFILES**:

| Item | What it does |
|---|---|
| **ABNT2 on its own profile ›** | Pick a target profile. It gets a copy of the active profile plus the ABNT2 fix (the printed `/` sends Intl1). The active profile stays as it is, for US / ANSI. |
| **Copy this profile ›** | Copies the active key map onto another profile. |
| **Follow the Windows layout** | While CHUM is open, it watches the layout of the window you're typing in. A layout with the ABNT2 key (Portuguese - Brazil) switches the keyboard to the ABNT2 profile; any other layout switches it back. Picking a profile by hand turns this off. Nothing is installed and nothing runs after you quit. |

**The heads-up.** When you put Intl1 or AltGr+Q on a key of a profile that has no ABNT2 keys yet, CHUM warns you first: under US / ANSI that key will type **nothing**. You can **APPLY HERE**, send it to **OWN PROFILE** (a stock profile gets a copy plus the fix, and this one stays ANSI), or cancel. On the map, a key that types nothing in your current Windows layout gets a **red, struck-out tag**, and hovering it says why.

### ▓▒░ TEST: check what every key really types
Open the **TEST** tab under the map, then type. For every key press, the INFO line shows the whole chain:

> printed **Slash** → sends **Intl1 (0x87)** → Windows typed **'/'**   [Portuguese (Brazil ABNT2)]

What you'll see:

| Mark | Meaning |
|---|---|
| Key lights up | Held down right now. A bubble rises from it. |
| Green tick | This key has reached Windows at least once. Sweep the whole board to find dead switches. The counter shows *N of M keys seen*. |
| Red **CH** tag | The key fired again within 25 ms of being released. This is possible **chatter**: raise DEBOUNCE or check the switch. |
| Terminal line | Logged for remapped keys and accent (dead) keys, e.g. `printed P -> sends O -> typed 'o'`. |

Limits:
- **Read-only.** Nothing is sent to the keyboard.
- **Focus only.** CHUM sees keys only while its window has focus. There's no system-wide keyboard hook, so the test pauses when you click away; click the map to resume.
- **Fn and media keys never show.** They're handled inside the keyboard and never reach Windows.

#### 5-minute hardware check (do this once after remapping)
1. In Windows, switch to the layout you actually use (for example Portuguese (Brazil ABNT2)), then link the keyboard.
2. Open the **REMAP** tab › **LAYOUT >** › **Quick fix for ABNT2** (or right-click the printed `/` key › ABNT2 › Quick fix).
3. Open the **TEST** tab and press `/`. The INFO line must say *typed '/'*. Press Shift+`/`: it must say *'?'*.
   - If the key gives nothing, your firmware ignores Intl1. Right-click › ABNT2 › **types /** (AltGr+Q).
4. In **REMAP**, click O then click P (or drag O onto P). In **TEST**, O and P must each type the other letter.
5. In **REMAP**, press **UNDO** (or **RESET ALL**). O and P type themselves again.
6. Sweep every key once and check every key gets a green tick, with no red CH tags.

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
chum-cli profiles                       # what each of the 4 onboard profiles holds
chum-cli abnt2-profile 2 --apply        # copy the active profile to P2 + ABNT2 '/' fix; the active one stays ANSI
chum-cli profile 2 --apply              # switch the keyboard to P2
chum-cli copy-profile 1 3 --apply
```
Without `--apply`, every change is a dry run that prints the packets.

## Build
`./build.sh` uses mingw-w64 on Linux or MSYS2 on Windows. Host-side tests run against a simulated keyboard:
`gcc tests/test.c tests/mock_kb.c src/app.c src/ry.c -lm -o test && ./test`

`tools/make_art.py` extracts the X98HE key positions from the manual (`src/kbart_map.h`), and `tools/make_logo.py` makes the wordmark and icon. `tests/music_demo.c` renders a scripted session through the adaptive mixer to a WAV.
