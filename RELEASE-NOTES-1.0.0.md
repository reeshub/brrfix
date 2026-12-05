# Big Red Racing fixes 1.0.0 - "The 30th Anniversary Release"

Big Red Launcher and the DOS patch reach 1.0.0. On Windows, the launcher now offers two ways to play: the **1996 experience**, the game as it was with the essential fixes, and the **Modern experience**, which takes the original Virtek 3D-Ware engine further than it ever went in 1996: full colour, distance fog, sunlit ground with hill shadows, split screen that fills the screen, and dozens of fixes to the engine and the tracks. Everything can still be switched on or off.

This release also fixes every crash found so far (Italy's statue, Italy's tyre smoke and the Arctic's Carstol billboard, and the broken model behind 0.1.2's attract-demo crash, now corrected in the game's files for DOS too), restores the developers' test track and an unfinished city that were left in the game's files, and makes the controller and keyboard menus complete, right down to the Define Controls screen.

Please report anything that doesn't work in [Issues](https://github.com/reeshub/brrfix/issues).

| Download | For | Version |
|---|---|---|
| `big-red-launcher-1.0.0.zip` | The Windows version, on Windows 95 to 11, Linux and the Steam Deck (Proton) | Big Red Launcher 1.0.0 |
| `brr-dos-patch-1.0.0.zip` | The DOS version, on MS-DOS 6 and later, Windows 9x's MS-DOS Prompt and DOSBox | DOS patch 1.0.0 |

Neither download contains the game itself: both work on your own copy, patched to v2.25 with the official update.

## Big Red Launcher 1.0.0

### The 1996 and Modern experiences

- **Two buttons on the General tab** set every setting at once: **1996 experience** (the game's own drawing, as in 1996, with the camera, menu and crash fixes) or **Modern experience** (the Modern renderer with everything on). Change anything you like afterwards. Windows 95, 98 and ME start with the 1996 experience.
- **The tabs have been reorganised:** General, Display, Renderer, Data, Audio, Input, Menus, Advanced and Updates, with a short reminder when you hover over any setting and the full explanation in Help (F1).

### Getting started

- **The game files are checked before the first start.** If they're missing or not right, the launcher says what's wrong and offers to run `Install Game Files.bat`.
- **`Install Game Files.bat` can download the two zips itself** from myabandonware.com, checks them, installs the game and rips the CD music.
- **Updates tab:** the launcher can check for a newer release here (automatically, if you like) and take you to the Releases page.

### Display

- **Resolution** now lists real sizes: your screen's own size, and its half, quarter and eighth (for example "1920x1080 (Full)" and "960x540 (Half)"), then the game's own Low (320x200) and High (640x480). **Half** is the default: it keeps the chunky look of the game and runs fast everywhere. Where half would be smaller than 640x480 (the Steam Deck, 1366x768 laptops), it's Full.
- **Native widescreen** decides the shape: untick it for 4:3 sizes (the scaling aspect follows).
- **Nearest scaling** is now the default for both experiences: plain, sharp pixels rather than the slightly softened Sharp. The other scalers are still there if they suit your screen better.
- **Windowed** play opens the largest window that fits in 85% of your screen at a size the races and menus enlarge to by whole numbers (1216x912 in 4:3 on a 1080p screen, 1408x800 widescreen). Alt+Enter switches it to full screen and back.
- **The menus** keep their 1996 shape in the middle of the screen, as tall as whole numbers allow, with their backgrounds extended to fill the rest, top and bottom as well as left and right. The race-choosing globe's screen has square pixels, so the globe is round.
- **The title picture at the start** keeps its widescreen version on 16:9 screens; on 16:10 screens such as the Steam Deck, the 1996 picture itself fills the screen.
- **Frame rate:** a **Target** of your display's refresh rate by default, with automatic frame pacing, and an optional **FPS counter** (Advanced tab).
- **HUD:** a new group with HUD size and the new **HUD colour fix** (on by default): FINAL LAP, MISSED CHECK and WRONG WAY are white on every track, as DAMAGE is. In 1996 they took each track's own grey, which is darker or tinted on some tracks.

### The Modern renderer

- **Full colour, always:** smooth sky gradients and smooth shading, with **Increase colour depth** (on by default), which brightens the highlights for today's screens.
- **Distance fog:** the far ground and everything on it fade into the track's haze (or the horizon's colour), so nothing pops into view at the edge of the draw distance.
- **Ground lighting and hill shadows:** every track has a sun, which only lit the objects in 1996. Now the ground is lit by it too, with slopes facing it brighter and long shadows behind the hills.
- **Smooth object lighting** at every distance (the 1996 switch from flat to smooth lighting as objects came near is gone), with Flat and Original (1996) as options.
- **Split screen** now uses the Modern renderer properly: it fills the screen, with the new dashboard, PAUSED and "End Race?" in each player's view, and the fog and ground lighting in both.
- **Menu vehicles and characters** drawn at a higher resolution (Menus tab, Vehicles and characters resolution): Higher (the default), Highest, or Original (1996). **The results screen** shows the six vehicles to one scale, so a Beetle is bigger than a Mini.
- **Faster drawing** on PCs with several processor cores (Drawing threads, Advanced tab).

### Engine fixes (Modern renderer, unless noted)

- **Steady object textures:** buildings' and vehicles' textures no longer shift as the camera moves.
- **Join barrier and block runs, Join tunnel sections and Tunnel draw order:** no more slits of sky between barriers and tunnel sections, or grass showing through tunnel walls.
- **Flat object face lighting:** billboards, fences, signs, flags, start banners and leaves are drawn from both sides, and the 1996 engine never worked out how to light their corners, so close up they showed stray gradients (under the trackside billboards, along Australia's construction fence). All 109 such pieces of scenery are now lit face by face, as the developers lit the Arctic's billboards, the billboards' grey panels among them.
- **Reinstate colour animation** (both experiences): Hawaii, Italy, Venus and Spain cycle some of their colours again, as in the DOS version. The 1996 Windows version lost this.

### Data: fixes to the tracks and models

The **Data** tab fixes slips in the game's own files. Your game's files are never changed: the launcher makes corrected copies in a `Data` folder, from your own game, and the game reads those.

- **Broken 3D models that can crash the game** are corrected (both experiences, and on Windows 95, 98 and ME): Italy's statue at the top of the white steps (jumping them crashed the game), the nitro flames, and team 4's driver's close-up head (the attract demo's crash, worked around in 0.1.2, is now fixed in the model itself).
- **Close track gaps:** 1,860 places on 24 tracks where pieces meant to meet were placed a unit apart, so the sky showed through.
- **Fix track collision data:** trucks could drive into the edges of China's jetties, Ireland's hedges, France's chevrons, Scotland's pines and signs, Mars's markers, India's buildings and the river tracks' fences. Now they meet the whole of each object, as it looks.
- **Fix trackside camera positions:** the trackside view (F4) no longer looks out from inside a hill.
- **Japan's missing hay bales** are back, drawn and solid.
- **Less offensive sky colours** (off by default): lighter skies for Italy, Scotland, Australia and Russia instead of the deep purple.

### Cut content

Two tracks the developers left in the game's files, never in its menus, can now be added to the globe (Data tab, off by default):

- **Developer's square:** the developers' own test track, a loop of ramps, decks, tunnels and test pieces, in England.
- **Unfinished city:** a city track that was never finished, with its own buildings and textures, in the USA.

Both play as they were left (Developer's square's recorded opponents drive it as they did in 1996). **Make cut tracks raceable** adds the start line and checkpoints they never had, so laps count and races finish.

### Menus

- **Device** (Menus tab) chooses who runs the menus: **Controller / keyboard** (the default: no mouse pointer, and the mouse is ignored), **Mouse (1996)**, or **Auto** (starts with the mouse, and switches to whichever you use).
- **Define Controls works without a mouse:** Return is OK, and once Respot has its key, OK is selected, so A or Return finishes.
- **The number keys no longer act as menu shortcuts.** They were never documented, and fought with the navigation. You can still type them in a name and give them to a control.
- **Quiet track introductions:** with commentary on, a track's screen plays a spoken introduction from the CD. With the Modern experience, the menus' own sound effects (and their voice clips) no longer talk over it: the globe's OK that takes you there, and anything you choose while it plays, is a soft click instead, and the navigation's click still plays as you move (Menus tab).
- **Menu colour fix** (Modern experience, on by default): each menu screen's colours tinted its white, so the letters, buttons, arrows and tick boxes came out mint on the controls screen, pink on the game screen, blue on the joysticks screen and yellow on the results. Now they're pure white on every screen.
- **Network Play and Modem** need DirectPlay services today's systems don't have, so with the Modern experience they now play an error sound and stay put instead of failing. Split screen works as ever. The **Players** count below them (for network games; split screen is always two players) stays at 2 in the same way.

### Switching away from the game

- **The game stays in the taskbar and in Alt+Tab** on Windows 10 and 11. Once you'd switched away from it, it vanished from both, and only Task Manager could take you back.
- **A race pauses when you switch away** (Alt+Tab, the Windows key), as the Pause key would, so it's waiting for you when you come back: press Pause or Start to carry on. In 1996 the game stood still while you were away and carried on the moment you returned. Not network races, the demo or recordings.

### Crash fixes

- **Italy's statue** at the top of the white steps: jumping the steps crashed or froze the game (fixed in the model, see Data, and with the Modern renderer the engine also leaves out any polygon it can't clip).
- **Italy's tyre smoke** could crash the Modern renderer with Steady object textures.
- **The Arctic's Carstol board** just after the start crashed the Modern renderer: the 1996 drawing code read just past a texture's last row.

