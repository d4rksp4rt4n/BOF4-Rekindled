BOF4 Rekindled 1.3.6 (GOG; Steam experimental)
============================================================

Run BOF4_Rekindled.exe, check the game folder, switch on the options you want and press Apply.
The installer explains each option when you point at it. Content and fixes are on by default;
enhancements and controller options are experimental and off by default.

Restored content
  - Restore cut content: everything the English release removed:
    * the cut scenes: Ryu/Ursula checkpoint, Ursula on Zig's ship, Emperor Soniel's attack
      on Fou-Lu, and the Saldine Island bath scene (event script + English text)
    * the Japan-only Dengeki Store, with its original English (US PlayStation) text
    * Identify: the English release removed Scias' Identify ability (it shows an
      enemy's HP, drops and weaknesses). This puts it back at level 3, as navarchos' PS1 hack
      does, so a new game starts Scias with it. The weakness/resistance names, which the PC
      port draws on top of each other, become element icons as in the PS1 hack (red = weak,
      blue = strong).
  - Better Descriptions (by Naro): item, equipment and master descriptions show hidden effects
    and resistances

Fixes
  - PC port fixes:
    * stutter: the per-frame screen clear no longer forces a GPU readback in GOG's ddraw wrapper
    * wobble: in rooms with lighting effects (North Chamba and a few others) the PC port
      snapped the 3D to whole PS1 pixels, so walls and floors swam like on a PlayStation. This
      keeps the exact positions.
    * darkening effects: the PS1 subtracts only the see-through parts of a darkening effect's
      picture; the port subtracted all of it, so Fou-Lu's sword swipe (white on the PS1) was black.
  - Correct music loops: the PC version restarts every song from the beginning, so intros
    replay on each loop. With this, songs loop from their real loop point (taken from the PS1
    version and checked against the PC recordings) for most music. Every looping track also
    loses the click and short dropout the PC version has at each restart (its MP3 player plays
    a garbled last frame and silent padding). Some PC recordings stop before the song's loop
    end; those still restart from the beginning, but without the click.
    Also brings back the boss victory themes: on the PS1, the victory theme after the boss
    battles of Ryu's and Fou-Lu's parties plays with the boss music's instruments. The PC only
    has the normal recordings; these are rebuilt from the PS1 music data.
  - PlayStation reverb: the PC music is plain MP3 recordings without the reverb the PS1 sound
    chip adds. This adds it back while the game plays (bof4_reverb.dll), using the PS1 game's own
    setting ("Studio Medium", depth 64 of 127). To make it stronger or weaker, create
    BOF4_reverb.ini next to BOF4.exe:
        [reverb]
        wet=100        ; percent of the PS1 level (0 = off)
  - PS1 sound effect volumes and stereo (experimental): off by default. Many sound
    effects play a quiet second voice under the main one, such as the lower note of the menu
    confirm. The PC port plays these quiet voices far too loud, and (by setting the volume on
    the wrong sound buffer) gives the main voice the same level. It also plays every effect in
    the centre, while the PS1 places each voice left or right: the enemy death swoosh, for
    one, sweeps to the left. This plays every voice of an effect at its PS1 volume and
    stereo position (sounds placed by distance or position in the field keep the PC's
    handling).

Always on
  - Fast-forward: Home switches the game speed between 1x, 2x, 3x and 4x while playing
    (shown in the window title). Music plays on at normal speed. Needs bof4_reverb.dll, which
    any of Correct music loops, PlayStation reverb or the enhancements installs.

Enhancements (experimental, off by default)
  - 60 fps: the game runs at 30 fps. This draws an in-between
    frame for each one, so the camera and characters move smoothly (bof4_reverb.dll). Menus and
    text that jump stay as they are. Scroll Lock switches it off and on while playing.
    If something flickers, jumps or tears only with it on, please report it. To capture it, add
    to BOF4_reverb.ini:
        [fps60]
        dump=1         ; Pause saves the last second of frames to fps60_dump\ (~6-10 MB per frame)
    press Pause right after the glitch and attach the fps60_dump folder (zipped) to the report.
  - Widescreen: at a 16:9 resolution the game stretches its
    4:3 picture. With this, the proportions stay right and the 3D scene fills the sides
    (bof4_reverb.dll); menus and text stay in the centred 4:3 area, HUD panels (compass,
    fishing, world map and battle enemy list) move to the screen edges, movies keep
    their own aspect (a 16:9 replacement video fills the screen). Choose the
    resolution in the game: Camp -> Settings -> Screen adjust (e.g. 1920 x 1080). At a 4:3
    resolution nothing changes. Please report anything cut off at the sides, with a screenshot.
  - Sprite depth scaling: characters are fixed-size sprites while the 3D
    around them shrinks with distance, so far-away ones seem to grow. This shrinks characters
    further away than the player like the 3D around them (bof4_reverb.dll). Insert switches
    between shrink only, full perspective and off while playing (shown in the window title).
    To change the starting mode or the strength, add to BOF4_reverb.ini:
        [sprites]
        strength=100   ; % of the full perspective size change
        grow=1         ; characters closer to the camera get bigger too (default 0)
  - Display mode: Exclusive fullscreen (the game's own), Borderless fullscreen or Window.
    Borderless covers the screen at the desktop's resolution without switching the display mode,
    so Alt-Tab is instant. Window is a normal window you can move, resize and minimise; it keeps
    the desktop's shape, so the picture keeps its own, and remembers its size and place
    (bof4_reverb.dll). Maximise it or press Alt+Enter for borderless fullscreen, Alt+Enter again
    for the window. The mouse is free in both. This sets GOG's dxcfg.ini (presentation=windowed,
    display=desktop, scaling=fit; on Steam, which has none, it is created); Restore puts it back.
    The window's size is kept in BOF4_reverb.ini; delete height, x and y to start centred again:
        [window]
        scale=2        ; first start: 480 lines x scale high (fitted to the screen)
        height=960     ; inner height; the width follows the desktop's shape


