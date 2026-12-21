# Big Red Launcher @VERSION@ by ctrl-alt-rees

ctrl-alt-rees.com

Big Red Launcher fixes and starts the Windows version of Big Red Racing (1996),
and lets you choose its settings. This file explains every setting
in its window. Hover over a setting to see a one-line reminder.

Start the game with **Big Red Racing.exe**. To see the settings window again
after ticking "Skip this window next time", hold **Shift** while starting it,
or start it with **-setup**.

The settings are on nine tabs: General, Display, Renderer, Data, Audio,
Input, Menus and Advanced; the last, Updates, shows the version and where
new ones are. Click a tab, or use the arrow keys while the tabs are selected
(as they are when the window opens). This file follows the same order. The
window follows Windows' display scaling, so it stays sharp at 125% and more;
it's as tall as the chosen experience's settings need, and on Windows 95, 98
and ME it fits an 800x600 screen.

## Before the first start

The first time it starts (and after an update of Big Red Launcher), the
launcher checks the game's files in the Game folder, one by one, against Big
Red Racing v2.25: press OK to check them, or Cancel to quit. It takes a few
seconds. If every file is right, it says so, notes it in GAMEFILES.INI and
goes on; it doesn't check again. Otherwise it doesn't start:

- **No game files** in the Game folder: on Windows 10 and 11 it says to run
  Install Game Files.ps1 (in the launcher's folder: right-click it and choose
  Run with PowerShell), which
  installs them from the game's two zips (and can download those from
  myabandonware.com first). Elsewhere it says what's needed: the installer
  needs Windows PowerShell, which Windows 95, 98 and ME, Wine and Proton don't
  have.
- **Some files missing or not as they should be:** it lists them. Delete the
  Game folder and install the game's files again.

The check follows Install Game Files.ps1's rules: the 1996 installer's own
DEFAULT.CFG, DIG.INI and VIDEO.BAT only need to be there, and files the DOS
patch changes (RACING.EXE, CITY4.LEV, INGAME.WAP and TEAMS.TEA) are fine when
their .ORI copies are the originals. Your own files (saved settings,
recordings, screenshots) are left alone. Install Game Files.ps1 notes the
files as checked itself when it has installed them, so after it the launcher
starts straight away.

## General

