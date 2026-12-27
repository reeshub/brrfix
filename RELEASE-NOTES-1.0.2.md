# Big Red Racing fixes 1.0.2 - The "Mind The Gap" Release

There are two - count 'em - **two** headline features for this release, in addition to the usual plethora of smaller fixes and enhancements:
- Gaps in level geometry now entirely fixed in-engine with an overhauled gapfix!
- Expanded original lighting model gives everything a proper shadow based on the game's pre-existing sun position!

All in-game objects (trees, cones, signs, fences etc), buildings, and vehicles now implement the new lighting model that was previously only applied to the ground. Hills, buildings, bridges, tunnels, signs and the vehicles themselves now cast soft shadows of their own shape instead of 1996's black squares. The lines of daylight between polygons that were supposed to be solid are now completely eliminated (ie around tunnel entrances), the race HUD is redrawn to stay sharp at today's resolutions, engine audio loops properly as it did in the original DOS executable, and several tracks get specific data fixes of their own.

The added overhead of the new lighting emphasized some inefficiencies in the 1996 drawing code, so the renderer has also had a performance pass to keep things ticking along smoothly.

**Note** that this release's improvements only apply to machines running the "Modern" experience under modern Windows, Wine, and Proton - the big goal for the next release is to focus on implementing more of these improvements under legacy Windows as well.

The DOS patch is unchanged and stays at version 1.0.0: the file in this release is the one published with 1.0.0, included here in the name of completeness.

Please report anything that doesn't work in [Issues](https://github.com/reeshub/brrfix/issues).

| Download | For | Version |
|---|---|---|
| `big-red-launcher-1.0.2.zip` | The Windows version, on Windows 95 to 11, Linux and the Steam Deck (Proton) | Big Red Launcher 1.0.2 |
| `brr-dos-patch-1.0.0.zip` | The DOS version, on MS-DOS 6 and later, Windows 9x's MS-DOS Prompt and DOSBox | DOS patch 1.0.0 (unchanged) |

Neither download contains the game itself: both work on your own copy, patched to v2.25 with the official update.

## Big Red Launcher 1.0.2

### Sunlight and shadows (Modern experience)

- **Sun lighting** (Renderer tab, Medium by default): one light for the ground and everything on it. In 1996 the side of a tree, building or vehicle turned away from the sun dropped to its colour's darkest shade, as if there were no light from the sky. Now objects take the same light as the ground, so a wall and a slope facing the same way match, still in their own painted shades. Choose Strong, Medium, Soft or Original (1996).
- **Sun shadows** (formerly Hill shadows, on by default): previously this only applied to the ground, but now every building, tree, bridge, tunnel and sign casts a shadow from the track's sun, onto the ground, the scenery and the vehicles. Drive under a bridge or past a tall building and your vehicle goes into its shade, and tunnels are dark inside.
- **Vehicle shadows:** each vehicle casts a soft, see-through shadow of its own shape onto the ground, the scenery and the other vehicles, in place of 1996's black squares.
- **Show sun glow in sky** (on by default): the sky brightens softly round the track's sun, so you can see where the light comes from. The sun was always there, it just wasn't drawn in the 1996 release.
- **Menu vehicles and characters** are lit the same way, on car select, the character screen and the results (Menus tab, Use new lighting model, on by default).
- **Pre-race loading fade** (on by default): a race starts on a black screen for about half a second while its lighting and shadows are calculated, then fades in. The countdown waits for it, so nothing pops in or stutters. This also has the added bonus of hiding the "ping" caused by the resolution difference between the menus and the Virtek renderer.
- **Tunnels and bridges lit evenly:** each wall, roof and floor of Italy's long tunnels, and of Italy's and Spain's bridges, is one shade all the way along, instead of a different gradient for every section.

### No more gaps (Modern experience)