### Controllers and keyboard

- **Player 1 and Player 2** (Input tab, formerly Controller) set each player's controls (Auto, Controller or Keyboard) at the start of every session. Using a pad in the menus no longer changes them.
- **Modern TKL keyboard mappings** (Modern experience, on by default): the 1996 keys expect a numeric keypad, which most keyboards no longer have. Player 1 now uses the arrow keys with **Space** for nitro and **Tab** to respot; player 2 uses **W, S, A, D** with **Ctrl** for nitro and **Alt** to respot, left or right alike. Keys you've set yourself in Define Controls are kept, and unticking the box brings back the 1996 keys.
- **Split screen with two controllers:** player 1's controller runs the menus, but on player 2's turn to choose a character and colour, or a vehicle, player 2's controller takes over, and player 1's is ignored until player 2 chooses OK or backs out. And either player can answer END RACE? (before, player 2 could open it but only back out).
- **The globe chooses the track it shows:** with a controller or the keyboard, OK on a track the globe has turned to now chooses that track, and OK again goes on. Before, once a track was chosen, OK went on with it whatever the globe showed (often Kenya).
- **Button 2 (B) respots your vehicle** in a race, for each player on their own joystick. In 1996 it did nothing. Pressing B to answer END RACE? doesn't respot you when the race carries on.
- **Accelerate / brake:** the triggers (the default) or the stick up and down, as with the original joystick.
- **Hundreds more pads without XInput** have their buttons mapped, thanks to SDL_GameControllerDB.

