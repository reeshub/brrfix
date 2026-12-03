Big Red Racing DOS patch
========================

BRRPATCH.EXE fixes the DOS version of Big Red Racing (1996), v2.24 (from the
official v2.25 update), for original PCs and for DOSBox. It patches the game's
RACING.EXE where it is, and keeps the original as RACING.ORI, and corrects
three broken 3D models in CITY4.LEV, INGAME.WAP and TEAMS.TEA, keeping those
as CITY4.ORI, INGAME.ORI and TEAMS.ORI, so you can put them back at any time.

What it fixes
-------------
- No more camera stutter: the 3D engine could only tilt and turn the view in
  steps of 0.35 degrees, so the picture jolted up and down as the camera moved,
  and the camera's lean flicked with every step. The race is now drawn with
  finer angles and a steady lean.
- Smooth movement on fast machines: the game's physics runs 35 times a second;
  the vehicles and the follow camera are now drawn between physics steps, so a
  fast machine shows 70 different pictures a second instead of 35. The same goes
  for the helicopter flyover of the track (View, on the track screen).
- Tear-free frames on fast machines: each frame is shown at the start of the
  screen's vertical retrace (once per refresh: 70 Hz at 320x200).
- A shorter catch-up after a hiccup on fast machines: at most 8 ticks (about a
  tenth of a second) of game time in one frame, instead of 35.
- Two camera calculations that depended on the frame rate.
- Joystick button 2 respots: in a race, button 1 is nitro as it always was, and
  button 2, which did nothing, now does what your respot key does (right Ctrl,
  unless you changed it), for each player on their own joystick. The respot
  key still works too.
