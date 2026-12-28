# Big Red Racing Screenshots - BRRPATCH & Big Red Launcher

This document is a work in progress.

## Menus

Original 1996 menus (left) vs. patched widescreen menus (right).

Note that the screenshots were taken from a Windows 10 machine running at 1600x900, so the 1996 menus benefit from cnc-ddraw's super sharp upscaling.

The in-game menus were originally designed for the DOS version of the game running at 320x200 and were never redesigned for Windows, so they're slightly stretched vertically. This is how they appear on a period Windows machine. The modern experience via Big Red Launcher adds fixes to correct for this - menus are internally integer scaled to a multiple of 200px high, with the background integer scaled and cropped to fill the screen. Background positions are hand tweaked so text and other important graphics aren't cut off - ie on the track title / intro screens.

Menu text colour is also fixed - the 1996 release was limited to 256 colours, so the developers cleverly worked around this limitation by loading a different palette per screen. The trade-off was that on some screens there weren't enough free slots for pure whites and greys, leading to the menu text taking on the same overall tint as the background. This is now also (optionally) fixed, and there's a corresponding optional fix for HUD elements during gameplay.

Finally, the original 1996 in-menu character and vehicle models can optionally be rendered at a higher resolution using the original Virtek 3D-Ware engine.

<table>
  <tr>
    <td><img src="media/screenshot-big-red-racing-menucomparison1-1996-windows-lowres.jpg" alt="Big Red Racing name entry screen - original 320x200 fullscreen mode"></td>
    <td><img src="media/screenshot-big-red-racing-menucomparison1-modern-windows.jpg" alt="Big Red Racing name entry screen - native widescreen 1600x900 with all enhancements"></td>
  </tr>
  <tr>
    <td><img src="media/screenshot-big-red-racing-menucomparison2-1996-windows-lowres.jpg" alt="Big Red Racing main menu - original 320x200 fullscreen mode"></td>
    <td><img src="media/screenshot-big-red-racing-menucomparison2-modern-windows.jpg" alt="Big Red Racing main menu - native widescreen 1600x900 with all enhancements"></td>
  </tr>
  <tr>
    <td><img src="media/screenshot-big-red-racing-menucomparison3-1996-windows-lowres.jpg" alt="Big Red Racing options menu - original 320x200 fullscreen mode"></td>
    <td><img src="media/screenshot-big-red-racing-menucomparison3-modern-windows.jpg" alt="Big Red Racing options menu - native widescreen 1600x900 with all enhancements"></td>
  </tr>
  <tr>
    <td><img src="media/screenshot-big-red-racing-menucomparison4-1996-windows-lowres.jpg" alt="Big Red Racing joystick setup - original 320x200 fullscreen mode"></td>
    <td><img src="media/screenshot-big-red-racing-menucomparison4-modern-windows.jpg" alt="Big Red Racing joystick setup - native widescreen 1600x900 with all enhancements"></td>
  </tr>
  <tr>
    <td><img src="media/screenshot-big-red-racing-menucomparison5-1996-windows-lowres.jpg" alt="Big Red Racing 1P single race menu - original 320x200 fullscreen mode"></td>
    <td><img src="media/screenshot-big-red-racing-menucomparison5-modern-windows.jpg" alt="Big Red Racing 1P single race menu - native widescreen 1600x900 with all enhancements"></td>
  </tr>
  <tr>
    <td><img src="media/screenshot-big-red-racing-menucomparison6-1996-windows-lowres.jpg" alt="Big Red Racing character select - original 320x200 fullscreen mode"></td>
    <td><img src="media/screenshot-big-red-racing-menucomparison6-modern-windows.jpg" alt="Big Red Racing character select - native widescreen 1600x900 with all enhancements"></td>
  </tr>
  <tr>
    <td><img src="media/screenshot-big-red-racing-menucomparison7-1996-windows-lowres.jpg" alt="Big Red Racing race select - original 320x200 fullscreen mode"></td>
    <td><img src="media/screenshot-big-red-racing-menucomparison7-modern-windows.jpg" alt="Big Red Racing race select - native widescreen 1600x900 with all enhancements"></td>
  </tr>
  <tr>
    <td><img src="media/screenshot-big-red-racing-menucomparison8-1996-windows-lowres.jpg" alt="Big Red Racing England race title screen - original 320x200 fullscreen mode"></td>
    <td><img src="media/screenshot-big-red-racing-menucomparison8-modern-windows.jpg" alt="Big Red Racing England race title screen - native widescreen 1600x900 with all enhancements"></td>
  </tr>
  <tr>
    <td><img src="media/screenshot-big-red-racing-menucomparison9-1996-windows-lowres.jpg" alt="Big Red Racing vehicle select - original 320x200 fullscreen mode"></td>
    <td><img src="media/screenshot-big-red-racing-menucomparison9-modern-windows.jpg" alt="Big Red Racing vehicle select - native widescreen 1600x900 with all enhancements"></td>
  </tr>
</table>

## In-Game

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

## Quality of Life Improvements

New in-game pause message and "End Race?" confirmation, using the animated menu text:

<table>
  <tr>
    <td><img src="media/screenshot-big-red-racing-modern-pause-prompt.jpg" alt="In-game pause message" width="100%"><p align="center"><small>In-game pause message</small></p></td>
    <td><img src="media/screenshot-big-red-racing-modern-end-race-prompt.jpg" alt="In-game race end confirmation" width="100%"><p align="center"><small>In-game race end confirmation</small></p></td>
  </tr>
</table>

## Bugfixes

Extensive fixes for original engine and mapping / modeling bugs.

First up, gapfixes. The original Virtek engine didn't have the precision to be able to place objects tight against each other. It also didn't really support tunnels, with Big Red's developers using a clever workaround to implement them. Unfortunately these issues compounded, resulting in daylight being visible around tunnel entrances and exits:

