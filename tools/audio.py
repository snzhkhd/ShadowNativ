"""Extract VAB samples to PCM previews. Playback pitch is controlled by the game."""
from array import array
from pathlib import Path
import argparse
import json
import struct
import sys
import wave

ASSETS = Path(__file__).resolve().parents[1] / "assets"
FILTERS = ((0, 0), (60, 0), (115, -52), (98, -55), (122, -60))


def decode(data):
    if len(data) % 16:
        raise ValueError("Partial SPU block")
    pcm = array("h")
    recent = older = 0
    loop = None
    for pos in range(0, len(data), 16):
        header, flags = data[pos:pos+2]
        if flags == 7:
            break
        if flags & 4:
            loop = len(pcm)
        if header >> 4 >= len(FILTERS):
            raise ValueError(f"Unknown predictor at offset {pos}")
        a, b = FILTERS[header >> 4]
        shift = header & 15
        for byte in data[pos+2:pos+16]:
            for code in (byte & 15, byte >> 4):
                signed = code if code < 8 else code - 16
                value = ((signed << 12) >> shift) + ((a*recent + b*older + 32) >> 6)
                older, recent = recent, max(-32768, min(32767, value))
                pcm.append(recent)
        if flags & 1:
            if not flags & 2:
                loop = None
            break
    if sys.byteorder != "little":
        pcm.byteswap()
    return pcm.tobytes(), loop


def samples(header):
    data = header.read_bytes()
    if data[:4] != b"pBAV":
        raise ValueError(header)
    programs, _, count = struct.unpack_from("<3H", data, 18)
    table = 2080 + programs * 512
    if count > 255 or table+512 > len(data):
        raise ValueError(header)
    lengths = struct.unpack_from("<256H", data, table)[1:count+1]
    body = header.with_name(f"{int(header.stem)+1:04}.vb").read_bytes()
    size = 8*sum(lengths)
    if size > len(body) or size+table+512 != struct.unpack_from("<I", data, 12)[0]:
        raise ValueError(f"Bank size mismatch in {header}")
    offset = 0
    for number, length in enumerate(lengths, 1):
        end = offset + length*8
        yield number, decode(body[offset:end])
        offset = end


def export(rate):
    banks = ASSETS / "audio/banks"
    output = ASSETS / "audio/wav"
    index = []
    headers = sorted(banks.rglob("*.vh"))
    if not headers:
        raise FileNotFoundError("Run unpack.py before audio.py")
    for header in headers:
        folder = output / header.relative_to(banks).with_suffix("")
        folder.mkdir(parents=True, exist_ok=True)
        for number, (pcm, loop) in samples(header):
            target = folder / f"{number:03}.wav"
            with wave.open(str(target), "wb") as stream:
                stream.setparams((1, 2, rate, 0, "NONE", "not compressed"))
                stream.writeframes(pcm)
            index.append(dict(path=target.relative_to(output).as_posix(),
                              frames=len(pcm)//2, loopStart=loop, previewRate=rate))
    (output / "index.json").write_text(json.dumps(index, indent=2), encoding="utf8")
    print(f"{len(headers)} banks, {len(index)} samples")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--rate", type=int, default=22050)
    args = parser.parse_args()
    if not 4000 <= args.rate <= 192000:
        parser.error("Choose a preview rate between 4000 and 192000 Hz")
    export(args.rate)