Who made Big Red Launcher, what it does, and two experiences to choose from,
one above the other. Windows 95, 98 and ME have only the 1996 experience, unless
BRRFIX.INI says allow_modern_on_legacy=1 (in [launcher]): then they still start
with it, and the Modern experience is there to try, after a warning, as it's
meant for modern PCs (it needs cnc-ddraw for its own pictures, which those
versions can't load, so there the game still draws with the 1996 renderer):

- **1996 experience:** the original experience patched to add modern Windows /
  wine / proton support, critical bugfixes, optional camera fixes, optional
  improved menu navigation, optional support for ripped audio tracks, and
  optional modern controller support. Did I mention that everything is
  optional? The game is drawn as in 1996, by the original renderer: full screen
  at the game's low resolution (320x200), with interpolation on and the
  Target at the display rate.
- **Modern experience:** overhauled for the 21st Century. An extensive suite of
  modern quality of life improvements, while still preserving the soul of the
  game. Expands and extends the original menu code and Virtek 3D rendering
  engine to bring it bang up to date - and everything is tweakable! Drawn by the
  Modern renderer: full screen, races at half your screen's resolution, as far
  as the engine allows, sharp and in full colour, with modern pads on.

Each button sets every setting on every tab to that experience's, and says so
("1996 experience loaded." or "Modern experience loaded."); the tabs then show
that experience's settings, and the window changes size to fit them. Press Save
or Play to keep them. The experience chosen is also which renderer the game
uses.

## Display

The Display tab has the display settings; the Renderer tab, after it, has the
rest of the drawing. Each experience has its own renderer:

- **1996 experience:** the 1996 game's own drawing, as close to what players
  saw then as possible, with only the smooth-motion fixes and cnc-ddraw's
  full-screen scaling added. It stays as it is from now on. In full screen
  cnc-ddraw enlarges it (see Scaling below); the menus are 320x200 pictures
  doubled into the middle of a 640x480 picture, with black bands above and
  below. The draw distance is the in-game sliders', and a window is the game's
  own size.
- **Modern experience:** where the improvements go. Each picture goes to
  cnc-ddraw at its own size, crisp and with no black borders of its own: the
  menus as their 320x200 pictures, races at the size chosen under Resolution.
  cnc-ddraw then enlarges it to the screen or the window, as Scaling says.
  Always in full colour (made from the game's own 256, with a smooth sky and
  smoothly shaded surfaces instead of the game's bands and steps), with further
  draw distances. Starting and leaving a race changes the picture's size, which
  cnc-ddraw may show as a brief jump. The race dashboard (map, place, nitro,
  laps, damage and messages) is the 1996 game's low-resolution art, drawn by the
  game on a layer of its own and enlarged by whole numbers, so it stays sharp
  and in its corner at any race size. It needs cnc-ddraw (CNCDD.DLL, next to Big
  Red Racing.exe), as the game does on modern Windows; without it, the original
  renderer is used.

Choices marked **(1996)** are the game's own, as it was in 1996.

### Display

**Mode** (both experiences)

- **Full screen** (the default): the game fills the screen, without asking.
- **Windowed:** with the Modern experience, a plain window (no menu bar) that
  cnc-ddraw draws, the largest that fits in 85% of your screen, sized so the
  races at Full and Half are enlarged by whole numbers: 4:3 (1216x912 on a
  1080p screen), or with Native widescreen about your screen's shape and a
  multiple of 200 rows tall, so the menus fill its height (1408x800);
  press **Alt+Enter** to switch it to full screen and back. With the 1996 experience, the game's own 1996 window, with its menu bar
  (About, Modes, Language), as on a Windows 95 desktop, at the game's own size.

To switch between a window and full screen otherwise, quit and choose the
other mode here: the game's own switch (the Modes menu's Full screen item, and
Tab) broke cnc-ddraw's window, so it's removed. On Windows 95, 98 and ME,
which use Windows' own DirectDraw, it works and stays, as in 1996: started in
a window, Tab goes full screen and back (started full screen, the game stays
full screen, as it always did).

**Resolution**

How many pixels races (and the attract-mode demo) are drawn with. The menus are
always the game's own 320x200 pictures.

With the Modern experience, the list starts with races at your screen's own
height and whole parts of it, each with its numbers, then the 1996 game's two.
With Native widescreen (below) they have your screen's shape; without it they
are 4:3 at that height (in brackets here, for a 1080p screen):

- **Full:** your screen's own size, the sharpest: 1920x1080 on a 1080p screen
  (1440x1080), 1280x800 on the Steam Deck.
- **Half** (the default; Rees's favourite - retro looks and great performance):
  half of it each way, enlarged exactly twice: 960x540 on a 1080p screen
  (720x540), 1280x720 on 1440p, 1920x1080 on 4K.
- **Quarter, Eighth:** a quarter (or an eighth) each way, chunkier and quicker
  still: 960x540 on 4K.
- **High (640x480) (1996)** and **Low (320x200) (1996)**, as below.

Only sizes bigger than 640x480 are listed (and not 640x480 itself, which is
High), so a 1080p screen offers Full and Half, a 4K screen Full, Half and
Quarter, and the Steam Deck only Full (its half, 640x400, is smaller). Where
Half isn't offered, the nearest size is chosen. In a window, the sizes are
worked out from the window's size instead of the screen's.

The game draws in software, on the processor, so every extra row costs frame
rate: on a 4K screen even a fast PC manages only about 25 frames a second at
Full. The dashboard is laid over it in whole-number blocks (see the Modern
experience, above), so with fewer rows it's a little bigger on the screen.
Split-screen races fill the same picture: each player's view is its full width
and half its height.

With the 1996 experience:

- **Low (320x200) (1996)** (the 1996 experience's default): as the game starts.
- **High (640x480) (1996):** the game's own sharper mode, which it only offered
  through its window's Modes menu or keypad +. It applies from the first screen.

With the 1996 experience, keypad + and - still switch between high and low
resolution in the game, as in 1996. The Modern experience keeps the one chosen
here.

**Native widescreen** (Modern experience, with Full, Half, Quarter or Eighth;
on by default)

On a screen wider than 4:3 (16:10 like the Steam Deck, 16:9, or wider), races
are drawn at your screen's own shape, and a window has that shape too: 1280x800 on the Steam
Deck, 960x540 on a 1080p screen at Half. The game sees as much from top to
bottom as in 4:3 and more at the sides; nothing is stretched, and the dashboard
stays in the corners. The menus stay 4:3, in the middle of a picture of your
screen's shape, which cnc-ddraw enlarges to fill the screen's height, with their backgrounds across the whole screen
(Widescreen menu backgrounds, Menus tab) or black bars at the sides. What was
4:3 in 1996 is drawn at a 1996 monitor's shape inside the wide picture: the
menus' pixels a little taller than wide, and the races with the game's own 20%
vertical stretch (it drew its 3D that way for 4:3 monitors). Unless the
screen's height is a multiple of 200 (800 on the Steam Deck), the picture
changes size between the menus and a race, which cnc-ddraw may show as a brief
flicker.

The game only works out the ground it needs for a 4:3 view, in a grid of
limited size; it's widened to match, up to that grid's edge, and the draw
distances chosen on the Renderer tab fill in the rest. With the in-game
sliders on ultrawide screens, the farthest ground at the far left and right
may be missing. On a 4:3 screen the picture stays 4:3. Split-screen races
are widescreen too: each player's view shows as much from side to side as a
one-player race.

Ticking it sets Scaling aspect (below) to Square, which it needs; unticking it
sets 4:3, so the menus have the 1996 monitor's shape too (you can still change
that).

The menus are as tall as whole numbers allow (each of their 200 rows 4 of the
screen's at 800 and 900 rows, 5 at 1080) and exactly as wide as a 1996 monitor
showed them, so the text and pictures have their 1996 shape: at 900 rows each
menu pixel is 3 or 4 screen pixels wide, as the 4:3 shape needs 3 and a third.
The race-choosing globe's screen is the exception: its pixels are square, so the
globe is round. Where your screen's height isn't a multiple of 200 (1080,
1440), that leaves a band above and below the menu (40 rows at 1080p); with
Widescreen menu backgrounds (Menus tab) each menu's background picture fills
it, as it fills the sides, so the picture fills the screen.

### Frame rate

**Target**

The most pictures drawn each second. **Display rate** (the default) matches
your screen's refresh rate: cnc-ddraw shows at most one picture a refresh, so
more would be thrown away, and with Pacing (Advanced tab) the pictures come at
steady moments. **Unlocked** draws as many as your PC can. Fixed rates above
your screen's refresh rate aren't offered, when Windows says what it is. The
game itself runs at the same speed whatever you choose.

**Vsync** (Windows 95, 98 and ME only)

Waits for the screen to finish each refresh before showing the next picture,
so there are no horizontal tears when the camera turns. It can add a little
input lag. Elsewhere cnc-ddraw already waits for each refresh, and the desktop
prevents tearing, so it isn't shown.

### Scaling (cnc-ddraw)

**Scaling aspect** and **Scaling** (not on Windows 95, 98 or ME, which don't
use cnc-ddraw)

How cnc-ddraw enlarges the picture: the 1996 experience's in full screen, the
Modern experience's in full screen and in its window. Each experience keeps
its own choice, Square and Nearest by default for both.

Scaling aspect is the shape the picture is shown at:

- **Square** (the default): the picture's own shape, with square pixels. The
  menus' 320x200 pictures are wider than 4:3 (they fill a 16:10 screen such
  as the Steam Deck's); 4:3 race pictures have black bars at the sides.
- **4:3:** the 1996 monitor's shape: the menus' 320x200 pictures a little
  taller, as 1996 monitors showed them.

With native widescreen the pictures already have the screen's shape, with the
1996 4:3 shapes drawn inside them (above), so the aspect is greyed out.

Scaling then offers that aspect's ways of enlarging, with the same names in
each:

- **Sharp:** as big as fits, kept sharp (very slight halos at edges).
- **Nearest** (the default): as big as fits, plain pixels; some rows and
  columns are one screen pixel wider than others.
- **Smooth:** slightly blurred, as cnc-ddraw does by default.
- **Integer** (Square only): the largest whole-number size that fits, with
  black borders. 4x on the Steam Deck, which fills its screen. At 640x480 a
  screen needs to be at least 960 pixels tall for 2x; on smaller screens the
  picture is shown at 1x, so Sharp may suit them better.
- **Stretch:** fills the whole screen, whatever its shape (the same under
  either aspect).

### HUD (Modern experience)

**HUD size**

The race dashboard (map, place, nitro, laps, damage and messages) is the
game's 320x200 art, enlarged by whole numbers, each of its pixels square, as
the race picture's are.

- **Small** (the default): smaller than in 1996: about a 400th of the race
  picture's height for each of the art's pixels (2 on the Steam Deck, 3 at
  1080 rows).
- **Large (1996):** about as big as the game's low resolution showed it (4 on the
  Steam Deck, 5 at 1080 rows).

In split-screen races each player's view has its own dashboard at the same
size, laid out the same way in its half of the screen; as in 1996, the map is
in the top view only.

Either way the dashboard is laid out afresh: the map at the top left and the
place at the top right sit the same distance from their edges, the nitro and
the lap counter line up under the place with even gaps, and the messages
(DAMAGE, FINAL LAP, WRONG WAY) are centred. While the race is paused, PAUSED
shows in the middle of the screen, in the menus' own shimmering letters, at
the dashboard's size, with the race darkened behind it (and the same for END
RACE?: see Pausing and ending a race, under Input).

**HUD colour fix** (on by default)

FINAL LAP, MISSED CHECK and WRONG WAY are drawn in the track's own greys, which
each track's colours set: a light grey on most, darker on Germany, Italy,
Ireland and Spain, and tinted on Australia, the water tracks, Venus and the
Moon. DAMAGE uses a white that's the same everywhere. Ticked, the three
messages use DAMAGE's white too, on every track. Untick it for the game's own
look.

**New HUD art** (on by default)

The place, the messages (FINAL LAP and the rest), the damage, the nitro and the
track map are redrawn in the 1996 style, the same lettering, colours and
smoothing, and drawn sharp at the race picture's resolution instead of being
enlarged from 320x200. The lap counter is unchanged. Untick it for the game's
own art.

## Renderer

How the race world and the pictures are drawn. With the 1996 experience (and
on Windows 95, 98 and ME) only Camera smoothness and Reinstate colour
animation are here.

### Camera smoothness

**Interpolation**

The game's physics moves the vehicles 35 times a second. With interpolation,
the vehicles and the camera are drawn in between those steps, so a modern PC
shows smooth motion at its full frame rate instead of 35 jerky steps a second.
The physics itself is exactly the same either way.

**Curved motion** (Modern experience; on by default)

With interpolation, the vehicles and the follow camera move along a smooth
curve through the last three physics steps instead of in a straight line from
one step to the next, so their speed changes gradually rather than 35 times a
second. A subtle difference, if any is seen at all, on a fast screen (120 Hz
and more). The curve never goes beyond either step. Greyed out without
interpolation.

**Extra smoothing** (Medium by default with the Modern experience, Off with the
1996 one)

Softens the camera's movement further, on top of interpolation: Light, Medium
or Strong. The camera stutter is already fixed without it.

### Engine enhancements (Modern experience)

**Draw distance**

How far the ground, trees, buildings and the other vehicles are drawn:

- **In-game sliders (1996):** the vision and texture distance sliders in the
  game's options menu, as in 1996.
- **Engine max (25):** as far as the game's engine draws on its own: 25
  landscape squares instead of the slider's 22. In widescreen the sides it
  can't hold are filled in by extra passes.
- **Far (44):** the ground, scenery and vehicles go on to 44 squares, the
  ground beyond 25 drawn in extra passes.
- **Max out (60)** (the default): as far as the engine's numbers allow.

The further, the more there is to draw: it costs frame rate, as the game
draws in software. With any but the first, the in-game sliders are ignored,
and your own settings are kept for when you go back.

**Textures** (with a draw distance chosen here)

How far the ground is textured: **As draw distance** (the default), **Engine
max (25)**, or the options menu's **In-game slider (1996)** (which stops at 14).
Beyond it the ground is plain shaded colour, which is quicker to draw.

**Object lighting**

How trees, buildings and vehicles are lit by the track's sun:

- **Smooth** (the default): from their corners, everywhere.
- **Flat:** by face, everywhere, so an object looks the same near and far.
- **Original (1996):** smooth close up and flat (by face) beyond 8 squares,
  as in 1996. Objects change as they cross that distance, and the smooth look is
  darker on boxy shapes, so they seem to go dark as they come near.

**Object detail**

The game keeps up to six versions of each model, simpler with distance (a
fence is a thin board far away and has thickness close up), and doesn't draw
it at all beyond the last, usually 39 squares.

- **Highest** (the default): always the most detailed version, at any
  distance. There's more to draw, though in our tests each picture took only
  about 2% longer than with Matched. The drivers' heads are
  the exception: their most detailed version is a close-up the game only shows
  within a sixth of a square, never in a race, so they keep the game's own
  choice (one of them had a flaw that could crash the game when drawn further
  away).
- **Matched:** each version is picked by the object's size on screen, as the
  game picked it for its 640x480 picture, but twice as far away (detail_distance
  in BRRFIX.INI, 1 to 8). At today's sizes the changes happen further away,
  where they can't be seen, and each model's simplest version is drawn on to
  the end of the draw distance.
- **Original (1996):** by distance, as in 1996: at today's sizes fences and
  barriers visibly change shape close up, and objects stop at 39 squares.

**Distance fog** (Track haze by default)

The far ground, scenery and vehicles fade into the background as they near
the end of the draw distance, so whatever comes into view at the edge fades in
instead of popping up, and the edge of the drawn ground melts away. The fog
starts halfway to the edge and thickens as it goes. The game's own darkening
with distance (objects going dark before they vanish, the ground's colours
dimming) is moved out of the way, as the fog takes its place. Split-screen
races have it in both views; the cockpit and on-screen icons are never fogged.

What the far things fade into above the horizon is always the sky. Below it:

- **Track haze** (the default): the track's own haze, the band of colour the
  game draws below the horizon, so each track keeps its own look (dark on
  most).
- **Horizon colour:** the sky's colour at the horizon, carried on down, for a
  misty look where the ground fades into the sky.
- **Disabled:** no fog, and the game's own darkening with distance, as in 1996.

**Sun lighting** (Medium by default)

One light for the ground and everything on it. Every track has a sun, and in
1996 a tree, building or vehicle side turned away from it dropped to its
colour's darkest shade, as if there were no light from the sky, while the
ground (with Ground lighting) keeps plenty. With sun lighting, objects take the
same light as the ground: the same sun, the same light from the sky, so a wall
and a slope facing the same way match. They're still drawn in their own
painted shades, chosen to match the light. With Sun shadows, a tree, building
or truck in a hill's or a building's shadow is darker too.

How dark the sides away from the sun are, against flat ground in the sun:

- **Strong:** about two-fifths, much as most colours were in 1996.
- **Medium** (the default): about half.
- **Soft:** about two-thirds, as the ground's lighting has always been.
- **Original (1996):** objects lit as in 1996 (and the ground as Soft).

**Ground lighting (sun)** (on by default)

Every track has a sun, which lights the trees, buildings and vehicles, but
in 1996 the ground ignored it, and the artists didn't paint shading into the
ground either. Ticked, the ground is lit by the track's own sun too: slopes
facing it brighter, slopes facing away darker, smoothly across each slope,
while flat ground in the sun stays as it was painted. It costs about a
millisecond a picture on a fast PC. The vehicles' shadows lie on the ground
and are lit with it.

**Sun shadows** (with Ground lighting or Sun lighting; on by default)

Shadows from the track's sun. The sun is low on most tracks (22.5 degrees
up), so the shadows are long. Hills cast them on the ground behind them. With
Sun lighting, every building, tree, bridge, tunnel and sign casts one too, from
the same sun, and the shadows fall on everything: the ground, the scenery and
the vehicles. A truck driving under a bridge or past a tall building goes into
its shade, and a tunnel is dark inside. The vehicles cast soft, see-through
shadows of their own shape, in the same direction, onto the ground, the
scenery and each other, instead of 1996's black patches; a soft darkening
right under each one keeps it on the ground and fades as it jumps. Your own
truck casts one in the in-car view too.