<table>
  <tr>
    <td><img src="media/screenshot-big-red-racing-gapfix1-1996-windows-highres.jpg" alt="Big Red Racing Italy tunnel showing gaps - original 640x480 fullscreen mode" width="100%"><p align="center"><small>Visible gaps in and around tunnels in the original release...</small></p></td>
    <td><img src="media/screenshot-big-red-racing-gapfix1-modern-windows.jpg" alt="Big Red Racing Italy tunnel showing gaps fixed" width="100%"><p align="center"><small>...patched by Big Red Launcher - lighting fix also shown</small></p></td>
  </tr>
  <tr>
    <td><img src="media/screenshot-big-red-racing-gapfix2-1996-windows-highres.jpg" alt="Big Red Racing Hawaii tunnel showing gaps - original 640x480 fullscreen mode" width="100%"><p align="center"><small>Hawaii's gaps have proven particularly tricky...</small></p></td>
    <td><img src="media/screenshot-big-red-racing-gapfix2-modern-windows.jpg" alt="Big Red Racing Hawaii tunnel showing gaps fixed" width="100%"><p align="center"><small>...again, patched by Big Red Launcher</small></p></td>
  </tr>
</table>

Also, some texturing issues were discovered during testing, which are being addresses on a case-by-case basis:

<table>
  <tr>
    <td><img src="media/screenshot-big-red-racing-texturefix1-1996-windows-highres.jpg" alt="Big Red Racing Hawaii palm tree texture - original 640x480 fullscreen mode" width="100%"><p align="center"><small>These palm trees never had their bases coloured...</small></p></td>
    <td><img src="media/screenshot-big-red-racing-texturefix1-modern-windows.jpg" alt="Big Red Racing Hawaii palm tree texture fixed" width="100%"><p align="center"><small>...but now they do!</small></p></td>
  </tr>
</table>

## Cut Content

Two unlisted tracks were discovered when exploring the game files. These can be re-enabled using Big Red Launcher and then accessed using duplicate USA and England entries on the globe, where the tracks were apparently originally intended to appear.

The first is a fairly large unfinished city - maybe an early abandoned attempt at a "USA" track:

<table>
  <tr>
    <td><img src="media/screenshot-big-red-racing-cutcontent-city1-modern-windows.jpg" alt="Big Red Racing cut content - unfinished city track" width="100%"><p align="center"><small>A mostly complete city</small></p></td>
    <td><img src="media/screenshot-big-red-racing-cutcontent-city2-modern-windows.jpg" alt="Big Red Racing cut content - unfinished city track broken start line" width="100%"><p align="center"><small>The broken start line can be patched!</small></p></td>
  </tr>
  <tr>
    <td><img src="media/screenshot-big-red-racing-cutcontent-city3-modern-windows.jpg" alt="Big Red Racing cut content - was the unfinished city going to be the USA track?" width="100%"><p align="center"><small>Accessible as a duplicate USA track</small></p></td>
    <td><img src="media/screenshot-big-red-racing-cutcontent-city4-modern-windows.jpg" alt="Big Red Racing cut content - unfinished city track title screen" width="100%"><p align="center"><small>The broken track title screen</small></p></td>
  </tr>
</table>

The second is the developers' own test track with all sorts of weird jumps, ramps, and geometry features:

<table>
  <tr>
    <td><img src="media/screenshot-big-red-racing-cutcontent-devtesttrack1-modern-windows.jpg" alt="Big Red Racing cut content - the developers own test track with its weird jumps and geometry" width="100%"><p align="center"><small>The devs' own physics playground, used for internal testing</small></p></td>
    <td><img src="media/screenshot-big-red-racing-cutcontent-devtesttrack2-modern-windows.jpg" alt="Big Red Racing cut content - the developer test track is fun to explore" width="100%"><p align="center"><small>All sorts of weird and wonderful jumps and things</small></p></td>
  </tr>
  <tr>
    <td><img src="media/screenshot-big-red-racing-cutcontent-devtesttrack3-modern-windows.jpg" alt="Big Red Racing cut content - seems the track was originally accessed using the England entry on the globe screen" width="100%"><p align="center"><small>The devs' test track was originally a duplicate "England" track</small></p></td>
    <td><img src="media/screenshot-big-red-racing-cutcontent-devtesttrack4-modern-windows.jpg" alt="Big Red Racing cut content - developer test track title screen" width="100%"><p align="center"><small>...at least this one has a proper title screen!</small></p></td>
  </tr>
</table>

The cut tracks weren't raceable as discovered, but an option in Big Red Launcher adds a start/finish line and checkpoints, among other fixes. Best enjoyed in 2 player split screen, but still fun to explore in single player.

## Big Red Launcher

The control centre for the Windows version of the game - sets various options and applies various patches:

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

On first run, if the game files aren't present - or don't look correct - Big Red Launcher prompts to run the `Install Game Files.ps1` PowerShell script to create its own v2.25 patched installation and rip the CD audio tracks from the disc image:

<img src="media/screenshot-game-files-bat.png" alt="Game file batch script" width="100%" style="margin-bottom: 0.5em;">

Note that this currently only works under modern Windows as it uses PowerShell.

Big Red Launcher is also compatible with Win9x - screenshots to follow.

## BRRPATCH

The DOS patcher is dropped into the game directory and run, and prompts as to which patches should be applied.

<img src="media/screenshot-dosbox-brrpatch.png" alt="BRRPATCH Big Red Racing DOS patching utility" width="100%">

Note that backups are made of all patched files, the original copies can be reverted with `BRRPATCH /U` or by renaming the `[file].ORI` files back to their original extension.

Return to the [README](README.md) or [Download](releases) the latest release.