### Smoother camera

- **Curved motion:** with interpolation, the vehicles and camera follow a smooth curve through the physics steps, so their speed changes gradually.
- **The other views are smooth too:** the orbit views, looking around from the cab, and the moves between views no longer step 35 times a second.
- **The mouse turns the race camera by the same amount at any frame rate** (above 35 frames a second, some of its movement was lost).
- **Extra smoothing** (Light, Medium or Strong; Medium with the Modern experience) softens the camera further.

### Other changes

- The car select screen's seats and dashboards no longer show the widened background through them in widescreen menus.
- The multi-player screen's faces animate with the Players row, not Modem.
- On the results screen, OK is selected first.
- Kenya's far ground reaches a little further at the screen's edges.
- Big Red Launcher closes when the game does, instead of coming back.
- Big Red Launcher follows Windows' display scaling, and may be taller than 640x480 on Windows 2000 onwards.
- Help file, `README.txt` and `BRRFIX.INI` updated throughout, with the tracks called by their names (Italy, the Arctic) rather than the game's file names.

## DOS patch 1.0.0

- **Broken 3D models corrected:** Italy's statue, the nitro flames and team 4's driver's head, as on Windows. BRRPATCH corrects them in `CITY4.LEV`, `INGAME.WAP` and `TEAMS.TEA`, keeping the originals as `CITY4.ORI`, `INGAME.ORI` and `TEAMS.ORI`. It asks first, and if you say N, explains what can happen and asks once more.
- **Joystick button 2 respots** in a race, as on Windows.
- **Define Controls works without a mouse:** Return is OK, and once Respot has its key OK is selected.
- **The number keys no longer act as menu shortcuts** when the menu navigation is on.
- **The globe chooses the track it shows:** button 1 or Return on a track the globe has turned to chooses that track instead of going on with the one chosen before.
- **Using the joystick in the menus no longer changes player 1's controls:** choose them in Options, Joysticks, as in 1996.
- **The Python patcher is now BRRPATCH itself** (`PYTHON\BRRPATCH.PY`, for Linux and macOS): the same questions, the same fixes made in place, the same `.ORI` copies and the same files, byte for byte. Give it the folder you mount as C: in DOSBox.

## Updating

- **Big Red Launcher:** unzip `big-red-launcher-1.0.0.zip` over your Big Red Launcher folder: your `Game` and `Music` folders stay as they are. Windows will ask whether to replace `BRRFIX.INI`, which holds your saved settings. Many settings are new or have moved in 1.0.0, so the simplest way to start fresh is to press **Modern experience** (or **1996 experience**) on the General tab afterwards, then Save. If you keep your own `BRRFIX.INI`, the new settings take their defaults.
- **DOS patch:** copy the new `BRRPATCH.EXE` over the old one and run `BRRPATCH`: it recognises a `RACING.EXE` patched by 0.1.0 or 0.1.1 and updates it from the saved original, `RACING.ORI`. Keep the `.ORI` files: they're needed to update or undo the patch.
- **If you used 0.1.x's Python patcher:** it wrote a separate `BRRFIX.EXE` and left `RACING.EXE` alone. Delete `BRRFIX.EXE`, run the new `PYTHON/BRRPATCH.PY`, and start the game with `RACING` as usual.

