"""Extract static FDAT placements in tile units for the native renderer."""
import argparse
import json
from pathlib import Path
import struct

ASSETS = Path(__file__).resolve().parents[1] / "assets"
RECORD = struct.Struct("<12B")


def read_placements(layout, geometry):
    if len(layout) != 65536 or len(geometry) < 12 + 40 * 256:
        raise ValueError("Invalid size for FDAT layout or tile table")
    magic, _, count = struct.unpack_from("<3I", geometry)
    if magic != 0x41 or count != 256:
        raise ValueError("Expected 256 Shadow Tower tiles")
    for record in RECORD.iter_unpack(layout[:512 * RECORD.size]):
        tile, _, _, turns, _, _, _, _, x, y, z, fine_y = record
        if x == 255:
            continue
        if turns > 3:
            raise ValueError("Invalid rotation")
        start, vertices = struct.unpack_from("<2I", geometry, 12 + 40 * tile)
        if not vertices:
            continue
        if start < 40 * count or 12 + start + vertices * 8 > len(geometry):
            raise ValueError(f"Bad vertex range for tile {tile}")
        # sub_8001CB88 computes PS1 Y pointing down. One tile spans 4096 units.
        yield tile, x - 64, 64 - y - (fine_y - 128) / 32, z - 64, turns, 0


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("area", type=int, nargs="?", default=0)
    parser.add_argument("--check", action="store_true", help="validate all areas without writing")
    parser.add_argument("--output", type=Path, default=ASSETS / "level.tsv")
    args = parser.parse_args()
    index = json.loads((ASSETS / "index.json").read_text(encoding="utf-8"))
    slots = {entry["slot"]: ASSETS / entry["path"] for entry in index
             if entry.get("source") == "ST/COM/FDAT.T"}
    areas = [i // 10 for i in sorted(slots) if i < 480 and i % 10 == 1]
    if not areas:
        parser.error("No FDAT areas found")
    if not args.check and args.area not in areas:
        parser.error(f"Choose an area from {areas}")
    for area in areas if args.check else [args.area]:
        layout = slots[10 * area + 1]
        geometry = slots[10 * area + 4]
        rows = list(read_placements(layout.read_bytes(), geometry.read_bytes()))
        if not rows:
            raise ValueError(f"No geometry for area {area}")
        print(f"Area {area}: {len(rows)} placements, {geometry.relative_to(ASSETS)}")
        if not args.check:
            args.output.write_text("".join("\t".join(map(str, row)) + "\n" for row in rows),
                                   encoding="ascii")


if __name__ == "__main__":
    main()

