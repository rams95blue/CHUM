   ██████╗██╗  ██╗██╗   ██╗███╗   ███╗
  ██╔════╝██║  ██║██║   ██║████╗ ████║
  ██║     ███████║██║   ██║██╔████╔██║
  ██║     ██╔══██║██║   ██║██║╚██╔╝██║
  ╚██████╗██║  ██║╚██████╔╝██║ ╚═╝ ██║
   ╚═════╝╚═╝  ╚═╝ ╚═════╝ ╚═╝     ╚═╝

        C H U M   v1.9   ::   magnetic switch trainer for RY5088 keyboards
        ─────────────────────────────────────────────────────────────────
        chum (n.): the bloody bait thrown in the water to pull sharks in.
        this one is for the Attack Shark crowd... and 500+ other boards.

╔══════════════════════════════════════════════════════════════════════════╗
║  WHAT IT IS                                                              ║
╚══════════════════════════════════════════════════════════════════════════╝
 An offline replacement for the qmk.top web driver and the stock X98 tool.
 It talks to the keyboard directly over USB using the same commands the
 vendor driver uses, and nothing else. No network, no installer, no updater,
 no autostart, no background process, no firmware flashing.

╔══════════════════════════════════════════════════════════════════════════╗
║  QUICK START                                                             ║
╚══════════════════════════════════════════════════════════════════════════╝
 1. Plug the keyboard in with the USB cable (wired mode).
 2. Press [ ESTABLISH LINK ]. CHUM finds the board and READS its settings.
    The header shows the model it detected and whether it is supported.
    The same button then turns into [ CUT THE LINE ] to disconnect.
 3. Optional: [ BACKUP ] to keep a copy of how the board is set right now.
 4. Pick keys on the KEY MAP, change values, press [ INJECT ].
 5. Hover anything: the INFO line at the bottom explains it.

╔══════════════════════════════════════════════════════════════════════════╗
║  ▓▒░ THE TANK   (what the colours mean)                                  ║
╚══════════════════════════════════════════════════════════════════════════╝
 BLUE .......... OFFLINE. no keyboard linked. starfield + copper bars.
 TEAL .......... CHUM IN THE WATER. link is up: the bait is thrown in, the
                 screen goes underwater (light shafts, bubbles, a fin on
                 the surface - it drifts toward your cursor). everything
                 so far was read-only.
 RED ........... SHARK FEEDING. a write is going to the keyboard right now
                 (inject, transmit, kill stream, restore). a paler red,
                 PHANTOM FEED, means the write is a DRY RUN simulation.
                 the shark thrashes at the surface, then dives: its
                 silhouette hunts the chum under the water and across the
                 map. when the write is done it rises back to the fin; most
                 of the chum is eaten, the blood stays. a failed write
                 spooks it.
 [ CUT THE LINE ] closes the USB channel; the water clears back to blue.
 SOUND [♫] ..... music + sounds (default, 25%) -> sounds only -> silent.
                 the tune, "Depth Charge", plays what the screen shows:
                 dry cracktro while offline, UNDERWATER (filtered,
                 wobbling, bubbles) once linked, and a djent / math-rock
                 riff while a write feeds the shark: drop-D chugs in 7s
                 over 4/4, tapping in 5s, a stop-start break every 4 bars.
                 the meter in the middle of the header shows each layer
                 of the score, live.
                 every button has a sound AND an animation: SNIFF puts a
                 sonar scope on the map, READ BACK scans it, a swap
                 draws an arc, a failed write shakes it. TEST keys play
                 notes. a rare big logo glitch makes the music stutter.
                 the note button in the top bar toggles it.

╔══════════════════════════════════════════════════════════════════════════╗
║  ▓▒░ KEY MAP                                                             ║
╚══════════════════════════════════════════════════════════════════════════╝
 The X98HE is drawn from its own user manual (lightly glitched, legible).
 Any other board gets its own art GENERATED FROM ITS PART NUMBER: the model
 id seeds the marble pattern, colour and glitch bands, and the keys are laid
 out from the key matrix read off the board. Same board = same art.
 If the key matrix cannot be read, a plain matrix grid is shown instead.
   tabs under the map decide what a click does:
     TUNE ......... click = select keys for ACTUATION / RT
     REMAP ........ click a key, then another = SWAP them (or drag one
                    onto the other). buttons change the picked key
     TEST ......... type: keys light up, INFO shows what Windows typed
   right-click .... the full remap menu, in any tab
   ALL / WASD / NONE / INVERT ... quick selections
   bar under a key  how deep its actuation point is (longer = deeper)
   RT tag ......... rapid trigger is ON for that key
   amber tag ...... key is REMAPPED: shows what it types now (->P, ->/?)
   hover .......... shows that key's actuation, release, RT and dead zone
 Nothing selected = changes apply to ALL keys.