**Better draw order** (on by default)

The ground is drawn without the engine's depth buffer, so only the order
things are drawn in keeps an object behind a hill. The game ordered objects
by a sphere that counts their height, so a tall tree could be drawn as if two
squares nearer and show through the hill in front of it. Objects are now
ordered by their footprint. Signs on posts also draw their post first, and
vehicles draw their logos after the bodywork behind them, so neither the post
nor the bodywork shows through from a distance.

**Increase colour depth** (on by default)

The game's colours use little of the range: its brightest shades stop well
short of white, so races look flat on today's screens. With this on, each
colour of a race goes through a curve that brightens the highlights and keeps
the shadows where they were, so white stays white and nothing is lost. The
menus and the race dashboard keep their own colours. Untick it for the game's
own colours.

**All 256 colours** (on by default)

The game draws with 256 colours at a time, but the 1996 Windows version kept
20 of them (the first 10 and the last 10) for Windows' own colours, which a
256-colour desktop of the day needed, and showed Windows' greys, reds and
greens there instead of the game's. The DOS version shows all 256. Ticked, so
does the Modern experience. The artists left those 20 almost unused (in the
tracks' palettes they're bright magentas, pure reds, blues and yellows that
hardly any picture uses), so races look the same: what changes is the odd
detail (the outline of the drops on Chile's LUBE billboards turns blue) and,
most of all, Developer's square's picture on the track screen (Content tab),
which uses them: its sky is lilac to the top instead of ending in bands of red,
grey and cream, and its yellow and green marks no longer show dark red and
dark blue.

**Finished competitors move when hit** (on by default; single races and tournaments)

The computer trucks don't drive: they follow laps the developers recorded,
which end soon after the finish line, and they never run the game's physics,
so a collision only ever moved your truck. Once one had finished it stood
where its recording ended, as still as a wall, however hard you hit it. Your
own truck, braking to a stop after the line, bounces off them as usual.
Ticked, the first time your truck hits a computer truck that has finished
(the game marks each one as it completes its last lap), that truck is handed
to the physics, as yours is: both trucks bounce apart as two players' trucks do
in split screen, it can take damage, and it brakes to a stop, steering
nowhere. A truck it's pushed into that has also finished moves too, and a
truck still racing drives on along its recording, pushing it aside. Before
they finish, the computer trucks behave as in 1996. A recording of the race
(the results screen's Save) shows the pushed truck where its own recording
left it.

**Show sun glow in sky** (with Sun lighting; on by default)

The sky lightens softly towards a warm white round the track's sun, so you can
see where the light comes from: a small bright patch with a faint halo. The
sky keeps its own colours; the glow only brightens them. On most tracks the
sun is high, so the glow shows mostly when you drive towards it. With Sun
lighting set to Original (1996) there's no glow, and the box is greyed out.

**Pre-race loading fade** (on by default)

A race starts on a black screen while its lighting and shadows are worked
out and the picture settles at its size, then fades in. The race's clock
waits, so the countdown starts as the picture appears and nothing pops in or
stutters. It takes about half a second. Untick it to see the race at once, as
before.

### Engine fixes

The 1996 3D engine's own faults, which show more at today's resolutions and
draw distances. Untick one to see the game as it was. All are on by default.
None of them changes the track files or the races: only what's drawn changes,
and the trucks hit everything where they always did. All but the colour
animation are the Modern experience's.

**Steady ground textures**

The game drew a ground square one way close up (with perspective) and a
cheaper way from 4 squares out, and the texture jumped where they met: banks
beside the road twitched as you came near. Every textured square is now
drawn the first way, more precisely than the engine managed. About 1 ms a
frame more.

**Close gaps between polygons**

The tracks are built from separate pieces (tunnel sections, barriers, signs,
start grids) laid on the ground, and the engine draws each piece on its own,
rounding its corners to whole pixels as it goes. Where two pieces meet, the
same corner was worked out once for each of them and could land a pixel apart;
the track designers' editor also placed many pieces meant to meet a unit or two
apart, or with a corner part-way along a neighbour's edge. Either way a line of
daylight could show between them, most of all round tunnel entrances. With
this on, pieces meant to meet are drawn meeting: every corner that pieces (or a
piece and the ground) share is worked out once and drawn at the same pixel for
all of them, and an edge with another piece's corner part-way along it bends
through that corner, so the two edges follow each other exactly. The tracks
also leave holes in the ground under the start grids, ramps and some
buildings as well as the tunnels, and the sky showed through wherever a piece
didn't close its hole exactly (a building's flat base over a slope); those
holes are now drawn as ground, and only the tunnels keep theirs. Polygon edges
are also worked out exactly, where the engine lost a little along long edges.
Only the picture changes: the pieces stay where they were for the trucks. Gaps
a piece has on purpose, such as between a fence's rails or through a window,
are left as they are.

**Ground in depth buffer** (on by default)

The engine keeps a depth buffer, a distance for every pixel, so that a nearer
object hides a farther one; but the game drew the ground without it, mixed in
with the objects in an order worked out from rough distances, so only that
order kept an object behind a hill. Where the order came out wrong, a fence, a
barrier or a tunnel showed in front of the ground that should hide it, or a
hill was painted over something in front of it, and as the camera turned the
two could swap: ground popping in and out at Australia's construction site,
the second tunnel on Hawaii showing through its mountain, a barrier on Italy
standing over the road's crest. With this on, the ground goes into the depth
buffer and is painted first, so every object is hidden by exactly the ground
in front of it.

**Steady object textures**

The game works out where each pixel of a textured object's polygon falls in
its texture from whole numbers only, so close up a building's texture could
shift by a texel or two as the camera moved (Italy's shop fronts). With this
on, buildings, vehicles and other objects get their textures from fuller
numbers, as Steady ground textures does for the ground. Only part of the
rounding can go: the rest is the depth the picture is drawn with.

**Tunnel draw order**

The game paints the ground without depth, in order from far to near with the
objects, and it puts a tunnel in that order by its far end, so that from
outside the hill it runs through is painted over it. From inside, ground
beyond the tunnel's end could then be painted over its walls: the grass that
popped up near the end of Italy's left-hand tunnel. With this on, while the
camera is inside a tunnel, that tunnel is put in the order by its near end
instead, so it's painted after the ground around it, as bright as before.
With Object lighting set to Original (1996), the pieces ahead may be lit from
their corners rather than by face while you're inside.

**Reinstate colour animation** (both experiences)

Four tracks cycle some of their colours: Hawaii, Italy, Venus and Spain. The
DOS version does it; the Windows version lost it, as the code that did it was
left uncalled. Ticked, those colours move again, at the DOS version's speed,
while the race runs (they stop when you pause, as in DOS).

**Flat object face lighting**

Flat objects drawn from both sides, such as the trackside billboards, fences
(Australia's construction fence), road and direction signs, flags, the start
banners, and palm and plant leaves, share each corner between a front and a
back face. In 1996 the game never gave those corners a direction to light them
from, so close up they showed gradients that followed nothing in the scene
(with Smooth object lighting, at every distance). The developers fixed it on
one track, the Arctic, by lighting its billboards by face. Ticked, every such
object (109 of the tracks' models) is lit by face, one shade per surface, as
Flat object lighting draws it: the billboards' grey panel is one light grey
where it faces the sun and darker where it faces away. The tunnels' and
bridges' pieces are lit by face too: lit smoothly, each section of a long
tunnel (Italy's) or bridge (Italy's and Spain's) had a gradient of its own,
stepping where the sections meet; now each wall, roof, floor and coping stone
is one shade all the way along. The rest of the scenery, and the vehicles,
keep smooth lighting.

## Data

Fixes to the game's own files: slips in the tracks and models as they
shipped, which the 1996 game kept. The broken 3D models, the distant vehicles
and the cut content (on the Content tab) work with either experience (and on
Windows 95, 98 and ME); the other fixes are the Modern experience's, and their
rows are there only with it. Every fix is on to begin with; the cut content is
off.

The files in your game's folder are never changed. When the game starts, the
launcher reads each file a fix needs from the game's own archives, checks it
is the file the fix was made for (the v2.25 tracks; any other version is left
as it is, and the log says so), and puts a corrected copy in a folder called
Data next to Big Red Racing.exe; the game then reads the copies instead. The
copies are made again if your game's files change, and are only ever made
from your own game (with, for the distant vehicles below, the simpler versions
the launcher carries). The broken models are corrected as the game loads them,
in the same way: each checked first, and left as it is if it isn't the one
the fix was made for.

The computer trucks drive recorded laps, so they go exactly where they went in
1996 with these fixes on. Your truck may meet an object a unit away from where
it did, or hit one it would have passed through: races can differ from the
1996 experience's, and a recording you saved with one experience may not play
back the same with the other.

### Every track

**Patch broken 3D models that can cause crashes (bugfix)**

A few of the game's 3D models have faults that can crash it. Italy's statue,
at the top of the white steps into the town, and the nitro flames have
polygons that list the same corner twice: the game draws them fine from a
distance, but when the camera comes right up to one, the engine's clipping
(cutting away what's behind the camera) can divide by zero or go round in
circles, and the game stops with "An integer divide by zero was encountered"
(jumping the steps did it), or freezes. And team 4's driver's mouth, in his
close-ups in the attract demo, was drawn with whatever texture the engine had
last used, which could crash it. Ticked, all three are corrected, and look as
before. Unticking asks first, as it brings the crashes back. With the Modern
experience, the engine also leaves out any polygon it can't clip, as a safety
net.

**Distant vehicles in less detail** (on by default; BRRFIX.INI only)

The Epson bundle's CD (1997) gave nine vehicles' bodies two simpler versions
for when they're further away, where the original CD has only the detailed
one: the ATV, Beetle, Cat, hovercraft, JCB, Jeep, Mini, plough and Snowcat, in
all six team colours. The launcher carries those two versions and adds them
after each body's own close-up version, in the copies (checked first, as the
other fixes: any other version of the model is left as it is). They
are drawn where the game picks a model's version by distance: with the 1996
experience and Object detail's Original, from about two squares away (four for
the hovercraft), as on the Epson CD; with Matched, further away. Highest, the
Modern experience's default, always draws the close-up version.
epson_vehicles=0 in BRRFIX.INI turns them off.

**Close track gaps** (Modern experience)

The track designers' editor placed about half the pieces meant to meet one
world unit apart: Italy's tunnel sections, the start's billboards, fences,
bridges and more, a slit of sky at today's resolutions. In the copies each
piece is moved onto its neighbour where that closes a gap (1,860 places on 24
tracks), so the trucks also hit it where it's drawn. Pieces that met already
are left as they are, and so are the few the designers put a unit apart on
purpose. With it off, the Modern renderer still draws these pieces together
(Close gaps between polygons, Renderer tab), but they stay where they were for
the trucks.

**Fix track collision data** (Modern experience)

The game only tests a truck against the objects in the zones around it, and
on some tracks a zone leaves out part of an object, so a truck could drive
into its edge: China's two jetties, Ireland's hedges, France's chevrons,
Scotland's pines and signs, Mars's markers, India's buildings and the river
tracks' fences (by a little). In the copies those zones cover their objects,
so a truck meets the whole of each object, as it looks. Checkpoints are left
as they were.

**Fix trackside camera positions** (Modern experience)

The trackside view (F4) puts the camera on points the tracks set around them.
A few are inside hills, so the view showed the inside of the hill
(Germany's hill camera, France's first water jump, and points on the Arctic,
the USA's Wet & Wild and India), and a few sit a hand's width above the
ground, which cut into the bottom of the view (England's road-level shots, two
of Wet & Wild's). In the copies they're raised just clear of the ground; the
low shots stay low. Only what that view shows changes.

**Reinstate driver colours (bugfix)** (Modern experience)

On the driver screen, Derek "Rabid Dog" Simpkins's hair and Georgio
Macchio's hat take the colour you pick, but in races they were always red:
the game's race files only had the red versions, very visible on China's
boats. Ticked, the race versions are copied in the other five colours, as the
driver screen's own versions differ, and each driver's head matches the
vehicle's colour, in races and on the vehicle and logo screens. The dinghy's
driver (the U.S.A., India and China water courses), the one driver whose suit
was grey rather than the vehicle's colour, wears the vehicle's colour too; the
shoes stay grey. Made from your own game's files, like the fixes above.

**Tidy the start lights' glow** (Modern experience)

The start lights on 14 tracks (all but the off-road and space tracks, whose
lights are different) show a glow round the lit lamps. It's painted into the
lights' picture as a solid block: over the lights' dark grey housing round
the lamps, and squared off past its rounded edge. At the game's 320x200 the
lights were a few pixels across and the block read as a glow, but today it
shows as a box. Nothing in the game was meant to make it see-through.
Ticked, the housing round lit lamps is as it is round unlit ones, dark grey
as if in shadow; the lit lamps and the brighter reflections round their
hoods stay. Made from your own game's files, like the fixes above.

### Track-specific

**Reinstate Japan's missing hay bales** (Modern experience)

Seven hay bales and three chevron signs on the outside of a bend on Japan
were left out of every zone, so the game never drew them and trucks drove
straight through where they stand. In the copy they're back: drawn, and as
solid as the bales beside them.

**Less offensive sky colour for Italy, Scotland, Australia, and Russia** (Modern
experience)

These four tracks have a deep purple sky. Ticked, Italy and Australia take
Norway's instead (blue overhead, fading to pale at the horizon), and
Scotland and Russia, whose snow is pink and lavender, the Arctic's much
lighter purple. A few things the
designers coloured from the sky's own colours change with it, as they were
meant to: the trucks' and helicopters' windows and rotors, Australia's
office windows, a lightning bolt on a road sign. The distance fog fades
into the new sky. The dark haze below the horizon stays each track's own.

**Germany: centre the start line, hang the last banner under its bridge**
(Modern experience)

The chequered start line on Germany sat almost against the right-hand
start-light tower and well away from the left one: it's moved to the middle
between them (the patch of ground it used to cover is filled in). And the
last checkpoint's banner hangs from a footbridge, but was placed with its
top half inside the bridge's deck, so the deck hid it: it's lowered to hang
under the bridge, as every other checkpoint's banner hangs between its posts.
Both are decoration: the helicopters fly through as before.

**Australia: tidy the construction site, solid ground under the ramps** (Modern experience)

Beside checkpoint 4, at the construction site, two crash barriers on the
right leant sideways into the slope and through the banner's post, and the
ground cut through them. They now stand upright, following the slope along
their length, and the second is moved a little clear of the post. They're as
solid as before, a few units from where they were.

The track also left holes in the ground under its three ramps, so daylight
showed along their edges. The holes now have the ground's texture, so the
ground is solid under the ramps close up. Driving is unchanged.

**Mars: make the spire's warning lights flash** (Modern experience)

The tall spire on Mars has warning lights the track animates, but a slip in
the track's file (a code the game doesn't know) left it plain. The 1996 patch
notes mention it; the later Epson promotional release had it fixed. Ticked, its
lights flash.

**Hawaii and Australia: grass under the palm trees** (Modern experience)

Hawaii's and Australia's palm trees are the same model as the USA's city
track, with a grey square at their feet for the pavement, which showed on
their grass. Ticked, their palms are drawn without it (as they load: nothing
is copied); the USA's, on pavement, keep theirs.

**Egypt: no dark red squares under the palm trees and rocks** (Modern
experience)

Egypt's palm trees have the same square at their feet, dark red on its sand,
and the rows of rocks along the start straight stand on dark red squares
painted into the ground under them. Ticked, the palms are drawn without
theirs, and the three ground textures with the squares are repainted with the
cracked mud around them (a corrected copy, made from your own game's files).

## Content

### Cut content

Two tracks are in every copy of the game, complete, but no menu reaches
them. Ticked, each is added to the globe for single races (after the Moon),
made from your own game's files like the Data tab's fixes, as close to how it was
left as the game allows. Both are off to begin with. Their places on the globe
reuse other tracks' names, as the game has no others; those places, Unfinished
city's description and their music are the launcher's choices, and everything
else is the game's own. Neither has spoken commentary of its own: with
commentary on you hear another track's (England's and Australia's). Neither has
a map in the corner, or a helicopter flight for the track screen's View: on
Developer's square it follows one of the recorded jeeps instead, and on
Unfinished city one of its opponents. The demo the main menu plays when left
alone never picks them.

As they were left, neither has checkpoints, so no lap is ever counted: drive
around, and leave with Esc (End Race?, then Yes).

**Developer's square (Test 1)**

The developers' test track: a loop of ramps, decks, tunnels and test pieces,
"Dirt: Developer's square." in the game's own description. Its own recorded
opponents drive it as they did in 1996 (one of them circles the start). You can
race the jeep, the quad bike or the helicopter there. On the globe it's in
England, and its music is CD track 6, which no track played.

**Unfinished city (City 3)**

A city track that was never finished, with its own buildings and textures.
Its opponents' recordings were made on the USA's river track, Wet & Wild, so
they drive that track's path straight across the city. Its START banner stands
on the road, as it was left. Its picture on the track screen is the 1996
placeholder. On the globe it's in the USA (it shares the American city
track's textures), and its music is CD track 8, which no track played.

**Make cut tracks raceable**

Off to begin with. Ticked, the launcher adds what the tracks never had: a
start line and two checkpoints, placed as the other tracks' are, so laps
count and races finish. Developer's square is then 3 laps (it was set to 8,
more than most of its recordings last; the one that never leaves the start is
taken out). Unfinished city is raced alone, from the front of the grid, as its
recorded opponents drove another track, and its START banner is lifted over
the road as on the other city tracks.

## Audio

### Music

**CD music from ripped tracks**

The game's music was CD audio. Ticked, it's played from ripped tracks in the
music folder instead, with no CD needed. Put one file per CD track in the
folder, named by track number: track02.flac, Track02.ogg, 02.wav,
"02 - Title.flac" and so on (FLAC, Ogg Vorbis or 16-bit WAV). The window says
how many tracks it found.

On a 1990s PC, WAV is the lightest: it needs no decoding, though it takes
twice the space of FLAC. FLAC is quick to decode, Ogg Vorbis takes the most
processor time. FLAC and WAV tracks are read from the disk as they play;
Ogg Vorbis tracks (a few MB each) are read whole when they start.

**Volume**

The music's volume, on top of the game's own CD volume option: the CD row on
the game's Sound screen, which the 1996 Windows version left out and which is
back, as in the DOS version ([sound] cd_volume in BRRFIX.INI).

**Folder and Browse**

Where the ripped tracks are: Music (a folder next to Big Red Racing.exe) by
default, or any folder you choose with Browse.

### Sound effects

**Distant vehicles quieter (bugfix)** (on by default)

The game fades other vehicles' sounds with their distance from the camera:
full volume within about a square and a half, nothing beyond 16 squares. On
Windows that never worked: the game gave DirectSound its volumes in the wrong
units, so every sound played almost at full volume, however far away. Ticked,
the volumes are converted properly, as the DOS version plays them, so far
trucks are quieter. This also brings the game's own effects volume (its sound
options screen) to life, which barely changed anything before, and the game's
three engine sounds go to the nearest trucks rather than the first three in
its list. Unticked: as the 1996 Windows version.

**Stereo fix (bugfix)** (on by default)

The game does play vehicles in stereo: a truck on your right is louder on the
right. But the Windows version scaled its stereo position straight into
DirectSound's decibel scale, so a truck only a little to one side was 50 dB
quieter on the other speaker: nearly everything sat hard left or hard right,
and only trucks straight ahead were heard from both. Ticked, a truck's sound
moves smoothly between the speakers as it moves round you (half way to the
side: the far speaker 6 dB quieter), as the DOS version did.

**Loop points (bugfix)** (on by default)

Each vehicle's sound lines mark which part of a looping sound repeats: an
engine starts up once, then hums a short loop for as long as it runs. The DOS
version plays them that way. The Windows version ignored the marks and looped
the whole recording, so every couple of seconds an engine went back to its
start-up (the ATV, the Beetle, the hovercraft and others; the nitros and the
water noises too). Ticked, they play as in DOS: the start-up once, then only
the loop. Where a sound line asks for it (the nitro of some trucks and of the
snow plough), a loop that stops plays on to the end of the part it's playing,
as in DOS, rather than stopping dead. Unticked: as the 1996 Windows version.

**Sound channels** (Modern experience; 32 by default)

The game mixes its sound effects on 8 channels and gathers at most 8 sounds
at a time, and played only 3 trucks' engines: one busy truck (its engine,
skid, ground and nitro, and its knocks) could take every channel.

- **8 (1996):** as the game.
- **16:** twice as many, and every truck's engine.
- **32** (the default): room for every truck's engine, skids, ground noise,
  nitro and knocks at once: the whole field's chaos.

With 16 or 32 the nearest trucks come first; far trucks are quiet anyway with
"Distant vehicles quieter (bugfix)". The number is a limit, not a target: the
game only plays what the race calls for (each truck's engine, skid and nitro,
your own truck's ground noise, and knocks), and nothing from trucks more than
about 16 squares away. With Log ticked (Advanced tab), BRRFIX.LOG notes each
new most channels playing at once.

The 1996 experience always has the game's 8, as in 1996, so the setting
isn't shown with it. On Windows 95, 98 and ME DirectSound mixes every sound
playing at once on the processor, so on a 1990s PC more sounds would cost
speed: that's one reason they start with the 1996 experience.

## Input

### Players

**Player 1, Player 2:** each player's controls in the game: **Controller**
(player 1 on joystick 1, JS1; player 2 on joystick 2, JS2, or on JS1 when
player 1 uses the keyboard) or **Keyboard**.
When the launcher opens, it looks for connected controllers and sets these to
match: one controller makes player 1 Controller, two make both Controller.
Change them if that's not what you want. They're set in the game each time you
enter your name, after your saved settings load, so you can still change them
for that session in the game's Options, Joysticks. Until the launcher has
saved them (an older settings file), player 1 uses the controller if one is
connected.

**Modern TKL keyboard mappings** (Modern experience; both ticked by default)

The game's 1996 keys expect a numeric keypad, which most keyboards today
don't have ("tenkeyless", or TKL). With these ticked, each player gets keys
that every keyboard has:

| | Player 1 | Player 2 |
|---|---|---|
| Accelerate | Up arrow | W |
| Brake | Down arrow | S |
| Left | Left arrow | A |
| Right | Right arrow | D |
| Nitro | Space | Ctrl |
| Respot | Tab | Alt |

Left and right Ctrl, and left and right Alt, both work (in 1996 each was a key
of its own). Unticked, a player has the 1996 keys: player 1 the arrow keys,
keypad 0 for nitro and right Ctrl to respot; player 2 Q (accelerate), A
(brake), R (left), T (right), left Alt for nitro and left Ctrl to respot.

They're set with each player's controls when you enter your name. Keys you've
chosen yourself in the game's Options, Define Controls stay yours: only the
1996 keys become the TKL ones (and back, if you untick the box). Two players
on one keyboard are close together with these keys; if that doesn't suit you,
change them in the game. The 1996 experience keeps the game's own keys.

With either box ticked, P also pauses a race and carries it on, as Pause does,
for keyboards without a Pause key (many laptops). It doesn't if you've made P
one of your own controls in the game.

### Controller

**Configure**

Opens Windows' own game controller settings, where you can set up and
calibrate a joystick or pad (the Windows version of the game has no
calibration screen of its own; the DOS version does). Not shown under
Proton, where Steam sets up controllers.

The settings below are not on Windows 95, 98 or ME, which have no support
for modern pads.

**Modern XInput controller support**

Xbox-style pads, including the Steam Deck's controls, work as the game's two
joysticks: the first pad you use becomes joystick 1 (JS1), the next one you use
joystick 2 (JS2), for two players. The left stick steers (the D-pad too, as the
keyboard does), and A and B are the joystick's buttons. In the game's controls
menu, each player chooses JS1 or JS2. While a pad is connected, other joysticks
(ones without XInput) are left out. Without one, a pad Windows reads itself is
used the same way, its buttons found in SDL's controller database
(SDL_GameControllerDB, the free, open source community list of hundreds of
pads, by Sam Lantinga and its contributors; the button at the foot of the tab
opens it):
its stick and D-pad, A and B (by position, as an Xbox pad's: the bottom face
button is A) as the joystick's buttons, its triggers or shoulder buttons as
the pedals, and its Back (Select) and Start. A pad the list doesn't know uses
its stick, its D-pad and its first two buttons (an 8BitDo also its L2 and R2
as the triggers). Untick this for the 1996 joystick handling.

Steering and the pedals are proportional once a pad has shown it has an
analogue stick or trigger (moved part of the way); a pad with only a D-pad and
buttons steers on or off, as the keyboard does. The game's Joystick Setup screen
shows which with its Analogue box, which follows the pad (`analogue=0` under
`[controller]` in BRRFIX.INI leaves the box to you, as in 1996).

**Deadzone**

How far the stick has to move before steering starts. Raise it if the vehicle
drifts with the stick at rest.

**Sensitivity**

How much stick movement gives full lock: at 100% you reach full lock at the
end of the stick's travel; higher values reach it sooner.

**Accelerate / brake**

- **Triggers** (the default): the right trigger accelerates, the left one
  brakes and reverses.
- **Up / down (1996):** push the stick up to accelerate and down to brake, as
  with the original joystick.

In a race, Start pauses it and carries on, as the Pause key does, and Back
(View on newer pads) ends it, as Esc does.

**Joystick buttons in a race** (both experiences, any joystick or pad)

Button 1 (A on a pad) is nitro, as it always was, and button 2 (B) now respots
your vehicle, as your respot key (right Ctrl, unless you changed it) does; in
1996 button 2 did nothing in a race. It works for each player on their own
joystick (JS1, JS2 or the pedals' JS1), and the respot key still works too.
A press of button 2 that starts while the race is paused, such as the one
that answers END RACE? with "carry on", doesn't respot, even if you're still
holding it when the race carries on.

**Pausing and ending a race**

A race can be paused once the lights turn green (pausing during the start's
countdown is ignored: the camera's zoom and the countdown carried on through
it). The sound effects and the commentary pause with the race and carry on
with it; the music plays on.

Switching away from the game during a race (Alt+Tab, the Windows key) pauses
it, as the Pause key would, so it's waiting for you when you come back: press
Pause or Start to carry on (or P, with the Modern TKL keyboard mappings). In
1996 the game simply stood still while you were away, and carried on the
moment you came back. If you switch away during the countdown and come back
before the lights turn green, it doesn't pause. Network races, the demo and
recordings aren't paused.

With the Modern experience, PAUSED shows in the middle of the darkened race
while it's paused, and Esc or Back doesn't end the race straight away: it
pauses it and asks END RACE?, with YES and NO (NO is chosen at first).

- **Left and right** (the arrow keys, the stick or the D-pad) choose.
- **Return, Enter or A** does what's chosen: YES ends the race, NO goes back.
- **Esc, Back or B** goes back at once.

Going back carries on with the race, or returns to PAUSED if you'd paused it
first. While END RACE? is up, Pause, P and Start do nothing. It animates as the
menus do: with Original-ish menu animations the chosen answer holds still and
the rest moves; with Inverted only the chosen answer moves. During the start's
countdown, Esc and Back end the race at once, as in 1996, as they do with the
1996 experience. In split-screen races PAUSED and END RACE? show in the
middle of the screen, across both views, and either player's controller can
answer END RACE? (left, right, A and B).

### Vibration

For a pad that can vibrate. The pad goes still whenever the race does, for
example when you pause.

**Enable vehicle damage vibration**

A short buzz from the pad whenever player one's vehicle is damaged in a crash
or a hard landing, and a longer one when it's wrecked; scraping along a wall
keeps it buzzing. It follows the game's own damage option, which is on unless
you turn it off in the game's menus: with damage off, vehicles take none, so
the pad stays still.

**Enable nitro boost vibration**

A steady, lighter rumble from the pad for as long as player one's nitro flames
show.

**Intensity**

How strong the damage buzz is, in percent of the pad's power (80% by
default); the nitro rumble is half as strong.

## Menus

### Navigation

**Device** (both experiences, any joystick)

Which runs the game's menus:

- **Controller / keyboard** (the Modern experience's default): a joystick, a
  pad or the keyboard, as below, from the first screen. There's no mouse
  pointer, and the mouse is ignored in the menus.
- **Mouse (1996)** (the 1996 experience's default): the mouse, as in 1996, with
  its pointer. A joystick's button 1 and the keys the 1996 menus had (such as
  Return and Esc) still work, but nothing below.
- **Auto:** both. The menus start with the mouse; using a joystick, a pad or
  the keyboard's navigation keys hands them over, and moving the mouse hands
  them back (more below).

With Controller / keyboard or Auto, a joystick, a pad or the arrow keys can run
the menus; with Controller / keyboard they start that way: after the name
screen, the main menu's top item is selected. Up and down (the stick, the D-pad or an arrow key)
step through every item in reading order (along a row, then the next row),
with a click, stopping at the top and the bottom; left and right move along a
row. A slider (vision and texture distance on Display, the CD and effects
volumes on Sound, each player's damage) is one item: left and right move it, a
step a push. The D-pad works on a modern pad and on a joystick Windows reads
itself (its hat). Button 1 (A) or Return chooses, and ticks or unticks a box;
button 2 (B) or Esc goes back (on the first screens, as with Esc, it quits the
game), and button 2 also ends the attract demo and track select's View. Where
the arrow keys change the race, the logo or the car, left and right still do
that, and the arrow buttons themselves are skipped. On the globe (track
select), button 1 works as Return: the first press chooses the track the globe
is showing and the second goes on; turn the globe to another track first and
the press chooses that one instead. The next screen starts with Race selected
(move left for View or Car). With Controller / keyboard or Auto, any input on the
main menu (a key or the joystick, and with Auto the mouse) holds back the attract demo for another 15
seconds, as if the menu had just appeared (in 1996 it started 15 seconds after
the menu appeared, however busy you were).

The name screen starts with the last name you entered, so button 1 accepts it;
if the game asks "Create new file?", button 1 is Y and button 2 is N. Each
player's controls come from the Input tab's Player 1 and Player 2,
whichever device runs the menus (the game's Options, Joysticks can still
change them).

In a split-screen game, player 1 runs the menus, but when it's player 2's turn
to choose a character and colour, or a vehicle, player 2's controller takes
over (when player 2 is on joystick 2): player 1's controller is ignored until
player 2 chooses OK or backs out.

With Auto, moving the mouse brings back the pointer and hands the menus to the
mouse (other keys do what they always did and leave the controller in charge),
until you use the stick, the D-pad, a button, an arrow key, Return or Esc again
(that press also does its usual job, such as left and right changing the
vehicle); a race keeps the menus as they were, so the results come back the
same way. On the keys screen (Define Controls, and Options, Controls) every key
you press goes to the control being set, as in 1996: there the selection only
shows which control that is. Return isn't given to a control: it's OK, and keeps
the controls you've set. Once Respot (the last) has its key, OK is selected and
nothing more is taken: Return or button 1 (A) is OK, and Esc or button 2 (B)
leaves without keeping them. To start again from Accelerate, leave the screen
and come back. The recording name is left to the keyboard (button 2 still goes
back).

Whichever the device, the number keys (1 to 0 above the letters) do nothing in
the menus. In 1996 they were shortcuts: 1 to 5 chose the main menu's rows and
removed the globe's chosen tracks, and 1 and 2 chose a joystick on the
Joysticks screen. You can still type them in a name and give them to a
control.

**Menu animations** (with Controller / keyboard or Auto; Inverted by default)

The menus' texts and buttons shimmer and wobble, as they always have.
Inverted: only the selected item moves, everything else is still. Original-ish:
the selected item stops, so it stands out, while everything else carries on.
Either way it covers the item's text, its button or tick box, its border and
its label (such as "PL1:" beside a slider), and a slider's bar and knob, from
the moment a screen appears.
While the joystick or the arrow keys have the menus, the buttons only the
mouse needs are put away: the globe's Select (button 1 or Return chooses the
track) and "Next" on Choose Your Vehicle, where the globe's left and right
arrows are shown instead, as a sign that left and right change the vehicle
(they're never selected).

**Disable animated titles** (with Controller / keyboard or Auto; ticked with Inverted)

The screens' headings (such as SOUND OPTIONS) stay still too. Choosing Inverted
ticks it and Original-ish unticks it, but you can change it either way. The
screens that are one choice keep their headings moving: the name, the globe,
Choose Your Vehicle, the driver, the logo and the recordings.

**Suppress menu sound FX when track intro is playing** (Modern experience; on by
default)

With commentary on, a track's screen first plays a spoken introduction to the
track from the CD (or your ripped tracks), then its music. Ticked, the globe's
OK that takes you there is a soft click ("UI Click Soft") instead of the game's
own sound, and while the introduction plays, the game's menu sounds (choosing,
OK and back; with commentary, its voice clips) are the soft click too, so
nothing talks over it. The navigation's click still plays as the selection
moves, and anything already playing plays on. The game's sounds are back once
the introduction ends, or when you start the race or leave the screen. Races
are never affected. It needs the music; without it there's no introduction.

**Return to globe screen after race** (Modern experience; on by default)

After a single race, whether you finished it or ended it with Esc, the results
screen goes back to the globe, ready to choose the next track, instead of the
main menu. Your vehicle, driver and logo stay as they were. Tournaments and
split-screen series go on as before.

**Network and Modem** (Modern experience)

The multi-player screen's Network Play and Modem need DirectPlay's network and
modem services, which today's Windows, Wine and Proton don't have. With the
Modern experience, choosing either (with the mouse, its key or a controller)
plays an error sound ("UI Error Pop") and stays on the screen; Split Screen
works as ever. Its Players count (how many play a network game; split screen
is always two) stays at 2: choosing it plays the same sound. The 1996
experience leaves them all as they were.

The last name is kept in BRRNAME.TXT in the Game folder, and the sounds ("UI
Click Deep", "UI Click Soft" and "UI Error Pop" by SoundShelfStudio, from
Pixabay) in Game\SAMPLES\ as JOYCLICK.WAV, SOFTCLIK.WAV and ERRORPOP.WAV.

### Graphics

**Vehicles and characters resolution** (Modern experience; Higher by default)

The menus are 320x200 pictures, enlarged to fill your screen, and in 1996 the
vehicles turning on Choose Your Vehicle, the drivers, the logo screen's jeep
and the cars on the results were drawn into those small pictures too, so they
came out blocky on today's screens. Everything drawn over them (the buttons,
the texts) and the rest of the menus stay the game's own whichever you choose.

- **Original (1996):** drawn into the menus' 320x200 pictures, as in 1996.
- **Higher** (the default): drawn a second time at half the menus' size on
  your screen each way, and shown over the menu: 640x400 on the Steam Deck,
  640x600 on a 1080p screen. Smoother than 1996, but still a little chunky,
  in keeping with the menus around them (the same idea as Half for races).
- **Highest:** drawn at the menus' full size on your screen (960x800 on the
  Steam Deck, 1280x1000 on 1080p), as sharp as the races at Full.

**Widescreen menu backgrounds** (Modern experience, with Full, Half, Quarter or
Eighth and Native widescreen, in full screen or a window; on by default)

With native widescreen the menus stay 4:3 in the middle of the screen.
Ticked, each menu's background picture is enlarged to the screen's whole
width instead of leaving black bars, sharply (each of its pixels repeated),
with the menu's text, buttons and 3D drawn over it where they always were.
As the picture is wider than it was, some of it is cropped: the top for
most menus; the top and bottom on the globe where you choose a race (whose
globe and lettering are drawn round, with square pixels); and on each
track's picture whichever part keeps the track's title in view. The mouse
pointer stays inside the menu, so it's never cut off at its sides. On the
car screen the car is drawn a little smaller, as its left side used to be cut
off where the 1996 screen ended. The title picture at the start is a
widescreen version made for Big Red Launcher, across the whole width (on a
16:10 screen, such as the Steam Deck's, the 1996 picture fills the screen
instead). Unticked: black bars at the sides, and the 1996 title picture.

**Results: vehicles to one scale** (Modern experience; on by default)

The results screen shows each place's vehicle. In 1996 each was framed by its
own size, so they all looked about as big: a Beetle as small as a Mini. With
this on, all six are drawn to one scale, the biggest as before, so they're as
big as each other as they are in a race. Untick it for the 1996 look.

**Menu colour fix** (Modern experience; on by default)

Each menu screen has its own colours, and the game's white is tinted to suit
each one: the menus' letters, buttons, arrows and tick boxes come out mint on
the controls screen, pink on the game screen, blue on the joysticks screen,
yellow on the results. Ticked, they're pure white on every screen (fading in
and out with the screen as before). Untick it for the 1996 tints.

**Use new lighting model** (with Sun lighting; on by default)

The menus' vehicles and characters (car select, the character screen, the
results) lit with the same light as the races' trucks: the side towards the
light bright, the side away from it softer, in their own painted shades.
Untick it for the 1996 menus' lighting. With Sun lighting (Renderer tab) set
to Original (1996) the menus keep the 1996 lighting, and the box is greyed out.

## Advanced

### Game

**Language**

The game's language, as in its window's Language menu: English (the default),
USA, French, German, Italian, Spanish or Japanese. It applies from the first
screen, "Enter your name". The window's Language menu still works, but only
until the game is closed: next time, this setting is used again.

**The title screen at the start**

Big Red Racing's title picture stays for 5 seconds before "Enter your name":
on a 1996 PC it stayed while the game loaded, which today takes a moment.
Esc, Space, Enter, a mouse click or any controller button skips it, and the
game carries on as in 1996, fading it out. With Widescreen menu backgrounds
it's a widescreen version of the picture on a 16:9 (or wider) screen; on a
16:10 screen, such as the Steam Deck's, the 1996 picture fills the screen
itself. There's no setting here: [display]
splash_seconds in BRRFIX.INI sets the time (0 for 1996's moment).

### Clock

**Tick rate**

The game's clock "ticks" a fixed number of times a second, and everything in
it, the physics, the timers and the countdown, moves on by ticks.

- **70.0 (DOS original):** the DOS version's rate, which matches real seconds
  (the default).
- **71.43 (Windows original):** the rate the 1996 Windows version ran at,
  about 2% faster than real time.

**Catch-up**

The game runs its physics in ticks, and before each picture it runs as many
ticks as have passed on the clock since the last picture. Usually that's one
or two. But if the PC pauses for a moment (loading, another program, a hiccup
in Windows), many ticks pile up, and the game runs them all at once before it
draws again: on screen, everything jumps forward to where it should be by now.

Catch-up sets how many ticks it will run at once:

- **8 ticks** (the default): at most about a tenth of a second at once. After a
  long pause the game skips the rest of the missed time instead of jumping, so
  the picture stays steadier, and the race carries on a fraction of a second
  behind the clock.
- **35 (original):** up to half a second at once, as in 1996.

The physics is the same either way; only how a pause is made up changes. If in doubt, pick 8 on modern systems as it will make the game feel smoother.

### Frames (Modern experience)

**FPS Counter**

A small display in the picture's bottom right corner, in menus and races:

- **Off** (the default).
- **Frame rate:** the pictures shown each second, worked out twice a second.
  With the Target at Display rate it should sit at your screen's
  refresh rate; if it's lower, your PC can't draw the races that fast (a
  smaller Resolution on the Display tab helps most).
- **Frame rate and graph:** the frame rate, the average time between
  pictures in milliseconds, and a graph of the last 64 pictures. Each is a
  column as tall as the time from the picture before it; the dotted line is
  the time one picture should take at the Target (the graph's top is
  twice that, or more when pictures take longer). Each column is split, from
  the bottom, into what took the time:
  - **T** (blue): the game's ticks, its physics and computer drivers (races
    only);
  - **G** (green): the game drawing the race;
  - **C** (yellow): Big Red Launcher composing the picture (full colour, the
    sky, the shading, the race dashboard);
  - **P** (red): presenting, handing the picture to the screen;
  - **-** (grey): everything else (the menus' own work, for one);
  - **W** (dark grey): waiting, as the Target holds the game back.

  So a column reaching the dotted line with dark grey at its top is a picture
  that was ready in time; a column taller than the line came late.

**Pacing** (with a Target)

When the game works out where everything is for each picture:

- **Automatic** (the Modern experience's default): When shown while your PC
  keeps up, Frame start while it doesn't, chosen as the game runs (a switch at
  most once a second).
- **Frame start:** when the game starts each picture. The picture is then
  shown when it's ready, a little later each time by however long it took to
  draw.
- **When shown:** for the moment the picture will be handed to the screen.
  Big Red Launcher sets those moments a steady distance apart (with Display
  rate, the screen's own refresh, measured where Windows can measure it), the
  game works out and draws the picture, and the launcher hands it over at its
  moment. Motion should be steadier, as every picture shows the moment it's
  seen, while your PC keeps up with the Target; when it can't, motion
  is less steady than with Frame start.

Pacing needs a frame rate to keep to, so with the Target Unlocked pictures
are paced from their start, and Pacing is greyed out. The physics, and how fast the game runs, are the same either
way.

### DOS executable

**Patch the DOS .EXE** fixes the DOS version's RACING.EXE in the Game
folder (the same game fixes, for DOS PCs and DOSBox), keeping the original as
RACING.ORI, and corrects the broken 3D models (Data tab) in CITY4.LEV,
INGAME.WAP and TEAMS.TEA, keeping those as CITY4.ORI, INGAME.ORI and
TEAMS.ORI. The Windows version reads the corrected files just as well. Press it
again on a patched RACING.EXE to put the originals back. On one patched by an
earlier version, it offers to update it.

### Troubleshooting

**Drawing threads** (Modern experience)

Each picture the game draws is finished by Big Red Launcher before it goes to
the screen: turned into full colour, with the smooth sky, the smoother
shading, the widescreen menu backgrounds and the race dashboard laid on top.
With several threads, that work is split into strips done by several
processor cores at once, which is quicker. The picture is exactly the same
either way.

- **Automatic** (the default): one thread per processor core, up to 9.
- **1 (off):** all of it on the game's own thread, as before.
- **2, 4, 8:** that many.

It needs PATCHNT.DLL next to Big Red Racing.exe (it's in the zip), and
Windows XP or later, Wine or Proton; without it, the game's own thread does
the work. Try 1 if you suspect a problem with it.

**Log**

Writes BRRFIX.LOG next to Big Red Racing.exe: what was fixed and how the clock
ran. It's off by default; turn it on if you're reporting a problem, and send
the file with your report.

## Updates

Shows this Big Red Launcher's version and the day it was built.

**Check for updates automatically** (on by default; not on Windows 95, 98 or
ME): the first time you open this tab after Big Red Launcher starts, it asks
GitHub which is the latest release of Big Red Launcher (github.com/reeshub/brrfix).
If it's newer than yours, the tab is labelled "Updates*" and says so, in bold: "An
updated version of Big Red Launcher is available. Please visit GitHub to
download it." It sends nothing about you or your PC; untick it (and Save) to
stop it asking.

**Open the Releases page** opens github.com/reeshub/brrfix/releases in your web
browser, where new versions of Big Red Launcher and the DOS patch are
published.

## The buttons

- **Skip this window next time:** starts the game straight away from now on.
  Hold Shift while starting, or start with -setup, to see this window again.
- **Help** (bottom left): opens this file (or press F1).
- **Play:** saves the settings and starts the game. Until the game's window
  appears, a small note says it's starting (saving the settings, then
  patching the game), which can take a few seconds on some PCs. The launcher
  ends with the game; start it again to change something.
- **Save:** saves the settings without starting the game.
- **Quit:** closes the window without saving.

## The folders, and WINRACEP.EXE

Big Red Racing.exe and its files sit in a folder of their own, with the game
in a folder called Game inside it, and the CD music in a folder called Music.
(To use the game where it is instead, set [launcher] game= in BRRFIX.INI to
its folder, for example game=C:\BIGRED.)

The game's own files are left as they are. Windows 10 and 11 refuse to start
the 1996 WINRACE.EXE as it is: the linker that made it in 1996 wrote its file
headers carelessly, which Windows 95 didn't mind. So when you press Play, the
launcher makes WINRACEP.EXE ("P" for patched) beside itself: a copy of the
game's WINRACE.EXE with those headers corrected, which works on every version
of Windows, and using our PATCH.DLL (the fixes) where the game used its own
TIMER.DLL. It starts that copy in the Game folder. If the game's WINRACE.EXE
changes, the copy is made again.

The Data tab's fixes are copies too: corrected copies of a few of the tracks'
files, in a folder called Data beside Big Red Racing.exe (Data tab).
Deleting the folder does no harm: it's made again when the game starts.

## Starting from Steam

Add Big Red Racing.exe to Steam as a non-Steam game. Launch options:
**-play** skips the settings window, **-setup** always shows it. Any other
options are passed on to the game.

## Where the settings are kept

BRRFIX.INI (the fix's settings) and ddraw.ini (cnc-ddraw's, for full screen),
next to Big Red Racing.exe. GAMEFILES.INI, beside them, notes whether the
game's files have been checked (Before the first start), and where Install Game
Files.bat downloads the game's two zips from. Each setting is explained in the files, and some that the
window doesn't show can be changed there. The launcher changes only the values
it shows, and keeps everything else in the files as it was.

## Licence

Big Red Launcher is free software: you can redistribute it and/or modify it
under the terms of the GNU General Public License as published by the Free
Software Foundation, either version 3 of the License, or (at your option) any
later version. It comes with NO WARRANTY. See LICENSE.txt, next to Big Red
Racing.exe, for the details; THIRD-PARTY.txt lists the parts by others and
their licences. Big Red Racing itself is not included, and not covered by this
licence.
