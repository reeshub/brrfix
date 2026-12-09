# Big Red Racing - Now Fit For The 21st Century!

<img src="media/splashscreen-wide.jpg" alt="New native widescreen artwork for 2026!" width="100%">

### BRRPATCH and Big Red Launcher - free, open source software DOS and Windows utilities by [ctrl-alt-rees](https://ctrl-alt-rees.com) for *Big Red Racing*, a quirky and ridiculous 1996 DOS/Windows racer developed by Big Red Software and published by Domark.

### DOS / Windows:

- Vastly improved in-game camera movement - the notorious stuttering is a thing of the past!
- Extensive bugfixes for broken 3D models and tracks!
- Brand new joystick menu navigation system!

### Modern Windows / Wine / Proton Only:

- WINRACE.EXE actually runs in modern Windows / Wine / Proton!
- Extensive patching for various 3D engine bugs!
- Native widescreen and higher resolution rendering!
- Vastly increased draw distance!
- Improved shadows and shading!
- Support for modern XInput controllers - with vibration!
- Playback of ripped CD audio!
- Access to cut content including the devs' test track and an unfinished city!

...and a whole lot more, lovingly designed by a huge fan of the original game with a focus on authenticity and preserving the game's "unique" character - everything still running on an updated and expanded version of the original Virtek 3D-Ware rendering engine from 1996!

<table>
  <tr>
    <td><img src="media/screenshot-big-red-racing-comparison1-1996-windows-lowres.jpg" alt="Big Red Racing Germany race start line - original 320x200 fullscreen mode" width="100%"><p align="center"><small>Windows 1996 low res mode</small></p></td>
    <td><img src="media/screenshot-big-red-racing-comparison1-modern-windows.jpg" alt="Big Red Racing Germany race start line - native widescreen 1600x900 with all enhancements" width="100%"><p align="center"><small>Patched by Big Red Launcher</small></p></td>
  </tr>
  <tr>
    <td><img src="media/screenshot-big-red-racing-comparison2-1996-windows-lowres.jpg" alt="Big Red Racing Germany race valley - original 320x200 fullscreen mode" width="100%"><p align="center"><small>Windows 1996 low res mode</small></p></td>
    <td><img src="media/screenshot-big-red-racing-comparison2-modern-windows.jpg" alt="Big Red Racing Germany race valley - native widescreen 1600x900 with all enhancements" width="100%"><p align="center"><small>Patched by Big Red Launcher</small></p></td>
  </tr>
</table>

Yup - believe it or not, that's just a patched version of the original Virtek 3D-Ware 2.0 renderer from 1996. 95% of the code is completely untouched (only 6 of 131 functions completely replaced, a further 45 with minor changes - some as small as 1 byte!)

The original 3D models and on-screen graphics are all original 1996 assets too. The only new graphic is the widescreen splash screen you see at the top of this README.

See [SCREENSHOTS.md](SCREENSHOTS.md) for more info and screenshots.

## Big Red Launcher for Windows / Wine / Proton

A comprehensive launcher and patching utility that runs the game's original Windows version on Windows 10 and 11 - and on Linux (including the Steam Deck) through Wine or Proton. It can apply various fixes as detailed below, and even offers an optional "Modern" rendering engine - oh, and it's still compatible with Win9x!

