# Shadow Tower Native

Run commands from this directory. The original port and disc image stay in the parent directory.

~~~powershell
python tools/unpack.py ../Shadow_Tower.bin
python tools/textures.py
cmake -S . -B build -DCMAKE_PREFIX_PATH=F:/RayLib/raylib-5.5
cmake --build build --config Release
./build/Release/AssetViewer.exe assets --check
./ViewTextures.cmd
~~~

Requires Python 3.10+, Pillow, CMake 3.20+, C++20 and raylib 5.5.
On systems with a raylib CMake package omit CMAKE_PREFIX_PATH.
Only Windows x64 has been built and checked.

Use Left/Right for one texture, Page Up/Down for 50, R to reload.
Copy a file from assets/png to the same relative path under assets/override
and edit the copy. See below for environment texture overrides in the 3D viewer.
Extraction overwrites generated files but leaves overrides alone.
Indexed TIM previews use the first palette and approximate transparency.

## First-person exploration

Run ShadowNative.cmd without arguments to start on foot in area 0.
Use WASD to walk, mouse to look, Shift to run and hold left Alt to release
the pointer. F1 toggles diagnostics. G switches to flight, Home returns to
the entrance in area 0. Escape quits. Passing an area number explicitly
opens the overview as before. This is an exploration build with no combat
damage or story progression.

Approach a door on foot, face it and press E when the prompt appears.
Passages currently use paired 0xFC events from FDAT slot 3, section four.
The destination is checked against the collision floor and the view faces
away from the return door. The source door plays clip 0 and the return door plays clip 1.
Opening and closing times are provisional. This exploration mode does
not enforce locks or preserve creature state between visits.
Use 0 --door-capture to exercise the first passage from the tower to area 4.

## Disc layout

assets/index.json lists the original ISO paths, LBAs and archive slots.
XA and STR preserve all 2352 bytes per sector. Other files use ISO payloads.
Archive entries preserve sector padding. Empty slots have no output file.
The original T files remain under archives. Unknown entries go to blocks.
The models directory contains candidate model containers, with byte offsets
in modelOffsets. Static geometry decoding is available.
Bank headers are identified by pBAV and the following slots are presumed
sample data. Use tools/audio.py to decode the banks. Generated assets and builds are ignored by Git.

## Native scene viewer

Run ShadowNative.cmd to open the tower. Left and Right cycle through
populated areas. Hold the right mouse button to look around. WASD moves,
Q/E changes altitude, Shift boosts speed, F resets the view and Tab toggles
wireframe. Home in area 0 moves to the estimated new-game eye position.
The initial view direction and height corrections are provisional.

~~~powershell
./ShadowNative.cmd 1
./ShadowNative.cmd --model assets/models/ST/CHR0/M01/0000.bin
./build/Release/ShadowNative.exe --check-all
python tools/level.py --check
~~~

The C++ loader reads FDAT placements and static meshes directly. See LEVEL.md.
Override area blocks under assets/override/blocks/ST/COM/FDAT using the same
file names. Standalone models without companion textures use neutral shading. Animated objects,
player physics and scripts are pending. A model preview shows the first
decodable mesh collection in a block. Decoding checks do not verify appearance.


## Experimental walking

Home in area 0 enters walking mode. F returns to flight. C toggles the
display between visual tiles and the alternate FDAT slot 5 geometry.
Walking uses the latter for wall and clearance tests with visual triangles
as a fallback for missing floor surfaces. The initial eye height is 1600
game units above the measured floor. The player starts beyond the entrance
blocker facing the staircase until the scripted rockfall is implemented.
Walking supports 512-unit stairs and collisions with active creatures.
There is no gravity yet. The --check-all command verifies the entrance
blocker and walks down and back up the stairs at three step sizes.

Before pushing main, run python tools/check_publish.py from this directory.
It checks the history reachable from HEAD for unexpected paths, binaries
and large files. Review source diffs separately for embedded game content.

## Area textures

T switches between textured and shaded visual geometry. FDAT slots 0 and
6 supply pairs of VRAM rectangles and pixel rows. Slot 0 is absent in
areas 44 through 47. Each row is stored within one 32 KiB streaming chunk.
The viewer expands page and palette combinations into a point-sampled
atlas at load time. Lighting, animated palettes and PS1 blending are not
reproduced. Unavailable texels use white.

## Modding area textures

Run ./ShadowNative.cmd --export-pages to write 256x256 PNG pages under
assets/png/areas. Each filename identifies a texture page and a palette.
Copy a page into assets/override/areas keeping its area folder and name.
For example, copy assets/png/areas/0/page_133_clut_30720.png to
assets/override/areas/0/page_133_clut_30720.png. Edit the copy and
press R in the textured 3D view to reload. Remove the copy and press R
to restore the disc colors. Export ignores PNG overrides. It overwrites
generated previews, so keep edits in the override folder.

Press G to land on the first suitable surface below the free camera in
any area. Press G again to fly from the current location. If there is no
floor or too little headroom, the camera remains in flight. Walking speed
is independent of view pitch and map size.

Run ctest --test-dir build -C Release --output-on-failure for synthetic
navigation tests that require no game files.