╔══════════════════════════════════════════════════════════════════════════╗
║  ▓▒░ TEST   (tab under the map)                                          ║
╚══════════════════════════════════════════════════════════════════════════╝
 Press keys: the INFO line shows  printed key -> code sent -> what Windows
 typed  with your current Windows layout. READ-ONLY, sees keys only while
 CHUM has focus (no keyboard hook). Fn / media keys never reach Windows.
   lit key ....... held down now
   green tick .... reached Windows at least once (sweep to find dead keys)
   red CH ........ fired again <25 ms after release: possible chatter
 5-minute check after an ABNT2 fix: press '/' -> must type '/', Shift -> '?'.
 Nothing? the firmware ignores Intl1: right-click > ABNT2 > types / (AltGr+Q).

╔══════════════════════════════════════════════════════════════════════════╗
║  ▓▒░ REMAP   (right-click any key)                                       ║
╚══════════════════════════════════════════════════════════════════════════╝
 Written to the keyboard itself (active profile): works on any PC, no app.
 ANY key can be swapped or remapped to ANY key / combo - ABNT2 is a preset.
 Names always mean the PRINTED key, even after a remap.
   Remap to... ... type the target: P  LCtrl+C  Esc  Intl1  Fn  disable  0x87
   Swap with... .. the key pulses; click a 2nd key and they trade places
                   (O <-> P). right-click or click it again = cancel
   Disable ....... the key sends nothing
   ABNT2 > ....... Windows layout "Portuguese (Brazil ABNT2)" on an ANSI board:
       types / ?   sends Intl1 0x87       (Quick fix = the printed '/' key)
       types /     sends AltGr+Q          (if your firmware ignores Intl1)
       types \ |   sends NonUSBackslash   (ABNT2 has an extra key for it)
       types ; :   sends the ANSI '/' code (ABNT2 puts ';' there)
       types / in ANY layout   sends the NUMPAD slash: '/' in every layout
 Why not one key per layout? the keyboard sends key CODES; Windows picks the
 character from YOUR layout. Intl1 is '/?' in ABNT2 and blank in US.
 Use the any-layout '/', or keep ABNT2 on its own PROFILE (below).
   LAYOUT > PROFILES: the keyboard stores 4 key maps (P1-P4 in the header,
     amber dot = has ABNT2 keys, cyan dot = remapped, click = switch)
     ABNT2 on its own profile .. copies this one + the '/' fix onto another
     Copy this profile ......... key map onto another profile
     Follow the Windows layout . while CHUM is open: Portuguese (Brazil)
                                 -> the ABNT2 profile, other -> back
   Putting Intl1 / AltGr+Q on a key warns first: in US/ANSI that key types
   NOTHING. A red struck-out tag on the map = blank in your layout now.
   Reset key / Reset ALL ... back to the factory layout (X98HE)
   List remaps ... prints every remapped key in the terminal
   Undo .......... puts back the keys the last remap/swap/reset changed
 Auto-backup before the first write, read-back verify after every write,
 DRY RUN simulates, and the last Fn key is never remapped without asking.

╔══════════════════════════════════════════════════════════════════════════╗
║  ▓▒░ MAGNETIC   (Hall-effect switch settings)                            ║
╚══════════════════════════════════════════════════════════════════════════╝
 ACTUATION ..... depth in mm where a keypress registers. 0.1 mm = hair
                 trigger, 2.0 mm ~ normal, up to 4.0 mm = very deliberate.
 RELEASE ....... depth where the key counts as released again (normal mode).
 RAPID TRIG .... ARMED = the key resets as soon as it starts moving up and
                 fires again as soon as it moves down, wherever it is in the
                 stroke. Lets you tap/strafe faster than fixed points allow.
 RT PRESS ...... with rapid trigger, how far DOWN the key must move to fire.
 RT REL ........ with rapid trigger, how far UP the key must move to reset.
                 Smaller numbers = more sensitive (0.1-0.3 mm is typical).
 POLL .......... reports per second to the PC: 8000/4000/2000/1000/500/250/
                 125 Hz. Higher = lower latency, more CPU. Right-click = back.
 [ INJECT ] .... sends ONLY the values you changed, to the selected keys.
                 Asks for confirmation, backs up first, then reads the values
                 back to verify they stuck.
 [ READ BACK ] . reloads everything from the keyboard (read-only).