<table>
  <tr>
    <td width="33%"><img src="media/screenshot-brl-1-general.png" alt="Big Red Launcher screenshot - General tab" width="100%"><p align="center"><small>Select an authentic 1996 or modern experience</small></p></td>
    <td width="33%"><img src="media/screenshot-brl-2-display.png" alt="Big Red Launcher screenshot - Display tab" width="100%"><p align="center"><small>High resolution and native widescreen support</small></p></td>
    <td width="33%"><img src="media/screenshot-brl-3-renderer.png" alt="Big Red Launcher screenshot - Renderer tab" width="100%"><p align="center"><small>Virtek 3D-Ware renderer bugfixes and enhancements</small></p></td>
  </tr>
  <tr>
    <td width="33%"><img src="media/screenshot-brl-4-data.png" alt="Big Red Launcher screenshot - Data tab" width="100%"><p align="center"><small>Bugfixes and enhancements for tracks & 3D models</small></p></td>
    <td width="33%"><img src="media/screenshot-brl-5-audio.png" alt="Big Red Launcher screenshot - Audio tab" width="100%"><p align="center"><small>Audio bugfixes and CD tracks from local rips</small></p></td>
    <td width="33%"><img src="media/screenshot-brl-6-input.png" alt="Big Red Launcher screenshot - Input tab" width="100%"><p align="center"><small>Modern controller support with vibration & triggers</small></p></td>
  </tr>
  <tr>
    <td width="33%"><img src="media/screenshot-brl-7-menus.png" alt="Big Red Launcher screenshot - Menus tab" width="100%"><p align="center"><small>Controller menu navigation & high-res models</small></td>
    <td width="33%"><img src="media/screenshot-brl-8-advanced.png" alt="Big Red Launcher screenshot - Advanced tab" width="100%"><p align="center"><small>Control game ticks, threads, and frame pacing</small></td>
    <td width="33%"><img src="media/screenshot-brl-9-updates.png" alt="Big Red Launcher screenshot - Updates tab" width="100%"><p align="center"><small>Launcher checks for updates automatically</small></td>
  </tr>
</table>