## Sound bank previews

After unpacking, run python tools/audio.py to decode local VAB banks into
assets/audio/wav. The index records frame counts and loop starts. Use
--rate to change the preview sample rate from 22050 Hz. The game controls
pitch separately. These files do not include XA streams or music sequences.
Run python -m unittest discover -s tests to check the decoder.

## Creature previews

Run ./ShadowNative.cmd --model assets/models/ST/CHR0/M01/0000.bin
to load a creature and its companion TIM chain. T toggles textures.
The viewer looks for the second slot in each group of five CHR or VS_CRT
slots. The --check-all command reports UVs outside the loaded rectangles.
Models without a usable companion retain neutral shading.

For morph animation previews run
./ShadowNative.cmd --model assets/models/ST/CHR0/M01/0010.bin
and use N to cycle clips, Space to pause, and Left/Right for other
models in the same folder with companion textures. The preview
interpolates signed vertex displacements with an estimated 30 Hz clock.
Rigid multi-object clips use parent transforms and timed keyframes. M24 and its VS counterpart
skip a clip whose target points at the geometry header.
Append --capture 4 to save the pose at preview tick 4 to scene.png.

The TIM exporter writes the first image as 0001.png and subsequent
fragments as 0001_001.png, 0001_002.png and so on. To replace one
fragment, copy it from assets/png/ST/CHR0/M01 to the matching folder
assets/override/ST/CHR0/M01. Keep its dimensions and name. Press R
in the textured model view to reread the local replacements.

## Level actors

Press N to inspect the next loaded actor, B to hide or show actors and
Space to pause their animation. For a reproducible view use
./ShadowNative.cmd 1 --creature-capture 0. The number is the index after
spawn rolls. The viewer reads up to 64 records per area from the second
section of FDAT slot 3. These include objects such as doors. Position uses
coarse tile coordinates and signed local offsets (sub_8004AC38). Chance
uses the comparison from sub_8004B2DC with a fixed preview seed per area.
This does not reproduce the global random sequence or saved world state.

## Actor simulation

Run ./ShadowNative.cmd --check-actors to simulate 300 ticks per enabled
record with two nearby observer positions. This is a diagnostic scenario.
The viewer uses the camera as observer, including in free flight.

The common controller is reconstructed from the area 1 overlay in FDAT
slot 2 (load address 0x801EB560). Detection uses the distance and relative
angle calculations in sub_8004E324 and the probability branch at 801EC740.
The action mask, weighted selection and movement windows follow 801EC958,
801ECBCC and 801EBEC4. Per-kind parameters come from FDAT slot 3.
The 0xffff type is treated as a prop. Other areas reuse this controller
provisionally. The original area-specific scripts, damage resolution,
flight physics and special action transitions are incomplete. Movement
uses the native walking collision approximation. The preview runs at 30 Hz.

For a fixed simulation tick run ./ShadowNative.cmd 1 --creature-capture 2 45.
Morph playback follows each action's 4096-unit phase. Segment lengths and
interpolation follow sub_80033CFC. Standalone previews without an actor
advance by 256 phase units per tick.

For action 0x20 the viewer reads advance and retreat windows and up to
three contact marks. CONTACT means the observer passed the original
distance, height and angle checks on a marked tick. It does not deduct HP.
Unmarked attacks and projectile actions require separate handlers.

The viewer uses the FDAT zone of the collision triangle below the camera
as the observer zone. Transition tiles (255) retain the last known zone.
Actors in ordinary zones wait four ticks after a change before activation.
Actors in zone 255 can also activate within 0x7000 horizontal game units.
Dormant creatures stay visible in flight for inspection. Walking hides
them and defers spawning slots 0 through 55 within two world units. The --check-actors
diagnostic bypasses zone gating. In walking mode an approximate line
from the upper body to the observer checks the collision mesh and solid
scenery before detection and contact. This is a native approximation.

## Area scenery

The fourth section of FDAT slot 3 also places MO objects. The renderer
loads slot 3 * kind from MO.T for IDs 0 through 217, using the original
cell coordinates, signed offsets and yaw. Shared VRAM block 481 supplies
additional texture data. Type 50 scenery uses the original clip speed, one-shot, return and loop modes.
Press E within the object's horizontal and vertical limits. Area 4 grave 19 accepts use within 1200 PSX units regardless of facing. Once its phase exceeds 0xA00 (tick 43), skeleton 32 rises over eight ticks. Grave 12 does not release it. The command
4 --grave-use 46 captures the first grave after activation. One-shot events
remain open across area changes during the current session. Player and creature movement use the radius in definition +4,
with vertical bounds from the model. Zero-radius objects have no cylinder. Interior doors and grave covers in
area 4 swap their paired FDAT collision tiles at phase 0xC00. This timing
is provisional. The floor and both approaches to each door are checked
by --check-all. Walk onto the opening of grave 12 to drop to the lower
corridor. The landing uses the collision mesh. Acceleration is provisional
and horizontal movement is suspended during the descent.
For short definition sections the area 0 table is used as a fallback. Use 4 --scenery-capture
for the pillars and 4 --graves-capture for the graveyard.
