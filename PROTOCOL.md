# RY5088 magnetic keyboard protocol (as used by GearHub / qmk.top v4)

Source: chunk `280dfce7.js` (base class), `98b2285b.js` (X98HE subclass) and the transport in `index.b74aff06.js`.

## Transport
- HID **feature report**, report ID 0, 64 bytes, on the collection with UsagePage `0xFFFF`, Usage `0x02` (USB `MI_02`).
- **GET** commands: send the feature report, wait about 10 ms, then read the feature report. The response has no report-ID byte.
- **Checksum:**
  - Pad the packet to at least 9 bytes, then add the checksum.
  - "Bit7": `b[7] = 0xFF - (sum(b[0..6]) & 0xFF)`. Used by everything except lighting.
  - "Bit8": `b[8] = 0xFF - (sum(b[0..7]) & 0xFF)`. Used by `SET_LEDPARAM` only.
- After every SET, the vendor waits 100 ms ("vendorSleep").

## Identity
- `8F` → `r[0]=8F`, `r[1..4]` = model ID (u32 LE), `r[7..8]` = USB firmware version (u16 LE), `r[11]==1` means light sync is supported.
- `80` → RF version in `r[1..2]`.
- `E6` → feature list. `r[1]==0xAA` means it's supported; `r[2]` is precision (0 = 0.01 mm, 1 = 0.005 mm, 2 = 0.001 mm); `r[3]` is gamepad mode.
- **Legacy units per mm** (no feature list; v = RF version, or USB version if RF is 0):
  - v < 0x300 → 10
  - 0x300 ≤ v < 0x500 → 100
  - v ≥ 0x500 → 200

## Settings
| cmd | layout |
|---|---|
| `01` | factory reset |
| `03 00 code` / `83`→`r[2]` | polling: 0 = 8k, 1 = 4k, 2 = 2k, 3 = 1k, 4 = 500, 5 = 250, 6 = 125 Hz |
| `04 p` / `84`→`r[1]` | active profile 0-3 |
| `06 v` / `86`→`r[1]` | debounce |
| `07 mode 4-speed bright opt<<4\|flag R G B` (Bit8) / `87` | lighting: mode 0-25, speed 0-4, brightness 0-4; X98HE flag 7 = rainbow, 8 = custom colour; white is sent as `FA FF FA` |
| `09 os fnIndex antiMistouch RTstab/25 wasdSwap` / `89` | keyboard options (os: 0 = Windows, 1 = macOS, 2 = iOS, 3 = Android) |
| `11 .. [8..15]=u16 bt,24g,deepBt,deep24g` / `91` | sleep timers in seconds |
| `1B on` | analog key-travel stream on/off |
| `1C on` / `1E on` | calibration: minimum / maximum travel |

## Key matrix
- 128 positions × 4 bytes per entry; the 4 bytes are the action.
- **Read:** `8A layer FF chunk son` for chunks 0-7, 64 raw bytes each.
- **Write the whole matrix:** `0A layer FF chunk len last son cs` + 56 bytes of data, in 10 chunks.
- **Write one key:** `0A layer pos 0 0 1 son cs a b c d`.
- **Action bytes:**
  - `00 mods key key2`: normal key or combo; mods is the HID modifier bitmask.
  - `01 00 F0..F8 xx`: mouse.
  - `03 00 lo hi`: consumer usage.
  - `09 type macroIdx 00`: macro.
  - `0A 01 00 00`: Fn.
  - `16 n key 00`: snap-tap.
  - `18 key key2 time/10`: mod-tap.
- **Fn layer:** `90 fnsys layer FF chunk` to read, `10 fnsys layer pos ...` to write one key.

## Magnetic switches (`65` set / `E5` get)
- **Read:** `E5 op 01 chunk`, 4 chunks for 2-byte values or 2 chunks for 1-byte values. The response is raw data.
- **Write all keys:** `65 op 01 chunk last 0 0 cs` + 56 bytes of data.
- **Write one key:** `65 op 00 pos last 0 0 cs` + value.
- Travel values are mm × units-per-mm, as u16 LE.

| op | per-key | meaning |
|---|---|---|
| 0 | u16 | actuation |
| 1 | u16 | release |
| 2 / 3 | u16 | rapid-trigger press / release sensitivity |
| 4 | u16 | DKS start travel |
| 5 | u8 | mod-tap hold time / 10 ms |
| 6 | u16 | bottom dead zone |
| 7 | u8 | mode: bit 7 = RT on; low bits: 0 normal, 2 DKS, 3 mod-tap, 4 toggle-hold, 5 toggle, 7 snap |
| 8 | 4 bytes | DKS trigger modes (single-key form) |
| 9 | u8 | snap-tap partner position |
| 251 | u8 | top dead zone |
| 252 | u8 | switch type (0 Gateron, 1 Magnetic Jade, 2 Jade Pro, ...) |
| 254 | u16 | live travel (calibration screen) |