### Included Fixes & Enhancements
- **WINRACE.EXE now actually starts and runs on modern Windows and Wine / Proton:** As a bare minimum, Big Red Launcher patches the original executable's broken file headers, bypasses a "privileged instruction" crash caused by a hardware call no longer permitted in modern Windows, bypasses the 256 colour mode check for windowed mode, and (on modern Windows) bundles cnc-ddraw, a compatibility wrapper for DirectDraw, which has been hand-tweaked by the author for this project.
- **Fix the jittery camera:** For years, it was believed that the game's stuttery performance on faster systems was a result of the physics engine being tied to the system's clock. It turns out that this isn't strictly the case (you can read more about this in the included documentation, if you like). Big Red Launcher can (optionally, enabled by default) patch the game to hugely increase the in-game camera's positioning fidelity and update speed. The physics engine is independent of this, so the game plays exactly the same (quirks and all).
- **"1996" vs. "Modern" experience:** Both options use the game's original 1996 Virtek 3D-Ware renderer for maximum authenticity. The 1996 mode keeps it simple with a limited selection of fixes, while the modern experience goes all out with a whole host of tweaks, like native widescreen support, full colour with improved gradients and shading, hugely improved draw distance, level geometry fixes, and a lot more. Again, the golden rule of development was to retain the original feel of the game even with this major overhaul, and I feel that I've succeeded in this.
- **CD music:** Supports ripped tracks (FLAC, Ogg Vorbis or WAV). This is (optionally) supported in both the 1996 and Modern experiences with the help of the included open source [dr_flac](https://github.com/mackron/dr_libs) and [stb_vorbis](https://github.com/nothings/stb) libraries. Or you can stick your original CD in the drive and listen to that - or indeed any audio CD of your choice, just like back in the day. Scripts are included to rip and convert these tracks from the myabandonware.com disc image.
- **Other in-game audio improvements:** The DOS build of the game used the Miles Audio engine, supporting panning (competitor vehicle audio moves left to right depending on their position relative to the player), and varying volume levels depending on distance. It turns out that both were broken in the 1996 Windows DirectSound implementation - in fact, audio was pretty broken overall in `WINRACE.EXE`. There are now (optional) fixes for these issues and more. The game's 8 sound channels can also optionally be expanded to 16 or 32 for a more immersive experience.
- **Modern controllers** (XInput), with remapped triggers for accelerate / brake, vibration, and menu navigation support. It's now possible to play the entire game without ever touching a keyboard or mouse for the first time ever - very handy for Steam Deck and Big Picture Mode couch gamers!
- **Bugfixes galore:** Sadly, nobody's perfect, and surprisingly that also applies to the devs of *Big Red Racing*. But we can certainly fix the original bugs I've discovered while mercilessly pulling this game apart - and it's all the better for it. Bugfixes for menus, the HUD, the renderer, and the game files themselves.
- **Cut content restored:** The developers left a physics test track and an almost-complete unknown city in the game's files. Big Red Launcher restores these and makes them accessible again, with a further collection of fixes for each to make them actually raceable! More cut content coming in future releases as I discover it.

<table>
  <tr>
    <td><img src="media/screenshot-big-red-racing-cutcontent-city1-modern-windows.jpg" alt="Big Red Racing cut content - unfinished city track" width="100%"><p align="center"><small>Restored cut content: a mostly complete city...</small></p></td>
    <td><img src="media/screenshot-big-red-racing-cutcontent-devtesttrack1-modern-windows.jpg" alt="Big Red Racing cut content - the developers own test track with its weird jumps and geometry" width="100%"><p align="center"><small>... and the devs' own physics playground, used for internal testing.</small></p></td>
  </tr>
</table>

Did I mention that all tweaks can be toggled on or off depending on how you'd like to experience the game? Big Red Launcher is also designed to support all versions of Windows from 95 onwards, and supports resolutions as low as 640x480. Wine and Proton are first class citizens - this project was developed almost entirely on [Bazzite](https://bazzite.gg) (with thorough additional playtesting on real MS-DOS 6.22 and Windows 9x machines, Windows 10 and 11, an M5 MacBook Air and a super low-end Ubuntu machine, among others).

In all cases, the original game files are left as they are: the launcher creates and runs its own patched copies and these can be reverted at any time.

This project is fast moving, so for the latest features and bugfixes please consult the release notes on the [Releases](https://github.com/reeshub/brrfix/releases) page.

See [SCREENSHOTS.md](SCREENSHOTS.md) for more info and screenshots.

### Quick Start on Windows 10 or 11

- Download the latest `big-red-launcher-<version>.zip` from the [releases](releases) page and unzip it.
- Run `Big Red Launcher.exe`.
- Accept the *Windows SmartScreen* warning - this should only appear once.

On first launch, the game files will be checked. If they don't look right - or don't exist - you will be prompted to get them from [myabandonware.com](https://www.myabandonware.com/game/big-red-racing-2n8) and rip the CD audio tracks via the `Install Game Files.ps1` PowerShell script. Right-click it and choose *Run with PowerShell* (on Windows 11 this may be under *Show more options*) - double-clicking it just opens it in Notepad:

<img src="media/screenshot-game-files-bat.png" alt="Game file batch script" width="100%" style="margin-bottom: 0.5em;">

Big Red Launcher then runs. When pressing "Play", it creates a patched copy of the original 1996 `WINRACE.EXE` - and specific fixed game files as appropriate - and starts the game. Once happy with your settings, the launcher can be skipped using the "Skip this window next time" option so that it launches straight into the game on future runs.

**Again, Windows Defender SmartScreen will almost definitely warn that *Big Red Launcher* came from the internet: choose "More info", then "Run anyway". You'll only have to do this once.**

If you already have the game installed and patched to v2.25 using the original patch, copy the whole shebang into a folder called `Game` alongside Big Red Launcher and it should be able to work with it. Optionally, you can also place the CD's audio tracks in `Music` (named `track[02-38].[wav/ogg/flac]`) and it can play those too.

### Quick Start on Steam Deck / Linux

- `Install Game Files.ps1` needs Windows PowerShell, which isn't supported under Wine or Proton. Currently, the easiest way to get everything onto your Linux machine or Steam Deck is to follow the above instructions for Windows 10 / 11 and copy the whole folder across.
- Then, in Steam: *Games > Add a Non-Steam Game to My Library*, choose `Big Red Racing.exe`, and under *Properties > Compatibility* pick a Proton version. 11.0-3 was used for testing - the latest as of the time of writing - but it shouldn't require anything special. No launch options are needed.

*Note that there are plans to include scripts to automate this process - as well as the creation of a [Lutris](https://lutris.net/) installer - for a future release. This is high priority.*

### Quick Start on Windows 95, 98 and ME

Big Red Launcher is supported, but limited to the Original renderer and a handful of tweaks: see `README.txt` in the zip.

So why run it under Win9x? Well, you'll still get:

- The improved, smoother in-game camera
- Various engine and game file fixes
- Access to the cut content
- Support ripped CD music (you'll need a fast machine for this)
- Keyboard / controller menu navigation

Note that some Big Red Launcher tweaks rely on modern Windows - or would run extremely poorly on period hardware - so they're hidden as appropriate when running under Windows 9x. You can still edit the INI file to try these out if you like breaking things for fun (trust me, I can relate).

Unfortunately `Install Game Files.ps1` needs Windows PowerShell, which isn't supported in Win9x. The easiest way for now is to follow the quick start for Windows 10 / 11 above on a modern Windows system and copy the resulting folder over - or if you already have the game installed and patched to v2.25 using the original patch - copy the whole shebang into a folder called `Game` alongside Big Red Launcher and it should be able to work with it. Optionally, you can also place the CD's audio tracks in `Music` (named `track[02-38].[wav/ogg/flac]`) and it can play those too.

### Note on MacOS

*Big Red Launcher* has also been successfully tested under MacOS Tahoe running [the official MacOS build of Wine](https://github.com/Gcenx/macOS_Wine_builds) - and the launcher and game itself were found to run perfectly.

<p align="center">
<img src="media/screenshot-big-red-racing-modern-macos-wine.jpg" alt="Big Red Racing running under MacOS courtesy of Wine" width="100%">
<small>The game runs at 55-60FPS at a native 16:10(ish) 2560x1664 resolution with all modern enhancements enabled under MacOS Wine</small>
</p>

Unfortunately `Install Game Files.ps1` needs Windows PowerShell, which isn't supported in Wine. The easiest way for now is to follow the quick start for Windows 10 / 11 above on a modern Windows system and copy the resulting folder over, or drop an existing Big Red Racing V2.25 installation into a `Game` subfolder alongside the launcher. Optionally, you can also place the CD's audio tracks in `Music` (named `track[02-38].[wav/ogg/flac]`) and it can play those too.

*Note that I intend to include an automated MacOS installation script in a future release.*

## BRRPATCH for DOS 6+ / DOSBox

A script that applies camera and joystick fixes to the game's DOS version, for an optimal experience on vintage hardware and in modern DOSBox.

<img src="media/screenshot-dosbox-brrpatch.png" alt="BRRPATCH Big Red Racing DOS patching utility" width="100%">

### Included Fixes & Enhancements
- More fine-grained camera movement to eliminate stutter / judder.
- 2x faster drawing on fast machines / DOSBox - screen redraw decoupled from physics ticks.
- Eliminated screen tearing - frames drawn at the start of vertical retrace.
- Faster camera catch-up further smooths camera movement.
- Comprehensive joystick menu navigation system eliminates the need to use the mouse to get into a game.
- Bugfixes for broken game files (tracks and models) that can cause occasional crashes.

Please see the [BRRPATCH README](src/dospatch/README.txt) for comprehensive up-to-date information.

### Quick Start on DOS / DOSBox

- Download the latest `brr-dos-patch-<version>.zip` from the [releases](releases) page and unzip it.
- Copy `BRRPATCH.EXE` into the game folder and run it.
- Answer the questions to apply the desired patches.

BRRPATCH then patches `RACING.EXE` (keeping the original as `RACING.ORI`) and starts the game. Run it again to change your choices, or `BRRPATCH /U` puts the original back.

This project has now been tested and [officially endorsed by the DOSBox team!](https://github.com/dosbox-staging/dosbox-staging/wiki/Game-issues#brrfix-wobbly-camera-patch-for-the-dos-version-of-big-red-racing) Nestled between Blake Stone: Aliens of Gold and Beneath A Steel Sky - high praise indeed!

**On modern Windows, Big Red Launcher's "Patch the DOS version" button does the same, and the zip also includes a Python version for Linux and macOS DOSBox users.**

## Obtaining a copy of the game

Both fixes only support the v2.25 patched version of the game, the last (and only) official update. The included scripts are designed to check for the following files, originally distributed by [myabandonware.com](https://www.myabandonware.com/game/big-red-racing-2n8):

**File:** `Big-Red-Racing_DOS_EN_Disc-Image.zip`

**SHA-256:** 939bc520975eb25d05c03e08b850de8cc1a1f7f0549600d5188a2666a78d4187


**File:** `Big-Red-Racing_Patch_DOS_EN_Patch-v2-25.zip`

**SHA-256:** 45dbe0b0eb3fac985241b292ef95098f7851689e931361e18303168277fda7d6

## Intro Video

The intro video from the DOS version of Big Red Software's 1993 DOS / Windows racing game Big Red Racing, featuring footage from the game and the song "Let It Roll" by Hangnail.

<iframe width="560" height="315" src="https://www.youtube.com/embed/1VZZuvsNtaI" frameborder="0" allow="accelerometer; autoplay; clipboard-write; encrypted-media; gyroscope; picture-in-picture" allowfullscreen></iframe>

This was converted from the game's original INTROSND.RPL using a custom converter for the game's original Escape 122 codec - a proprietary video codec that was - oddly - only ever used for this game's intro video. My converter decodes the original frames, losslessly upscales them to 6x their original resolution (native DOS 320x200 - 1920x1200) and then uses ffmpeg to convert to MP4 at the maximum possible quality (CRF 0). Pixel aspect is preserved at the original 4:3, as the game would have appeared on monitors of the time.

More info on the original codec can be found on [MultiMediaWiki](https://wiki.multimedia.cx/index.php?title=Escape_122).

As for Hangnail? No idea...

## AI / LLM Disclosure

If you're not familiar with my work (and why would you be?), I'm a professional software developer with over 20 years' experience. That said, I have neither the time nor inclination to learn the ins and outs of Watcom's particular 1990s flavour of the C programming language, and I just wanted to get on and play one of my favourite childhood games. As this AI thing has completely turned my industry on its head in recent years, I also wanted to learn about agentic coding in the process.

To that end, I used Claude Opus 5.5 running under VS Code CoPilot extensively in this project.

That said, this is very much a human-directed project, with all code changes thoroughly vetted and tested at every step. If anything comes up that I don't understand, I do my own research. I've learned an awful lot about DOS and Windows 9x game development as a result and strive to understand any and all changes made to the game's code - to the best of my ability. I feel that this is reflected in the quality of the end product.

I appreciate that this new technology is controversial, so I wanted to be 100% transparent about this. I'll be covering the entire process in detail on [my YouTube channel](https://www.youtube.com/ctrlaltrees) in due course.

## Credit

*Big Red Racing* was created by Big Red Software of Leamington Spa and published by Domark. While the game is officially considered "abandonware", the copyright to all *Big Red Racing* game assets remains with the original rights holders. You will need to provide an original copy of the game (details below) to use these tools.

> **This project is under very active development.** Please report anything that doesn't work in [Issues](issues), with the `BRRFIX.LOG` file from next to `Big Red Racing.exe` (tick "Log" on the launcher's Advanced tab to generate this).

## Building from source

See [BUILDING.md](BUILDING.md).

## Licence

Big Red Launcher, BRRPATCH and the rest of this repository's own code are free software: you can redistribute them and/or modify them under the terms of the GNU General Public License as published by the Free Software Foundation, either version 3 of the License, or (at your option) any later version. They are distributed in the hope that they will be useful, but WITHOUT ANY WARRANTY; see [LICENSE](LICENSE) for the details.

*Big Red Racing* itself is not included, and remains the property of its rights holders. The parts by others keep their own licences: see [THIRD-PARTY.txt](THIRD-PARTY.txt).

## Thanks

- Paul and Peter Ranson - and everyone else at Big Red Software for creating this amazing game!
- Phillip Allsopp - and others - of Virtek International Corporation, who created the 3D-Ware engine used in *Big Red Racing*.
- [cnc-ddraw](https://github.com/FunkyFr3sh/cnc-ddraw) by FunkyFr3sh, which draws the game on modern Windows, Wine and Proton.
- [dr_flac](https://github.com/mackron/dr_libs) by David Reid and [stb_vorbis](https://github.com/nothings/stb) by Sean Barrett, which plays the music.
- [SDL_GameControllerDB](https://github.com/mdqinc/SDL_GameControllerDB) by Sam Lantinga and its many contributors, the community's list of which button is which on hundreds of game pads, which Big Red Launcher uses for pads without XInput.
- [FLAC](https://xiph.org/flac/) (Xiph.Org) and [FFmpeg](https://ffmpeg.org) (builds by [gyan.dev](https://www.gyan.dev/ffmpeg/builds/)), which `Install Game Files.ps1` can download to convert the music.
- The menu navigation sounds "UI Click Deep", "UI Click Soft", and "UI Error Pop": Sound Effects by <a href="https://pixabay.com/users/soundshelfstudio-46480698">SoundShelfStudio</a> from <a href="https://pixabay.com">Pixabay</a> - used for controller / keyboard menu navigation.