Controller (experimental, off by default)
  - Start/Back as Start/Select: a controller's Start and Back
    (View) buttons work as the PS1's Start and Select (the PC port leaves them on the stick
    clicks, and its Key/Pad Setting screen can't move them). A new key setup (no bof4.cfg yet)
    also puts the camera on LB/RB and Change Rank on the right stick click. With an existing
    setup that has the camera or anything else on Back/Start, those buttons do both: move it in
    Camp -> Setting -> Key/Pad Setting.
    Button hints (world map Menu panel, battle Menu/Enemy(s) labels, buttons in help text, list PgUp/PgDn) show
    the controller's button in their keycaps while you play with it (in the style chosen under
    Button icons), and keyboard keys once you press a key.
  - Button icons (Numbers, Xbox or PlayStation): the game names pad
    buttons with circled numbers 1-10 on the Key/Pad Setting screen. Xbox and PlayStation show the buttons instead, styled like the PS1's: face buttons as
    round dark buttons, A, B, X, Y (green, red, blue, yellow) or cross, circle, square, triangle
    (blue, red, pink, green); the others as grey keys: LB, RB, View, Menu, LS, RS or L1, R1,
    Select, Start, L3, R3.

Needs only the English GOG version. No d3d9.dll or other patch is required.
BOF4.exe stays untouched: the installer adds dsound.dll, BOF4_Rekindled.mem and
BOF4_Rekindled.ini instead. dsound.dll passes sound on to Windows' own dsound.dll and applies
the chosen options' changes to the game in memory when it starts (result in BOF4_Rekindled.log).
An exe patched by an earlier version of this mod is put back to the original by Apply.
Steam version: experimental, tested only up to the intro movie. Its BOF4.exe is protected
(encrypted); the same dsound.dll applies the changes when the game starts its sound.
1.3 and 1.3.5 crashed at start on Steam; fixed in 1.3.6.
(A version.dll from an earlier test build is removed by Apply and Restore.)
Please report how it went (with that log) on the GitHub page.
Other versions are refused: the installer recognises only the GOG and Steam files.

Still being tested: not every song's loop has been heard yet. (The Dengeki Store's signs stay Japanese:
they are part of its textures, and the store never had an English release.) Please report
problems on the GitHub page (where you were, and a save file if you can).

Existing saves: if a save was made in the unmodded English game after the party reached the
Saldine Island creek, the restored bath scene still counts as "not seen". Entering the creek
then starts it in the wrong state and the game freezes. Use a save from before the creek, or
install without "Restore cut content" for that playthrough.

On start, the installer asks GitHub whether a newer release is out and shows a link if so.
You can run it again at any time to change the options. "Restore original files" undoes
everything; originals are kept in BOF4_Rekindled_backup.
The installer checks every file before changing anything. It refuses to run on files that
aren't the original English GOG ones, e.g. if the German patch's DAT files are installed.

Files changed: dsound.dll, BOF4_Rekindled.mem, BOF4_Rekindled.ini, bof4_reverb.dll (added),
dxcfg.ini (Display mode) and DAT\ AREAM027, AREAD157, AREAD145 (scenes), AREAD068, AREAS052
(store), INIT, AB000_00, BTLEND (Identify), AB000_00, CAMP, COMMU03, MASTER, MSHOP, SGAMEN, SHOP
(descriptions), INIT (button icons), BGM008, BGM016 (boss victory themes).

Credits
  - Restored scene scripts and English lines: navarchos' "Breath of Fire IV Uncensored" PS1 hack
  - Identify: navarchos' "Working Identify Ability" PS1 hack (level-up entry, icon idea, the
    Wind/Holy/Mind icon shapes)
  - Better Descriptions: Naro (https://www.romhacking.net/hacks/9575/; PC version included unchanged)
  - Dengeki Store portrait and palette: from the Japanese GOG release, where the English port dropped them
  - PlayStation reverb: the SPU reverb as documented in psx-spx (nocash)
  - Installer art (SteamGridDB): background by "Ar,,", logo by Llisandur, icon by Rebochan
  Breath of Fire IV is (c) Capcom. This is an unofficial fan patch.

License: personal use only; do not re-upload or redistribute this mod anywhere (including Nexus
Mods) without permission. Link to the GitHub repository instead. See LICENSE in the repository.