- **Close gaps between polygons, rebuilt from scratch:** the tracks are built from separate pieces, and a line of daylight could show where two met, most of all round tunnel entrances and between tunnel sections, barriers, signs and start grids. Now every corner that pieces share is calculated once and drawn at the same pixel for all of them, and the holes the tracks leave in the ground under start grids, ramps and buildings are drawn as ground - just like a modern 3D engine! This replaces 1.0.0's "Join barrier and block runs" and "Join tunnel sections" options, which used a completely different method and never really worked properly.
- **Ground in depth buffer** (new, on by default): every object is now hidden by exactly the ground in front of it, so fences, barriers and tunnels no longer show through hills, and hills are no longer painted over things in front of them - again, like a proper modern 3D engine (Australia's construction site, Hawaii's second tunnel, a barrier on Italy's crest).
- **The camera stays out of the ground:** Previous releases included a fix for some trackside camera positions that were inside the ground, resulting in clipping. This new fix goes one step further to also fix the follow camera. Leaving a tunnel on the higher camera heights - or flying through Hawaii's tunnels - the camera no longer climbs into the solid ground above the roof, which showed flashes of sky. The "Extra smoothing" fix has also been tweaked to start afresh when the view cuts to a trackside camera, so the shot can no longer start inside the ground.
- **Better draw order:** signs on posts draw their post first, and vehicles draw their logos after the bodywork behind them, so neither shows through from a distance.
- **The start markings** no longer flicker with ground lighting (Kenya's, the Arctic's and Russia's among them).

### New HUD art (Modern experience, on by default)

The place, the messages (FINAL LAP and the rest), the damage, the nitro and the track map have been redrawn, with the same lettering, colours and smoothing that they had in 1996. They're also now drawn sharp at the race picture's resolution instead of being integer scaled from 320x200, as per the previous release. The lap counter's pixel font was fine, so that's unchanged. Untick it (Display tab, HUD) for the game's own art.

### Faster drawing (Modern experience)

The new lighting and shadows add a fair amount of overhead, so the game's original Virtek renderer has been made quicker as well: in testing, each race picture now takes about a quarter less time to draw than before this release's speed-ups (about 23 milliseconds down to 17 at the default resolution on my 1920x1080 test machine). The final frames have been extensively compared across all tracks and confirmed pixel-for-pixel identical.

### Tracks and models (Data tab)

- **Distant vehicles in less detail** (both experiences, on by default): Since the last release, the [Epson OEM release (v2.27WR from 1997)](https://archive.org/details/big-red-racing-v227WR) has also been decompiled and thoroughly examined. It turns out that, in this release, 9 vehicles used two simplified models when drawn over a certain distance from the player: the ATV, Beetle, Cat, hovercraft, JCB, Jeep, Mini, plough and Snowcat. This release includes those simpler versions and adds them to its corrected copies of the game's files. You'll see them with the 1996 experience (from about two squares away, as on the Epson CD) and with Object detail's Matched; Highest, the Modern experience's default, always draws the detailed version. `epson_vehicles=0` in `BRRFIX.INI` turns them off, but I'm not sure why you'd want that.
- **Object detail's "Matched" option** now switches model detail twice as far away as the 1996 game did at 640x480 (`detail_distance` in `BRRFIX.INI`, 1 to 8), and draws each model's simplest version all the way to the end of the draw distance for much improved performance.
- **Reinstate driver colours** (Modern experience): Derek "Rabid Dog" Simpkins's hair and Georgio Macchio's hat were supposed to match the vehicle colour you picked in races, as were all players' overalls on the U.S.A. water race when driving the dinghy. The models existed in 1996, but this was never implemented in code. This option fixes this once and for all.
- **Tidy the start lights' glow** (Modern experience): on 14 tracks the "glow" round the lit start lights was drawn as a solid block, which at modern resolutions looks pretty janky. Now the housing round the lit lamps stays dark grey, and the green lamps' highlight ring is a light green.
- **Less offensive sky colours** for Italy, Scotland, Australia and Russia are now on by default (Modern experience).
- **Germany:** the start line is centred between the start-light towers, and the last checkpoint's banner hangs under its footbridge instead of inside it.
- **Australia:** the construction site's crash barriers stand upright, clear of the banner's post, and the ground is solid under the three ramps. This is perhaps the most extensively fixed track alongside Hawaii, as both were riddled with issues.
- **Mars:** the spire's warning lights flash. The 1996 patch notes mention them, but a bug in the track's file prevented the fix from actually working (later fixed properly in the Epson OEM release, this uses the same fix).
- **Hawaii and Australia:** Seems these were a copy and paste job from the U.S.A. track, where they're on grey concrete. The square underneath these has now been appropriately re-textured for each level.
- **Egypt:** no dark red squares under the palm trees and the rocks along the start straight.

### Sound

- **Loop points (bugfix)** (both experiences, on by default): the developers added loop points to the audio files for engines, nitros and water noises. The 1996 DOS executable implemented these, but the Windows executable didn't, as per quite a few other fixes in *Big Red Launcher*. This is now finally fixed. The difference is subtle if you don't know it's there, but it's certainly an improvement.

### Races and menus

- **Finished competitors move when hit** (Modern experience, on by default; single races and tournaments): I know, I know... Not entirely necessary, but it always bugged me that competitor cars could hit the player after the race had finished and send their car flying, but the player couldn't return the favour. This is because the "computer controlled" competitors followed fixed paths and once they crossed the finish line, their physics simulation abruptly stopped running. Now you can get your revenge and smash into them, and they'll react accordingly.
- **Return to globe screen after race** (Modern experience, on by default; Menus tab): after a single race, the results screen now goes back to the globe, ready for the next track, with your vehicle, driver and logo as they were.
- **P pauses** a race and carries it on, with the Modern TKL keyboard mappings, for modern keyboards (ie laptops) without a Pause key.
- **Car select** shows the globe's left and right arrows when you use a pad or the keyboard, to indicate to players that left and right change the vehicle, as this wasn't obvious.
- **All 256 colours** (Modern experience, on by default; Renderer tab): the 1996 Windows version kept 20 of the palette's 256 colours for Windows' own; the DOS version, and now the Modern experience, show all of them. Turns out this doesn't make any difference at all in races, but at least the Developers' test track picture on the track screen gets its proper lilac sky.
- **The 1996 experience** now runs the menus with the mouse, as in 1996 (Menus tab, Device); the Modern experience keeps Controller / keyboard.

### The launcher

- **The Updates tab** checks for a newer release when you open it, rather than every time the launcher starts. Turns out this was triggering false positives in some heuristic-based antivirus applications.
- **A note while the game starts** (saving the settings, then patching the game), which can take a few seconds on some PCs. The amount of times I clicked "Play" multiple times thinking it wasn't actually doing anything...
- **One message for missing game files,** the same on Windows, Wine and Proton.
- **Cut content has a tab of its own,** Content.
- **Fewer reasons for antivirus false positives:** `PATCH.DLL` and `DPLAY.DLL` now carry version information and do nothing if anything other than the game loads them, and the launcher keeps the game files' checksums as plain text.
- **On Windows 95, 98 and ME** the window is now sized for an 800x600 screen (it fit 640x480 before - if your resolution is that low you'll just have to use the Alt key to drag it around - sorry!)

Everything else is as in [1.0.0](https://github.com/reeshub/brrfix/releases/tag/v1.0.0) and [1.0.1](https://github.com/reeshub/brrfix/releases/tag/v1.0.1), whose notes list the earlier fixes and how to install.

## DOS patch 1.0.0

Unchanged.

## Updating from 1.0.1

Unzip `big-red-launcher-1.0.2.zip` over your Big Red Launcher folder: your `Game` and `Music` folders stay as they are. When Windows asks about `BRRFIX.INI` and `GAMEFILES.INI`, you can keep yours: they hold your settings and the note that your game's files have been checked. Settings new in 1.0.2 then start at their defaults; to take all of this release's choices at once (the lighter skies, for example), press **Modern experience** (or **1996 experience**) on the General tab, then Save. Let it replace everything else.

## Known issues

- Windows' SmartScreen may warn about `Big Red Racing.exe` the first time, as it isn't signed: choose "More info", then "Run anyway".
- A few antivirus engines may still flag the launcher's programs until their makers catch up; please tell us in [Issues](https://github.com/reeshub/brrfix/issues) if yours does.
- Virtek is still very much a 1996 software renderer at its core, so the Modern experience's new enhanced lighting and shadows eat up a fair few frames on slower PCs. The biggest wins for performance on lower end machines are:
    - Set "Sun lighting" to "Original (1996)"
    - Untick "Sun shadows"
    - Shorten the draw distance
    - Lower the resolution

## Thanks

- Paul and Peter Ranson - and everyone else at Big Red Software for creating this amazing game!
- Phillip Allsopp - and others - of Virtek International Corporation, who created the 3D-Ware engine used in *Big Red Racing*.
- [cnc-ddraw](https://github.com/FunkyFr3sh/cnc-ddraw) by FunkyFr3sh, which draws the game on modern Windows, Wine and Proton.
- [dr_flac](https://github.com/mackron/dr_libs) by David Reid and [stb_vorbis](https://github.com/nothings/stb) by Sean Barrett, which play the music.
- [SDL_GameControllerDB](https://github.com/mdqinc/SDL_GameControllerDB) by Sam Lantinga and its many contributors, which Big Red Launcher uses for pads without XInput.
- [FLAC](https://xiph.org/flac/) (Xiph.Org) and [FFmpeg](https://ffmpeg.org) (builds by [gyan.dev](https://www.gyan.dev/ffmpeg/builds/)), which `Install Game Files.ps1` can download to convert the music.
- The menu navigation sounds "UI Click Deep", "UI Click Soft" and "UI Error Pop": sound effects by [SoundShelfStudio](https://pixabay.com/users/soundshelfstudio-46480698/) from [Pixabay](https://pixabay.com/sound-effects/).

Big Red Launcher and the DOS patch are free software under the GNU General Public License, version 3 or later. *Big Red Racing* itself is not included, and remains the property of its rights holders.