## What you need

Both fixes only support the v2.25 patched version of the game, the last (and only) official update. The easiest way to get it is by downloading the two zips from [myabandonware.com](https://www.myabandonware.com/game/big-red-racing-2n8) (on Windows 10 and 11, `Install Game Files.bat` can do this for you). You'll need the "Disc Image" rather than the "RIP Version", as the disc image includes the original CD audio tracks:

| File | SHA-256 |
|---|---|
| `Big-Red-Racing_DOS_EN_Disc-Image.zip` (the original CD) | `939bc520975eb25d05c03e08b850de8cc1a1f7f0549600d5188a2666a78d4187` |
| `Big-Red-Racing_Patch_DOS_EN_Patch-v2-25.zip` (the official v2.25 patch) | `45dbe0b0eb3fac985241b292ef95098f7851689e931361e18303168277fda7d6` |

Both fixes check the game's files and refuse any other version, changing nothing:

| File | Size (bytes) | SHA-256 |
|---|---|---|
| `WINRACE.EXE` (Windows) | 534,016 | `c0274f1248d552f09310a489cc34bc04a7e03f9485f40d24549b3a729752ecaa` |
| `RACING.EXE` (DOS) | 629,472 | `5186af0605ea87dfb8aee3463ff24acc259118fab611b07ec6e56b9f46c52636` |

## Installing

- **Windows 10 and 11:** unzip `big-red-launcher-1.0.0.zip` into a folder of its own and start `Big Red Racing.exe`. The first time, it checks the game files and offers to run `Install Game Files.bat`, which can download the two zips for you.
- **Windows 95, 98 and ME:** set up the folder on a newer PC with `Install Game Files.bat` and copy it across, or copy your own installed game into its `Game` folder. You can leave out `CNCDD.DLL`, `ddraw.ini`, `Shaders`, `PATCHNT.DLL` and `DPLAY.DLL`: those versions' own DirectX draws the game and has DirectPlay. Start the game with `Big Red Racing.exe`, not `WINRACEP.EXE`.
- **Steam Deck and Linux:** set up the folder on a Windows PC and copy it across (or install the game yourself into its `Game` folder), then add `Big Red Racing.exe` to Steam as a non-Steam game and choose a Proton version.
- **DOS:** copy `BRRPATCH.EXE` next to `RACING.EXE` and run `BRRPATCH`. On Linux and macOS, run `python3 PYTHON/BRRPATCH.PY` with your DOSBox game folder.

The full details are in each zip's `README.txt` / `README.TXT`, and the launcher's `Big Red Launcher Help.txt`.

## Known issues

- Windows' SmartScreen may warn about `Big Red Racing.exe` and `Install Game Files.bat` the first time, as they aren't signed: choose "More info", then "Run anyway".
- `Install Game Files.bat` needs Windows PowerShell 5.1 (Windows 10 and 11), so it doesn't run under Linux, Proton or Windows 95, 98 and ME.
- The game draws in software: Full resolution on a large screen and the furthest draw distances cost frame rate on slower PCs (choose Half, the default, or a shorter draw distance if so).
- Some objects can still flicker in front of things behind them now and then, an engine limitation only partly fixed so far.
- If your pad's buttons aren't mapped, please tell us which pad it is in [Issues](https://github.com/reeshub/brrfix/issues), with `BRRFIX.LOG` (Advanced tab, Log).

## Thanks

- Paul and Peter Ranson - and everyone else at Big Red Software for creating this amazing game!
- Phillip Allsopp - and others - of Virtek International Corporation, who created the 3D-Ware engine used in *Big Red Racing*.
- [cnc-ddraw](https://github.com/FunkyFr3sh/cnc-ddraw) by FunkyFr3sh, which draws the game on modern Windows, Wine and Proton.
- [dr_flac](https://github.com/mackron/dr_libs) by David Reid and [stb_vorbis](https://github.com/nothings/stb) by Sean Barrett, which play the music.
- [SDL_GameControllerDB](https://github.com/mdqinc/SDL_GameControllerDB) by Sam Lantinga and its many contributors, which Big Red Launcher uses for pads without XInput.
- [FLAC](https://xiph.org/flac/) (Xiph.Org) and [FFmpeg](https://ffmpeg.org) (builds by [gyan.dev](https://www.gyan.dev/ffmpeg/builds/)), which `Install Game Files.bat` can download to convert the music.
- The menu navigation sounds "UI Click Deep", "UI Click Soft" and "UI Error Pop": sound effects by [SoundShelfStudio](https://pixabay.com/users/soundshelfstudio-46480698/) from [Pixabay](https://pixabay.com/sound-effects/).

Big Red Launcher and the DOS patch are free software under the GNU General Public License, version 3 or later. *Big Red Racing* itself is not included, and remains the property of its rights holders.
