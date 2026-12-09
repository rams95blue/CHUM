# CHUM release notes

Changes since the last published release, **v1.2.0**. Versions 1.3 to 1.7 were never published on their own, so **v1.8.0** includes all of them.

---

## v1.8.0

### Header
- The CHUM wordmark moved to the **right** side of the header, under the window buttons. The blue accent bar under it is gone.
- The logo glitch is now **analog**, not chromatic. It has a faint film grain at all times, and its bursts bring heavier grain, a few pixels of tracking jitter, brightness flicker and a rolling dark band. Colour split survives only as a rare, faint 1-px ghost.
- New **live music meter** in the middle of the header: eight segmented columns (BASS, HATS, DRUM, CHRD, PAD, LEAD, FEED, SONR) and a beat lamp, driven by the real mixer output.
- The link status, target, ID line and the ESTABLISH LINK / CUT THE LINE button moved to the left. The ID line now includes the support level.

### Music and sound, redone from scratch
- New original score, **"Depth Charge"**: D major, 136 BPM, 16 bars, in the old-school keygen / tracker style. It has a resonant filter bass with slides and accents, a PWM lead with vibrato and a dotted echo, chip chords, an FM bell, a pad, noise drums, a feeding layer and a sonar-ping layer.
- Every interface sound and sting was re-synthesised to match the new score. Notes in KEY TEST are in D major pentatonic.
- The music **glitch is now rare**. It needs a big logo burst, passes a further 1-in-4 roll, has a one-minute cooldown, and is capped at 160 ms with a short fade.
- The master level is slightly higher and goes through a soft clip, so nothing clips.

### Backdrop that follows the music and the context
- The copper bars and underwater light shafts **pulse with the drums**.
- When the score plays its sonar ping while linked, a **sonar ring rolls out from the fin** in the background.
- Every main action now has an **animation that mirrors its sound**:
  - **SNIFF:** a radar scope over the key map, with range rings, a rotating sweep, ping rings timed to the sound's two echoes, and keys blipping as contacts.
  - **READ BACK:** a scan line sweeps the map.
  - **INJECT:** current runs around the map frame, then discharges.
  - **TRANSMIT:** a colour wave washes across the keys.
  - **KILL STREAM:** a lightning bolt across the header and a white flash.
  - **BACKUP:** a frame closes in with "BACKUP SAVED".
  - **RESTORE:** VHS rewind streaks.
  - **Write OK:** a green ripple.
  - **Key swap:** an amber arc between the two swapped keys.
  - **Failed write:** the map shakes and flashes red.
  - **KEY TEST press:** a ripple from that key.

---

## v1.7.0 (unpublished, included)
- **Themed popups.** Write confirmations, the remap prompt, the colour picker (swatch grid or `#RRGGBB`), the right-click and LAYOUT menus and the README.NFO window all use the current theme. Only the Windows file Open/Save dialogs stay native.
- **Every button makes a sound.** These include the throw for ESTABLISH LINK, a sonar ping for SNIFF, a charge-up for INJECT, a scan for READ BACK, a modem chirp for TRANSMIT, a zap for KILL STREAM, a chime or rewind for BACKUP / RESTORE, up and down for toggles, pitch steps for cyclers and sliders, and a pluck for picking and dropping keys.
- **3-state sound button:** music + sounds (default, 25%) → sounds only → silent.
- The music reacts to focus: it is muffled and quieter when CHUM is not in front or a prompt is open.
- Quitting plays a power-down before the window closes.
- The scroller, NFO and version info are now generic: no author credits. The copyright field reads "CHUM contributors".

## v1.6.0 (unpublished, included)
- The score was rearranged in the keygen / cracktro style, with a pulse lead, tracker arpeggios, a pumping bass and chip drums.

## v1.5.0 (unpublished, included)
- **Adaptive music.** The score is split into layers that fade in and out with what is happening: dry while offline, underwater (filtered, wobbling, bubbles) once linked, saturated and throbbing in time with the red pulse while a write is going out. Layer changes land on the beat.
- **Clean vector key map.** It replaces the scanned manual art, with rounded keycaps, actuation bars, RT tags, amber remap tags and a picked-key pulse.
- **TUNE / REMAP / TEST tabs** under the map, each with its own buttons, so it is clear what a click does.
- **REMAP is easier to use:** click one key then another to swap them, or drag one onto the other. Right-click opens the remap menu.
- New minimal, bold CHUM wordmark (Montserrat 900) with the glitch kept.
- **"Any layout" slash:** a **KP/** preset makes the ABNT2 slash key type `/` under any Windows layout (US, ABNT2 or anything else). Also available on the command line as `abnt2 --any`.

## v1.4.0 (unpublished, included)
- **KEY TEST mode:** press keys on the board and see them light up on the map, to check every switch and every remap.

## v1.3.0 (unpublished, included)
- **Single-key remap.** Any key can send any other key or modifier combination, written to the keyboard itself, so it works on any PC without CHUM running.
- **Key swap.** Swap any two keys, for example O ↔ P. Keys are always named by their physical position, so names stay correct after a swap.
- **ABNT2 presets** for ANSI boards, which put the Portuguese (Brazil) `/ ?` and `\ |` keys where you want them. There is an **AltGr** variant.
- **Reset keys** restores the default key map for a layer.
- New command line options: `swap`, `remap`, `remaps` (list the current remaps), `reset-keys`, `abnt2 [--altgr|--any]`. As always, nothing is written without `--apply`.

---

### Unchanged in every version
There's no installer, network code, telemetry, updater, autostart, background process or firmware flashing. Both executables are static and import only Windows' own DLLs.
