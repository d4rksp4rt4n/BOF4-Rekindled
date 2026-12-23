# BOF4 Rekindled – Breath of Fire IV uncut content, fixes and enhancements (GOG/STEAM PC)
<img width="4000" height="1240" alt="bof4r" src="https://github.com/user-attachments/assets/7c9aabc2-98f9-46af-8c43-ebf06d951cd7" />

*Formerly "Breath of Fire IV – English Uncut". Installs made with the old installer are picked up as they are.*

A patcher for the English GOG/STEAM release of *Breath of Fire IV* that restores content cut from the Western
release and fixes several problems of the PC port. It comes as a small Windows installer with a GUI. Every
option can be switched on or off, and "Restore original files" undoes everything. 

The options come in four groups. Content and fixes are on by default; enhancements and controller options
are experimental and off by default.

| Group | Option | What it does |
|---|---|---|
| Restored content | Restore cut content | Everything the English release removed: the four cut scenes (Ryu and Ursula at the checkpoint, Ursula on Zig's ship, Emperor Soniel's attack on Fou-Lu, the Saldine Island bath scene) with English text; the Japan-only Dengeki Store, with its original English (US PlayStation) text and the graphics the English port dropped; and Scias' Identify ability at level 3, with element icons for the weakness/resistance list as in the PS1 hack |
| | Better Descriptions (by Naro) | Naro's descriptions of hidden item, equipment and master effects and resistances |
| Fixes | PC port fixes | Stutter: the per-frame screen clear runs on the GPU instead of forcing a GPU readback in GOG's ddraw wrapper (random hitches). Wobble: in rooms with lighting effects (North Chamba and a few others) the PC port snaps the 3D to whole PS1 pixels, so walls and floors swim like on a PlayStation; this keeps the exact positions it already has. Darkening effects: the PS1 subtracts only the see-through parts of a darkening effect's picture and draws the solid parts as they are; the port subtracts everything, so Fou-Lu's sword swipe, white on the PS1, is black. This draws them like the PS1 |
| | Correct music loops | Songs loop from their real loop point instead of replaying the intro, and without the click/gap the PC player makes at every restart. Also the boss victory themes: on the PS1 the victory theme after the boss battles of Ryu's and Fou-Lu's parties plays with the boss music's own instruments, a more triumphant version the PC never recorded; it is rebuilt from the PS1 music data |
| | PlayStation reverb | The PC music is dry MP3 recordings; this adds the PS1 sound chip's reverb back at runtime, using the PS1 game's own setting |
| | PlayStation sound effect volumes and stereo (experimental) | A PS1 sound effect plays one sample on two voices, usually a main voice and a quiet, often detuned copy (the menu confirm's lower note). The port stores each voice's PS1 volume as 64 + volume/2 and plays that linear in decibels over 30 dB, so quiet voices come out far too loud (-14 dB instead of -22 dB for the confirm's lower note). It also sets each voice's volume on the sample's first sound buffer before picking the buffer that plays it; the two voices mostly share a sample, so the main voice ends up at the quiet voice's level too, and both play equally loud. And it drops each voice's PS1 stereo position (its VAB tone's pan) and centres every effect: 1,296 effects in 421 sound banks have voices placed left or right, often one sample hard left and hard right at slightly different pitches, so the PS1 sound is wide or sweeps across (the enemy death swoosh drifts left) where the PC's is flat. This plays every voice at its PS1 level and pan, on the buffer that plays it; the pans go into an unused byte of each effect record in the DAT files (`sfx_pans.py`, made from the PS1 banks by `sfx_pans_make.py`). Off by default until tested by ear; distance-faded and positioned sounds in the field, and the few voices the PS1 data gives volume 0, keep the port's levels |
| Enhancements (experimental) | 60 fps | The game runs at 30 fps; this draws an in-between frame for each one (camera and characters move smoothly). Scroll Lock switches it off and on while playing |
| | Widescreen | At a 16:9 resolution the game stretches its 4:3 picture to the full width. This keeps the proportions right and shows more of the 3D scene at the sides instead; menus, text and the HUD stay in the centred 4:3 area, and movies play in 4:3 with black bars. Choose the resolution in the game: Camp → Settings → Screen adjust |
| | Sprite depth scaling | Characters are fixed-size sprites while the 3D around them shrinks with distance, so a villager up the street looks like it grows next to the floor under it. This shrinks characters further away than the player like the 3D around them (the player and everyone closer keep their size). Insert switches between shrink only, full perspective and off while playing |
| | Display mode | Exclusive fullscreen (the game's own), Borderless fullscreen or Window. Borderless covers the screen at the desktop's resolution without switching the display mode, so Alt-Tab is instant. Window is a framed window you can move, resize (it keeps the desktop's shape, so the picture keeps its own) and minimise; it remembers its size and place. Maximise it or press Alt+Enter for borderless fullscreen, Alt+Enter again for the window. The mouse is free in both. Sets GOG's `dxcfg.ini` (created on Steam, which has none); Restore puts it back |
| Always on | Fast-forward | Home switches the game speed between 1x, 2x, 3x and 4x while playing (shown in the window title). Music plays on at normal speed. Needs `bof4_reverb.dll`, which comes with Correct music loops, PlayStation reverb, 60 fps, Widescreen, Sprite depth scaling or a Borderless or Window display mode |
| Controller (experimental) | Start/Back as Start/Select | A controller's Start and Back (View/Select) buttons work as the PS1's Start and Select. The PC port leaves them on the stick clicks and its Key/Pad Setting screen can't move them. A new key setup also puts the camera on LB/RB and Change Rank on the right stick click. Button hints (the world map's Menu panel, battle's Menu and Enemy(s) labels, buttons named in help text, the PgUp/PgDn of list scrollbars) show keyboard keys even with a controller; with this their keycaps show the controller's button while you play with it (as on the PS1: face buttons as round dark buttons without a keycap, A, B, X, Y or ✕ ○ □ △ in their colours, or 1-4; the others as their name in the grey keycap: LB, L1…, as chosen under Button icons), and keys again once you press a key |
| | Button icons | Numbers (original), Xbox or PlayStation. The game names controller buttons with circled numbers ①–⑩ on the Key/Pad Setting screen. Xbox and PlayStation show the buttons instead, styled like the PS1's own: the face buttons as round dark buttons, A, B, X, Y in green, red, blue and yellow, or ✕, ○, □, △ in blue, red, pink and green; the others as grey keys with LB, RB, View, Menu, LS, RS or L1, R1, Select, Start, L3, R3 |

The installer explains each option when you point at it.

## For players

1. You need the English GOG/STEAM version of Breath of Fire IV. The installer checks every file and refuses
   to change anything that isn't the original English data.
2. Download `BOF4_Rekindled.exe` from this repository's **Releases** page, put it next to `BOF4.exe`
   and run it. Switch on the options you want and press **Apply**.
3. Originals are kept in `BOF4_Rekindled_backup`. Run the installer again any time to change options or
   to restore the original files. On start it checks GitHub for a newer release and shows a link if
   there is one (nothing is downloaded or sent).

Notes:
- **Saves past Saldine:** a save made in the unmodded game after the party reached the Saldine Island
  creek will freeze when it enters the creek with "Restore cut content" on, because the bath scene still
  counts as unseen. Use an earlier save, or play that save without that option.
- **Windows warnings:** the installer is unsigned and adds DLLs (`dsound.dll`, which applies the exe changes in memory, and `bof4_reverb.dll`), so Windows SmartScreen
  or antivirus software may warn about it. The full source is here; you can build it yourself.
- **Music tuning:** optional `BOF4_reverb.ini` next to `BOF4.exe`:
  ```ini
  [reverb]
  wet=100   ; reverb level in % of the PS1's (0 = off)
  ```
- **60 fps bug reports:** add to `BOF4_reverb.ini`:
  ```ini
  [fps60]
  dump=1    ; Pause saves the last second of frames to fps60_dump\ (about 6-10 MB per frame)
  log=1     ; per-second statistics in BOF4_fps60.log
  method=2  ; in development: 3D objects move by their own transforms (smoother vehicles and monsters)
  ```
  Press Pause right after a glitch and attach the `fps60_dump` folder (zipped) to the issue.
- **Sprite depth scaling tuning:** in `BOF4_reverb.ini`:
  ```ini
  [sprites]
  strength=100  ; % of the full perspective size change
  grow=0        ; 1 = characters closer to the camera than the player get bigger too (full perspective)
  ```
  Insert cycles shrink only, full and off while playing, starting from this setting; the window title shows
  the current mode.
- **Window size and place:** the window is saved in `BOF4_reverb.ini` when you move or resize it:
  ```ini
  [window]
  scale=2     ; first start only: 480 lines x scale high (fitted to the screen), centred
  height=960  ; inner height; the width follows the desktop's shape
  x=98
  y=20
  ```
  Delete `height`, `x` and `y` to start centred at `scale` again.
- **Stretched picture in GOG's own window mode:** GOG's `dxcfg.ini` window (`presentation=windowed` with a
  `display=` size) stretches the picture to whatever size the window gets, and `scaling=integer` stretches it
  to the whole window too. The Display mode option uses `display=desktop` and `scaling=fit` and keeps the window
  at the desktop's shape instead, so the 4:3 (or widescreen 16:9) picture keeps its proportions.
- **Controller Start/Back with an existing key setup:** the fix works with any `bof4.cfg`, but if your
  Key/Pad Setting has the camera (or anything else) on Back or Start, those buttons do both. Move it in
  Camp → Setting → Key/Pad Setting, e.g. the camera to LB/RB. Only a new `bof4.cfg` gets the new defaults.

## Status – testing wanted

This is a young project tested on one machine. Reports are very welcome. Open an issue with what you
did, where you were in the game, and, if possible, a save file.

| Area | Status |
|---|---|
| Restored scenes | All four tested in game: the checkpoint, Ursula on Zig's ship, Soniel vs. Fou-Lu and the Saldine bath scene |
| Dengeki Store | Tested in game: shop and lottery work, with English text and the clerk's portrait. The signs on the building and in the shop stay Japanese: they are painted into the textures, and the store never had an English release |
| PC port fixes (stutter), reverb | Tested over long play sessions |
| Music loops | Many songs checked by ear and sample-exact in game; not every song in every area has been heard. Report any song whose loop sounds off (jump, gap, replayed intro), with the area |
| Identify (in Restore cut content) | Tested in game: HP, Exp, treasure, info, and the element icons with their weak/normal/strong colours |
| **60 fps** | **Experimental.** Tested in towns, fields, the world map, battles, menus, dialogue and the fishing minigame. Report anything that flickers, jumps or tears only with the option on (Scroll Lock compares), ideally with a capture (see above) |
| **Widescreen** | **Experimental.** Tested at 1920×1080 and 3840×2160 on the world map, in fields (camera turned all the way round), battles (battle swirl, targeting, Gigaflare, Blizzard, all summons, the dragon Breath attacks), the fishing minigame, the Sand Flier race, busy towns (Synesta), the plains, every map and field of the game (walked with random encounters off), shops, dungeons with 2D effects (the Shrine's lasers and lamps, the Tomb's ghost blocks, waterfall mist), menus and the intro movie, also together with 60 fps and sprite depth scaling. HUD at the screen edges: the fishing minigame's panels, the field compass, the world map's Menu panel and road box, battle's Enemy(s) box; other panels (menus, dialogue, the battle command menu and party status) keep their 4:3 positions. Known limits: the game's own draw distance shows more at the far corners (the Sand Flier race's distant walls and grass pop in at the sides too); some sprites still vanish at the 4:3 edge (the fish in Flood Tide). Report anything cut off at the sides, popping in near the edges, or stuck in the 4:3 area when it should cover the screen, with a screenshot |
| **Controller Start/Back, button icons** | **New, experimental.** Icons checked in game on the Key/Pad Setting screen (both sets, normal and selected colours). Start/Back tested with an Xbox-order controller. Controller button hints tested with a real controller (Xbox set): the world map's Menu panels, battle's Menu and Enemy(s) labels and buttons named in help text, switching back to keys and forth to the pad. GOG's input wrapper reports pads in Xbox order, so other pads should show the right icons too; report a pad whose icons don't match its buttons |
| PC port fixes (wobble), sprite depth scaling | **New.** Tested in North Chamba and Synesta. Known limit: the Tomb's translucent puzzle blocks still snap to whole pixels (their own renderer draws them in 2D and keeps no exact positions). Report rooms that still swim, or characters whose size looks wrong or jumps |
| **PC port fixes (darkening effects), fast-forward** | **New.** Tested in game: Fou-Lu's sword swipe (white, as on the PS1) and fast-forward at every speed. Report an effect that looks different from the PS1 only with the option on, or anything that breaks at a higher speed |
| **Display mode** | **New, experimental.** Tested on a 1920×1080 desktop at 4:3 and 16:9 game resolutions: resizing from the edges and corners, moving, maximising (goes borderless), minimise and restore, Alt-Tab, Alt+Enter both ways (also in a battle menu, where it doesn't confirm), Camp → Settings → Screen adjust, the intro movie, battles, 60 fps, widescreen and fast-forward; exclusive fullscreen unchanged. Installer Apply and Restore with GOG's `dxcfg.ini` (your own settings in it are kept) and without one (Steam). Not tested: several monitors, desktops that aren't 16:9, and a real Steam launch. Report a stretched picture, a window that won't resize or move, or a mouse that stays locked |
| **Music loops (boss victory themes)** | **New.** Rendered from the PS1 music data; checked against Dragnier's PS1 recordings by ear and against the PC recordings of the normal versions (same pitch, tone curve and balance fitted). Report a boss victory that sounds wrong or loops badly |
| **PlayStation sound effect volumes and stereo** | **New, experimental, off by default.** Volumes: the menu confirm checked by ear against the PS1. Stereo: the enemy death swoosh checked by ear in the game. The PS1 also sends the quiet voices to its reverb, which the PC doesn't do for effects |
| **Exe changes in memory** | **New.** `BOF4.exe` stays untouched on GOG too: `dsound.dll` (forwarding sound to the system `dsound.dll`) applies the chosen options' exe changes in memory from `BOF4_Rekindled.mem`, before the game's code runs, and logs the result to `BOF4_Rekindled.log`; the installer lists the options in `BOF4_Rekindled.ini`. Tested on a clean GOG install: install, option changes, restore, and moving from an exe patched by an earlier version (Apply puts the original back) |
| **Steam version** | **Experimental.** 1.3 and 1.3.5 crashed at start; fixed in 1.3.6, tested with the Steam exe up to the intro movie, not yet launched through the Steam client. Its `BOF4.exe` is the GOG exe inside an Enigma wrapper (encrypted on disk); every other file equals GOG's. The same `dsound.dll` applies the exe changes at the game's first DirectSound call (after it has unpacked). Apply and Restore remove the `version.dll` of an earlier test build. Reports from Steam owners (with that log) are very welcome |

## Building from source

Requirements (Windows):
- Python 3 with `numpy` and `Pillow`
- Visual Studio Build Tools with the C++ x86 compiler (for `bof4_reverb.dll`)
- the .NET Framework 4 C# compiler that ships with Windows (for the installer)

Inputs (never committed; set the paths in `config.py` or with environment variables):

| Setting | Default | What |
|---|---|---|
| `BOF4_GAME` | parent of this folder | the game folder |
| `BOF4_CLEAN_EXE` | `backup\BOF4.exe` | an untouched GOG `BOF4.exe` |
| `BOF4_CLEAN_DAT` | `<game>\DAT_backup` | untouched English GOG `DAT` files |
| `BOF4_DESC_ZIP` | `<game>\Breath of Fire IV - Better Descriptions-*.zip` | Naro's PC release |
| `BOF4_PS1_BGM` | `<game>\PS1\BIN\BGM` | the US PS1 disc's `BIN\BGM` folder: the boss victory themes are rendered from it (`loops\boss_victory.py`, once, into `build_tmp\boss_victory`; needs `ffmpeg`) |

Build:
```bat
reverb\build.bat
steam\build.bat
py build_mod.py
```
`build_mod.py` writes `mod\BOF4_Rekindled.exe`. The installer embeds only the differences from the original
files, plus SHA-256 checks, for every combination of options.

The loop analysis in `loops\` (only needed to regenerate `reverb\loops_table.h`) also needs `ffmpeg`
(`FFMPEG`) and the extracted US PS1 disc (`BOF4_PS1_BGM`). Run it as `analyze.py`, then `measure.py`,
`final.py` and `make_table.py`. `make_table.py` also adds the loop points of the rendered boss victory themes (`loops\boss_victory.json`); after re-rendering them, run it and `reverb\build.bat` again.

`derive_scenes.py` (only needed to re-check the scene redirects) also needs the clean US PS1 disc image
(`BOF4_PS1_US_BIN`, Track 1 `.bin`) and navarchos' Uncensored hack applied and extracted
(`BOF4_PS1_HACK_WORLD`, its `BIN\WORLD` folder).

## Repository layout

| Path | Contents |
|---|---|
| `build_mod.py` | builds the installer (variants, diffs, art, C# compile) |
| `patch_uncut_en.py` | the game patches: exe code caves, restored text, Dengeki Store, Identify. Its command line is an older local patcher |
| `identify_icons.py` | the Identify screen's element icons (font glyphs, labels); run it for a preview image |
| `button_icons.py` | Xbox/PlayStation button icons in place of the circled numbers (font glyphs); run it for a preview image |
| `derive_scenes.py` | derives the scene redirects from the US PS1 disc and the Uncensored hack |
| `installer.cs` | the GUI installer (WinForms) |
| `steam\` | The loader (GOG and Steam): `dsound.dll` proxy (`bof4_loader.c`, no C runtime) that applies the chosen options' exe changes in memory; `mem_list.py` makes its patch list, one section per option (`build_mod.py` checks that every combination gives exactly `patch_exe`'s bytes) |
| `reverb\` | `bof4_reverb.dll`: PS1 SPU reverb (`bof4_reverb.c`), loop engine (`loops.c`, `loops_table.h`), 60 fps interpolation (`fps60.c`, `fps60_gte.c`; built with `/DFPS_TEST` it is an offline tester for frame captures), sprite depth scaling (`sprites.c`), widescreen (`widescreen.c`) and the window of the Display mode option (`window.c`) |
| `loops\` | analysis that derives loop points from the PS1 sequences and the PC recordings |
| `lzhuf.py` | codec for the PC DAT files' compressed chunks |
| `art\` | installer artwork (see credits) |
| `mod\README.txt` | the readme shipped with releases |

## How it works (short)

- **Restored scenes:** the US release cut three scenes in the event scripts (early script ends and
  skips). `derive_scenes.py` diffs the US PS1 disc against navarchos' Uncensored hack and maps the
  changes onto the script data in `BOF4.exe`; a hook on the script interpreter (code caves in unused
  `.text` padding) then runs the hack's script code at those points. The Saldine bath setup the US build
  dropped is re-added as x86 code. The restored English lines are appended to the areas' text tables.
- **Dengeki Store:** two event flags held every frame, the US PS1 English text, and the two chunks the
  English port dropped (from the Japanese GOG release).
- **Identify:** Scias' level-3 entry gets the ability back. Its Data panel draws the 12 element names one
  Japanese character (12 px) apart, so the English names overlap. As in navarchos' PS1 hack they become
  icons: 12 glyphs added to the game's text font (`INIT.DAT`), drawn from the PS1 element icons, so the
  panel's red/grey/blue resistance colours tint them like letters. The labels in the battle text
  (`AB000_00`, `BTLEND`) become those characters, and the HP separator, which shared the unknown-item
  "?", becomes "/" (the hack's v1.1 fix). An unseen item's "?" marks are drawn 8 px apart instead of
  12, so long names stay inside the Treasure panel.
- **Controller:** GOG's input wrapper reports every pad in Xbox order (button 1 = A ... 7 = Back,
  8 = Start, 9/10 = stick clicks). The game ORs the `bof4.cfg` joystick entries into PS1 pad bits each frame;
  a hook at the end of that loop also sets Start for button 8 and Select for button 7. The default joystick
  table (used for a new `bof4.cfg`) moves the camera from 7/8 to LB/RB, Change Rank (L2) from 6 to RS, and
  Start/Select from the stick clicks to 8/7.
  The same hook remembers the last device used (controller when it sets any bit, keyboard when any key is
  down). A hint is a keycap with the key's name in a small font (`0x62A1B0` draws it, `0x62A680` measures it in
  text). In controller mode the name lookup returns a 1- or 2-character placeholder that sizes the keycap, and
  the keycap's letter loop draws the button's label instead: 2 glyphs per button appended to both keycap fonts
  in `INIT.DAT` (`button_icons.patch_labels`), drawn with palette 14, which has the green, red, blue, yellow
  and pink. The label art comes with the chosen icon set, so the exe needs no setting.
  List scrollbars draw PgUp/PgDn as two texture sprites (`0x678F96`); in controller mode they become the same
  keycap hints, for L1 and R1.
- **Button icons:** the circled numbers are font glyphs 0x5E–0x67 (text chars 0x7E–0x87, the PS1's button
  symbol codes). `button_icons.py` redraws them at 8× in the PS1's style (round dark face buttons, grey
  keys for the others), with the colours matched to the PS1 screens: palette 14 has the dark grey, red, pink, green
  and yellow, palette 13 the blue, so the exe draws the blue button (✕, Xbox X) with 13 and the rest with 14. The
  icon sets' exe part tells the exe which set it is and makes the Key/Pad screen use those palettes instead of the
  text colour. Controller hints for face buttons skip the keycap frame, like the PS1's round buttons.
- **Music:** the PC version streams MP3s. A stub in the exe loads `bof4_reverb.dll`, which wraps the MP3
  decoder:
  - **Loops:** it jumps from each recording's loop end to its loop start, sample-exact, skipping the final
    frame that the game's decoder garbles.
  - **Reverb:** it runs the PS1 reverb ("Studio Medium", depth 64/127, as the PS1 sound driver sets it) on
    the decoded music.

- **60 fps** (`reverb\fps60.c`): the game draws each 30 fps frame as one batch of pre-transformed vertices
  and presents it one vblank later. Two calls in the exe (the frame's screen pass and the present) go
  through `bof4_reverb.dll`, which draws a blend of the previous and the current frame in that skipped vblank:
  - 3D geometry carries its view depth, so it is unprojected and moved by half the camera change (the camera
    matrix the game keeps at `0xBAD7F4`); things that move on their own are found in the previous frame by
    texture and UVs and blended on screen.
  - Sprites and 2D layers are matched to the previous frame (texture, UVs, colour, nearest position, only
    unambiguous matches); a character's parts move as one; UI that jumps (menu lists, text) is not blended.
  - Corners shared by neighbouring polygons move together (no cracks). Cuts, loading and screens at other
    frame rates show the frame twice, as before.
  - Frame pacing: the game's limiter alternated 32 and 34 ms frames for whole seconds; with the option on,
    frames are paced to exactly 33.3 ms and the in-between frame goes out halfway.
  - In development (`[fps60] method=2`, `fps60_gte.c`): the DLL hooks the GTE emulation's projection functions
    (RTPS/RTPT/4-vertex at `0x411930`/`0x411B90`/`0x411D40`, the register forms at `0x4127A0`/`0x412870` and their
    FIFO stores) and DrawOTag's packet dispatch (`0x4029FC`), and links each batch vertex to the source vertex, GTE
    matrix and caller that produced it. 3D objects (the records under one GTE state: the ground, a vehicle, each
    part of a monster) are matched with the previous frame's by their vertex values and move by their own
    transform, interpolated, instead of triangles being matched by texture; a rigid part that swings fast (a
    monster's stomp) still moves with it. Dust puffs move with their particle's projected centre. In the opening's
    captures the Sand Flier's in-between error (95th percentile) drops from 6-13 PS1 pixels to under 1, the
    dragon's from 1-5 to under 1; in a cutscene with a monster, its parts' from 15-17 to under 0.1.
    Characters and their shadows (sprite packets `0x96`/`0x9C`, drawn around the float anchor of the actor's feet
    that the game projects with `0x6641E0`) move with their actor: the packet's anchor is matched to the
    projection that made it, and the actor in the previous frame is the projection storing to the same address,
    so a camera pan or turn in a town moves every character by exactly the camera's motion (method 1 left some
    15-45 pixels behind for the in-between frame; on the Synesta pans the error at the 95th percentile drops from
    8-23 PS1 pixels to 0.03-0.25).
    Other 2D still works as above (next step).
  - With widescreen (either method), the in-between frame is laid out with the real frame's widescreen decisions
    (which 2D pictures are stretched, squeezed, fitted, cut or pushed to the edges) instead of being judged on its
    own: a tile moved half a pixel off the 4:3 edge flipped the opening's sky between stretched and squeezed for
    that one frame (panels jumping 170-340 pixels at 1080p, seen as cracks while the camera pans).
- **No PS1 wobble:** the map renderer keeps each polygon's screen corners both rounded (what the PS1 drew) and
  exact (what the PC port draws). On maps with a per-vertex lighting effect it rebuilt the exact corners from
  the rounded ones after running the effect, which snaps them by up to 4 screen pixels. The patch keeps the
  exact corners and adds only what the effect itself changed.
- **Sprite depth scaling** (`reverb\sprites.c`): every character is drawn around one anchor, its projected feet,
  and its sprite packets already carry a scale factor (always 1). The DLL records each anchor's view depth when
  the game projects it and, at draw time, scales the character by the player's depth over its own (only when
  that shrinks it, unless `grow=1`). The camera follows the player, so the player keeps its size.
- **PC port fixes, darkening effects** (exe only): PS1 semi-transparency applies only to texels with the STP bit; the others are
  drawn solid. The port copies that with two passes (solid texels first, then everything blended), except for
  subtraction, where the second pass would subtract the solid texels too, so it subtracts the whole picture in one pass.
  The patch splits subtraction too, in the other order: subtract everything, then draw the solid texels over it.
- **Boss victory themes** (Correct music loops; `loops\boss_victory.py`, `loops\psxsynth.py`): after any battle both versions play song 1 of the loaded music file (PS1 battle overlay / PC 0x4C5C2D). For the boss battles of Ryu's and Fou-Lu's parties that file is BGM008 or BGM016: the same victory sequence as everywhere else, but with the boss music's sound bank, whose samples differ for every instrument the victory uses. The PC recordings of those two slots are copies of the normal ones. `psxsynth.py` renders a PS1 song like the SPU (ADPCM samples and loops, ADSR, pitch from key, centre, fine tune and pitch bend, libsnd volume with channel volume squared, pan), dry; `boss_victory.py` fits per-channel balance and the recordings' tone curve on the normal version against its PC recording, applies them to the boss version, encodes it like the originals (128 kbps CBR, 44.1 kHz stereo, intro and two loop passes) and picks the loop jump where both passes match.
- **Fast-forward** (`reverb\fps60.c`, through the present hook): the frame limiter's ms table (0x952998) is divided by
  the speed and only every speed-th frame is presented (presents wait for the vertical blank); the others clear Z as
  the present would. Music streams by its own clock.
- **Display mode** (installer, `reverb\window.c`): GOG's ddraw wrapper (also on Steam) reads `dxcfg.ini`. Borderless and
  Window set `presentation=windowed`, `display=desktop`, `scaling=fit`: the game's window is then a popup covering
  the screen and the wrapper letterboxes the picture into a desktop-sized buffer, stretched to the window. So the
  picture is right as long as the window has the desktop's shape. Window mode subclasses the game's window from the
  present hook: a normal frame, `WM_SIZING` held at the desktop's shape, maximise and Alt+Enter switching to the
  popup and back, a resolution change (which makes it a popup again) framed again. The wrapper captures and clips
  the mouse to the picture (also with `clipcursor=false`), so the frame would get no clicks: while framed and in
  front, the DLL releases both. The keyboard device's `GetDeviceState` hides Enter while Alt is down, so Alt+Enter
  doesn't also confirm. The installer keeps the original `dxcfg.ini` in the backup folder (an empty file if there was
  none) and Restore resets just those three keys from it.
- **Widescreen** (`reverb\widescreen.c`): the game scales the PS1's 320×240 picture to the chosen resolution, so at
  16:9 everything is a third too wide. Right before each frame is drawn, the DLL squeezes it back to 4:3 proportions
  around the centre; the 3D scene then fills the sides. For that the exe draws what the PS1 left out:
  - the polygon culls (`x + 16 < 352`, `y + 16 < 272`) get a 112-pixel margin left and top (about 20:9) and a
    much wider one right and bottom, so a polygon reaching past both sides of the screen (a tall pillar) still
    passes by its far corners;
  - maps draw only the blocks within a radius of the camera focus (14 × 8 blocks by default, a diamond on some maps);
    the radius is doubled, both for the list of block rows and for the per-block test;
  - map polygons beyond the depth-sorting table's last slot go into that slot instead of being dropped.
  - the frame's buffers (8192 vertices, 2048 draw commands, two pools of 2048 map polygons, all unchecked with the
    game's variables right after them) are too small for a busy town seen this wide (Synesta needs about 2250
    polygons) and overflowing them closed the game. The exe reads their addresses from variables, and the DLL
    points those at bigger buffers; the polygon pools must lie below 16 MB (PS1 packets link by 24-bit
    address), so they reuse the game's freed vertex buffer and both old pools as one.

  Full-screen fades, the battle swirl (a capture of the screen), dark masks (the world map's vignette, the
  targeting scope) and pictures made for the 4:3 frame (the Sand Flier race's backdrop, summon and spell skies,
  cloud layers) are stretched to cover the whole screen; sky panoramas and spell effects wider than the screen (the
  plains, Gigaflare, Blizzard), the plains' far ground and haze (drawn in 2D below the sky) and drifting effects
  (Blizzard's snow) fill the sides. A big backdrop in pieces that pans or zooms (the Breath attacks' skies, Kaiser
  Breath's Earth) is squeezed only as far as it still covers the screen and slid to close any gap, so it never
  jumps between the two. Menus and text are cut at the 4:3 edge, as on a 4:3 screen. Some HUD panels move to the
  screen edges with their text and icons: all of them in the fishing minigame (recognised by its data, which the
  game loads at a fixed address), the compass in towns and fields, the world map's bottom panels and battle's
  Enemy(s) box (by the game's program number); boxes across the centre stay. Full-screen menu backgrounds (Camp,
  Settings, the battle results) are stretched behind the centred windows. It shares the 60 fps option's hook and
  works with or without it. Movies are drawn by their own routine, outside the frame, at the video's pixel size;
  the DLL fits them to the screen at the video's own aspect instead (a 4:3 movie gets black bars, a 16:9
  replacement video of any resolution fills the screen).

## Credits

- Restored scene scripts and text: **navarchos** – [Breath of Fire IV Uncensored (PS1)](https://www.romhacking.net/hacks/7192/)
- Identify (level-up entry, element icon idea and the Wind/Holy/Mind icon shapes): **navarchos** – Breath of Fire IV: Working Identify Ability Hack (PS1)
- Better Descriptions: **Naro** – [Better Descriptions](https://www.romhacking.net/hacks/9575/)
- PS1 reverb algorithm: [psx-spx](https://psx-spx.consoledev.net/soundprocessingunitspu/) (nocash)
- Installer art (SteamGridDB): background by **Ar,,**, logo by **Llisandur**, icon by **Rebochan**
- Dengeki Store graphics: the Japanese GOG release of Breath of Fire IV

*Breath of Fire IV* is © Capcom. This is an unofficial fan project, not affiliated with Capcom or GOG.

## AI use

This mod was developed with substantial assistance from an AI coding assistant (Claude Code / Claude).

**What the AI did**
- Wrote and iterated large amounts of the supporting tooling: Python scripts for scene derivation (`derive_scenes.py`), icon generation (`identify_icons.py`, `button_icons.py`), DAT handling (`lzhuf.py`), the build system (`build_mod.py`), loop analysis, and the Steam loader helper scripts.
- Generated and refined the C code for the runtime DLL (`bof4_reverb.c`, `loops.c`, `fps60.c`, `sprites.c`, `widescreen.c`) and the installer (`installer.cs`), including the code caves, hooks, buffer management, and the various experimental features (60 fps interpolation, widescreen culling/margins, sprite depth scaling, controller remapping and button icons).
- Helped reverse-engineer structures, locate relevant code paths in the GOG executable, and propose approaches for restoring cut scenes, fixing the Identify layout, re-adding Dengeki Store data, and implementing the PS1-style reverb and loop points.
- Produced documentation drafts, commit messages, and explanatory comments that were then edited.

**What I did**
- Directed the overall design, priorities, and feature set (which cut content to restore, which PC-port problems to fix, which experimental options to expose, default on/off states, etc.).
- Supplied the game files, PS1 disc images, existing hacks (navarchos’ Uncensored and Identify), and the Better Descriptions package as ground truth.
- Tested every change in-game across multiple areas, battles, menus, and the fishing minigame; reported bugs, edge cases, visual/audio problems, and performance issues back to the AI for further iteration.
- Reviewed, edited, simplified, or rewrote AI-generated code and text for correctness, style, safety (SHA-256 checks, backup handling, option independence), and maintainability.
- Made the final decisions on what shipped, what stayed experimental, the installer UX, the tuning options in `BOF4_reverb.ini`, and the wording of this README.

In short: the AI accelerated the coding and exploration work dramatically; the design, verification, and final product remain human-directed.

## License

See [LICENSE](LICENSE). In short: personal use, modification and GitHub forks are fine. **Re-uploading or
redistributing it anywhere else, including Nexus Mods, is not allowed without permission.** Link to this
repository instead. Third-party material stays with its owners.
