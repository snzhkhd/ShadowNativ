# Shadow Tower static area placements

From Native after running tools/unpack.py, run these commands.

~~~sh
python tools/level.py --check
python tools/level.py 0
~~~

The check reads all 36 populated area layouts and validates tile references,
rotation values and vertex ranges. The second command writes assets/level.tsv
and prints its matching geometry path. Use area 1 for a smaller scene.
Changing area requires loading the corresponding geometry block too.

## Evidence for area 0

* In scr/st/sub_80044674.c initialization clears bytes 4?9 at 0x801B5920
  and calls sub_8003EA20, which calls sub_8003E874.
* sub_8003E874 writes area 0, cells (61,64,63), a Y offset of 0x5C0 and
  angle 0xC00. It also writes position (0x3D000,0x405C0,0x3F000).
  Converted to the coordinates below, the position is (-3,-0.359375,-1).
  sub_8003E734 subtracts 1600 from PS1 Y after two runtime offsets,
  giving an eye Y of 0.03125 when both offsets are zero.
* sub_80044EE8 copies the current area byte at 0x801B5924 to the pending
  area at 0x801B5930. sub_800456F8 multiplies that area by ten before
  looking up archive slots. These observations refer to initial state.
  A saved game or the alternate startup path in sub_80014544 can override it.

## File layout

For FDAT area N, slot 10*N+1 contains the placement array and slot 10*N+4
contains the visual geometry table. Area 0 uses 0001.bin and 0004.bin.
The layout begins with 512 records of 12 bytes. A cell X of 255 marks
an unused record. Area 0 has 508 occupied records, of which 224 reference
empty visual meshes and 284 are exported. Coincident cells can have
different tile IDs and are intentionally preserved.

sub_8001CB88 computes world positions from the table at 0x8017BED0.
Bytes 8, 9 and 10 give PS1 X, Y and Z in 4096-unit steps. Byte 11
adds (value - 128) * 128 to Y. Export subtracts cell 64 from each axis,
inverts Y and uses one tile as the unit. Byte 0 identifies a mesh.
Byte 3 gives the number of quarter turns. Apply (x,z) = (-z,x)
before translation. This rotation direction is inferred from exact
shared vertex positions in adjacent meshes. For area 1 it gave 1904
shared vertices versus 1354 with the opposite rotation. Byte 4 contains
flags changed at runtime in sub_8001C60C and is not applied as a mirror.

The TSV has no header. Columns are tile index, X, Y, Z, quarter turns,
and a reserved zero. Visibility data, moving objects, transitions and
collision meshes are outside this static export.

The C++ runtime reads the binary layout directly. It scales positions by
1/2048, so its XYZ values are twice the corresponding TSV values. The TSV
is an inspection aid and is not required for gameplay.
