# Privacy and safety report: X98 / X98HE software, qmk.top web driver, RY5088 keyboard

Method: static reverse engineering only (installer unpacked, PE imports and strings, x86 disassembly; web driver JavaScript read in a browser **without** connecting the keyboard). Date: 27 Nov 2026.

## 0. Your keyboard is not the one the X98 software was made for

| | Stock "ATTACK SHARK X98 SOFT" 1.0.4.2 | Your keyboard (USBDeview) |
|---|---|---|
| USB VID | 0x1A2C | **0x3151** |
| PID | A034 (wired), 8FFF (2.4 G dongle) | **5029** |
| Controller / protocol | SinoWealth-style, `AA 55 CC 33` output reports | Rongyuan **RY5088**, 64-byte feature reports with checksum |

The X98 software hard-codes 1A2C in `config.xml`, so it can't even see your board. That's the "software problem" in the Reddit thread. The qmk.top catalogue lists the **X98HE as model ID 2964 (PID 5030)**. Your board reports PID 5029, a generic PID shared by 156 models in that catalogue, so the real model is decided by the ID the firmware returns. Run `chum-cli info` to see it.

## 1. Stock X98 software (DeviceDriver.exe, MFC, x86)

- **Autostart:** writes the `SOFTWARE\Microsoft\Windows\CurrentVersion\Run` key ("Auto Run" option).
- **Downloads and runs executables:**
  - WinINet fetches from `https://upgrade-1318931438.cos.ap-beijing.myqcloud.com/keyboard-SF09/034/` (a Tencent Cloud bucket in Beijing).
  - File names it fetches: `FirmwareUpdateTool-%s.zip/.exe`, `DongleFirmwareUpdateTool-%s.exe` and `Keyboard-Software-%s.exe`.
  - It launches them with `CreateProcessW`. I didn't trace whether it checks a signature first.
- **System-wide keyboard hook:**
  - It calls `SetWindowsHookExW`, `RegisterRawInputDevices` and `keybd_event`.
  - These serve macro recording and the "disable Win key / Alt+F4 / Alt+Tab" options.
  - It also means the app sees every keystroke on the machine while it runs. I found no code that uploads keystrokes, but I didn't review every path.
- **Other:**
  - It probes a virtual HID filter driver (`\\.\vhidflt`, `HID#vhidev`).
  - It stores settings in an SQLite database built with wxsqlite3, which supports encryption.
  - It ships `mfc140u`, `msvcp140` and `vcruntime140` DLLs next to the exe.

## 2. qmk.top / GearHub web driver

- **How it works:** a web app that talks to the keyboard through WebHID, so the browser asks permission per device. The X98HE is handled by the older `/v4/` driver.
- **Analytics:** the `/v4/` page loads **Baidu Tongji analytics** (`hm.baidu.com/hm.js?f016b9d26801b60f3340c7bf5fff2126`). That's a page-view tracker: it sees your IP, browser and visit. The newer main page had no tracker.
- **Network calls made by the code:**
  - Firmware check: `POST https://api2.rongyuan.tech:3816/api/v2/get_fw_version` with `{dev_id}`, which is the model ID, not a per-unit ID.
  - Firmware download: `https://api2.rongyuan.tech:3816/download/...`
  - App version check: `get_app_version`.
  - Optional account (email, password, gender) on `api2.qmk.top:3814` / `api.rongyuan.tech:3814`.
  - Community lighting gallery (login required) on `:3816`.
  - AI lighting generator at `aidshk.qmk.top`, only when you use it. It sends brand, model, your prompt and the grid size. The JavaScript it gets back is run with `new Function`, behind a keyword blocklist.
- **Local helper app:** if you install the vendor's native **iot_manager** (offered from `news.rongyuan.tech`), the page talks to it on `127.0.0.1:3838/3850/6015`. That helper gives the web page raw HID access and reads CPU, GPU and motherboard sensors. **You don't need it. Don't install it.**
- **Other:** settings are cached in browser localStorage. There's a promo banner for the Leigod game accelerator.

## 3. The keyboard itself (RY5088 firmware, from the protocol)

- **No per-unit identifier:** the USB serial number is empty, and the "device ID" is a model number (2964 for the X98HE).
- **Analog key-travel side channel:**
  - Command `0x1B 01` makes the board stream live key-travel data on its vendor HID channel. `GET 0xE5 / op 254` returns live travel for every key on demand.
  - Any program on the PC can open that channel without admin rights, so in effect it can see which keys are pressed, outside the normal keyboard path that anti-keylogger tools watch.
  - Whether the stream is on by default is unknown. `chum-cli privacy` listens and tells you, and `chum-cli privacy --stream-off --apply` turns it off.
- **Unauthenticated firmware updates:**
  - The update path (`7F 55 AA 55 AA` boot command, then data) uses only a checksum.
  - Any local software can reflash the keyboard. That's typical for this class of device.
  - CHUM contains **no firmware-update code at all**.
- **Onboard macros:** the board can store macros that type on their own. That's a normal feature, but a backup shows what's stored.
- **No system telemetry for your model:** the system-info push (`0x22`: CPU, RAM, disk and network figures) is only used by models with a screen. The X98HE has none.

## 4. What CHUM does differently

- **Nothing outside the keyboard:**
  - It imports only `HID.DLL`, `SETUPAPI.dll`, `KERNEL32.dll` and `msvcrt.dll`; the GUI also uses `USER32`, `GDI32`, `MSIMG32`, `comdlg32` and `WINMM` (for the optional built-in music), all of them Windows components.
  - No network API, no process launching, no registry writes, no hooks, no installer, no background process, no firmware flashing.
- **Read-only by default:** linking only reads. Every change is a **dry run** unless you pass `--apply` (CLI) or confirm (GUI).
- **Automatic backup:** written before the first real write of each session, to a text file you can read.
- **Read-modify-write:** only the keys you select change, and values are checked against safe ranges and verified by read-back.