╔══════════════════════════════════════════════════════════════════════════╗
║  ▓▒░ PHOTONS   (lighting stored on the keyboard)                         ║
╚══════════════════════════════════════════════════════════════════════════╝
 MODE .......... effect: Off, Static, Breath, Neon, Wave, Ripple, Raindrop,
                 Snake, Reactive, Converge, SineWave, Kaleidoscope, ...
 BRIGHT ........ 5 steps (click/drag the bar). Use mode Off for no light.
 SPEED ......... animation speed, 5 steps.
 SPECTRUM ...... RAINBOW = effect cycles colours, MONO = one colour.
 COLOUR ........ the MONO colour (Windows colour picker, blue presets).
 [ TRANSMIT ] .. writes the lighting to the keyboard.

╔══════════════════════════════════════════════════════════════════════════╗
║  ▓▒░ COUNTER-INTEL   (privacy & safety)                                  ║
╚══════════════════════════════════════════════════════════════════════════╝
 [ SNIFF 15s ] . listens on the keyboard's hidden vendor channels while you
                 type. If key data shows up there, something turned on the
                 analog key-travel stream (any program can read that stream).
 [ KILL STREAM ] sends "stream off" (0x1B 00) to close that side channel.
 [ BACKUP ] .... saves keys, Fn layers, magnetic settings, lighting, polling
                 and options to a readable .txt file. Read-only.
 [ RESTORE ] ... writes a backup back. Refuses backups from another model.
 [ DRY RUN ] ... ON = nothing is sent; the exact packets are printed in the
                 terminal instead. Use it to see what CHUM would do.

╔══════════════════════════════════════════════════════════════════════════╗
║  SAFETY NETS                                                             ║
╚══════════════════════════════════════════════════════════════════════════╝
 * Linking and every read are read-only.
 * The first real write of a session saves an automatic backup to
   .\backups next to CHUM.exe.
 * Values are range-checked (actuation 0.1-4.0 mm, RT 0.01-2.5 mm, ...).
 * Only the selected keys change; everything else is read and kept.
 * Every travel write is read back and verified.
 * Boards on the YC500 chip are detected and kept READ-ONLY.

╔══════════════════════════════════════════════════════════════════════════╗
║  SUPPORTED BOARDS                                                        ║
╚══════════════════════════════════════════════════════════════════════════╝
 526 magnetic boards from the GearHub/qmk.top catalogue (VID 3151):
 Attack Shark (X98HE, X68HE, R98HE, R85HE, X65HE ...), MonsGeek, Akko,
 EPOMAKER, AJAZZ, FL Esports, YUNZII, EWEADNV, Keydous, Womier, gamakay...
   SUPPORTED .... standard RY5088 protocol, full read/write.
   GENERIC ...... id not in the list; standard protocol used with care.
   READ-ONLY .... YC500-family boards (different chip protocol).
 The board identifies itself with a model id; the USB PID is shared by
 hundreds of models, so CHUM always goes by the id.

╔══════════════════════════════════════════════════════════════════════════╗
║  WHAT CHUM NEVER DOES                                                    ║
╚══════════════════════════════════════════════════════════════════════════╝
 no internet   no telemetry   no installer   no registry   no autostart
 no keyboard hooks   no background service   no firmware updates
 Its only OS imports: HID, SetupAPI, Kernel32, User32, GDI32, msimg32,
 comdlg32, winmm (music), msvcrt - all part of Windows.

╔══════════════════════════════════════════════════════════════════════════╗
║  COMMAND LINE  (chum-cli.exe)                                            ║
╚══════════════════════════════════════════════════════════════════════════╝
 chum-cli info | keys | mag | backup FILE | privacy
 chum-cli actuation 1.2 --keys all --apply
 chum-cli rt on --press 0.15 --release 0.2 --keys WASD --apply
 chum-cli profiles | profile 2 | abnt2-profile 2 | copy-profile 1 3
 Without --apply every change is a dry run.

 greetz: every tracker musician who ever maxed out a sound card, every
         switch that chattered at 3 a.m., and every firmware that swore
         it supported Intl1.