- Menu navigation with the joystick or the arrow keys: the menus start this
  way (the main menu after the name has its top item selected and the mouse
  pointer hidden), and in any menu pushing the stick (or an arrow key) up or
  down selects its top item; then up and down step through the items in
  reading order, with a click. Button 1 or Return chooses (and ticks or
  unticks a box), and button 2 or Esc goes back (where Esc quits, it quits;
  button 2 also ends the attract demo and the track's View). A slider (vision
  and texture distance, the CD and effects volumes, each player's damage) is
  one item: left and right move it, a step a push. Only the selected item
  animates, and the headings stay still (inverted, the default), or the
  selected item stops animating (original-ish): BRRPATCH asks which; an item's
  label (such as "PL1:" beside a slider) and a slider's bar and knob go with
  it, and on the keys screen
  the row being set is the selected one. On the keys screen Return is OK (it
  isn't given to a control), and once Respot has its key OK is selected:
  Return or button 1 keeps the keys, Esc or button 2 leaves without them (to
  start again from Accelerate, leave and come back). The globe's Select and the vehicle
  screen's "next" are put away meanwhile (only the mouse needs them). On the
  race, logo and car screens left and right still change them, as the arrow
  keys did. On the globe button 1 works as Return (the first press chooses the
  track, the second goes on, or chooses another track if the globe has turned
  to one), and the next screen starts on Race. The name
  screen starts with the last name entered (kept in BRRNAME.TXT): button 1
  takes it, and answers Y to "Create new file?" (button 2 is N). Each
  player's controls are chosen in Options, Joysticks, as in 1996. Moving the
  mouse hands the menus back to it (other keys don't), until the stick, a
  button, an arrow key, Return or Esc is used again (also doing its usual
  job, such as changing the car); a race keeps the menus as they were. Any
  input on the main menu (mouse, keyboard or joystick) holds back its attract
  demo for another 15 seconds. The number keys do nothing in the menus (in
  1996 they were shortcuts for the main menu's rows and the globe's chosen
  tracks); you can still type them in a name and give them to a control.
- Broken 3D models: Italy's statue, at the top of the white steps into the
  town, and the nitro flames have polygons that list the same corner twice,
  so when the camera comes right up to one the 3D engine can divide by zero
  (the game stops with an error; jumping the steps did it) or freeze. And
  team 4's driver's mouth, in his close-up head, was drawn with whatever
  texture the engine had last used, which could crash the game. All three are
  corrected in the game's archives and look as before; the Windows version
  reads the corrected files just as well.
- The physics is left exactly as it was: the same game, bit for bit.

"Fast machine" means one that draws a frame in 3 ticks (3/70 s) or less, on
average: a fast Pentium, or DOSBox with plenty of cycles. On slower machines,
such as a 486, the patched game runs exactly as fast as the original, with the
same detail. The camera fixes apply on every machine. The patch's own code
uses only 386/486 instructions and whole-number arithmetic.

You need
--------
Your own copy of Big Red Racing for DOS, installed and updated with the
official v2.25 update. Check: RACING.EXE should be 629,472 bytes, SHA-256
@RACING_SHA256@
BRRPATCH refuses any other file, and changes nothing.

BRRPATCH.EXE runs on MS-DOS 6.0 or later (or compatible: PC DOS, FreeDOS, a
Windows 95/98/ME MS-DOS Prompt, DOSBox) on a 386 or better, with no DOS
extender or memory manager needed.

Patching on a DOS PC (or a Windows 95/98/ME MS-DOS Prompt)
---------------------------------------------------------
1. Copy BRRPATCH.EXE into the game's folder, for example C:\BIGRED, next to
   RACING.EXE. It fits on a floppy disk.
2. In that folder, type:
       BRRPATCH
   (or BRRPATCH C:\BIGRED from anywhere). It checks RACING.EXE, then asks
   about each fix in turn, with a sentence on what it does: press Y or N
   (Return for Y, Esc to stop with nothing changed). If you say Y to menu
   navigation, it also asks about the menus' animations: I for inverted (only
   the selected item animates, and the headings stay still; Return) or O for
   original-ish (the selected item stops animating). The last question is the
   broken 3D models: if you say N, it explains what can happen and asks once
   more. Checking and patching take under a minute on a 486 (about 45
   seconds in DOSBox at a 486's speed).
3. BRRPATCH then starts the game for you (later, start it as usual, with
   RACING). The main menu shows the patch at the bottom right, for example
   "V2.25R F1.0 CIARV": patch 1.0 with the Camera, Interpolation, fine Angles,
   Roll and retrace (V) fixes on, and "35" after them if you said N to the
   short catch-up. (The game itself said V2.24 even after the official v2.25
   update; the patch shows V2.25.) Its credits line at the top includes
   "Camera fix by ctrl-alt-rees".
It needs about 650 KB of free disk space while it works.

To change the fixes later, run BRRPATCH again: it asks again and changes the
patched RACING.EXE. If an earlier version of BRRPATCH (or of Big Red Launcher)
patched it, the new one updates it, rebuilding it from RACING.ORI, the saved
original. Saying N to the 3D models when they're already corrected puts the
original archives back. To put all the originals back:
       BRRPATCH /U
BRRPATCH /Y patches with every fix without asking (for batch files), and
doesn't start the game; BRRPATCH /N asks but doesn't start the game.
BRRPATCH /? lists the options.

In DOSBox
---------
Copy BRRPATCH.EXE into the folder you mount as C:, then run BRRPATCH and
RACING in DOSBox as above. Give DOSBox plenty of CPU (for example cycles=max,
or a fixed number high enough for 70 frames a second) to get the smooth
picture. DOSBox shows the game's 70 Hz picture on your monitor's refresh rate:
on a 60 Hz monitor some frames are always shown twice, whatever the game does,
which looks like a slight judder. A 120 Hz, 144 Hz or variable-refresh
(G-Sync, FreeSync) display helps.

On modern Windows
-----------------
BRRPATCH.EXE is a DOS program, so 64-bit Windows can't run it. Use Big Red
Launcher instead (Big Red Racing.exe, from the Big Red Launcher download):
its "Patch the DOS version" button does the same (every fix, the 3D models
too), and pressed again puts the originals back. Or run BRRPATCH in DOSBox.

On Linux and macOS (or any PC with Python)
------------------------------------------
The PYTHON folder holds BRRPATCH as a Python 3.8+ script (standard library
only), with its data beside it. It does exactly what BRRPATCH.EXE does: the
same questions, the same fixes made in place in the game's folder, the same
.ORI copies of the originals, and the same files, byte for byte. Give it the
folder you mount as C: in DOSBox:
       python3 PYTHON/BRRPATCH.PY ~/bigred
       python3 PYTHON/BRRPATCH.PY -y ~/bigred     (every fix, without asking)
       python3 PYTHON/BRRPATCH.PY -u ~/bigred     (put the originals back)
(/Y and /U work too.) Then start the game in DOSBox as usual, with RACING.
File names are found in any case, so a game installed as racing.exe is fine.
What one of them patched, the other (and Big Red Launcher's button) can
change or undo.

What's in this zip
------------------
- BRRPATCH.EXE   the patcher (a DOS program; no DOS extender needed). It holds
                 only our own code and the list of changes: no part of the
                 game. It checks your files before and after patching.
- README.TXT     this file
- PYTHON\BRRPATCH.PY   the same patcher in Python (see "On Linux and macOS")
- PYTHON\BRRPATCH.JSN  its data, the same as BRRPATCH.EXE holds: our own
                       bytes, where they go, and checksums
- LICENSE.TXT    the patch's licence: the GNU GPL, version 3

About
-----
Released as part of the Big Red Racing 30th Anniversary preservation project. Patch version @VERSION@.

The DOS patch and BRRPATCH are free software: you can redistribute them
and/or modify them under the terms of the GNU General Public License as
published by the Free Software Foundation, either version 3 of the License,
or (at your option) any later version. They are distributed in the hope that
they will be useful, but WITHOUT ANY WARRANTY; without even the implied
warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See
LICENSE.TXT for the details. Big Red Racing itself is not included, and not
covered by this licence.

The joystick menus' click (SAMPLES\JOYCLICK.WAV, which the patched game
writes) is "UI Click Deep": Sound Effect by SoundShelfStudio from Pixabay
(https://pixabay.com/users/soundshelfstudio-46480698/,
https://pixabay.com/sound-effects/), under the Pixabay Content License.
