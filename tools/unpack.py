import struct
from pathlib import Path
def sectors(f,lba,size):
    f.seek(lba*2352)
    raw=f.read((size+2047)//2048*2352)
    return b''.join(raw[i+24:i+2072] for i in range(0,len(raw),2352))[:size]

def walk(f,record,path=Path()):
    lba,size=struct.unpack_from('<I4xI',record,2)
    if not record[25]&2:
        yield path,lba,size
        return
    data=sectors(f,lba,size)
    i=0
    while i<len(data):
        n=data[i]
        if not n:
            i=(i//2048+1)*2048
            continue
        r=data[i:i+n]
        i+=n
        name=r[33:33+r[32]]
        if name in (b'\0',b'\1'):
            continue
        yield from walk(f,r,path/name.decode().split(';')[0].rstrip('.'))

import json
import re
import sys
from collections import Counter

root = Path(__file__).resolve().parents[1] / 'assets'
index = []
counts = Counter()

def save(folder, path, data, **metadata):
    relative = Path(folder) / path
    target = root / relative
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_bytes(data)
    index.append(dict(path=relative.as_posix(), bytes=len(data), **metadata))
    counts[folder] += 1

def models(data):
    # Some blocks have custom primitive packets. Retain the entire parent
    # block and record offsets instead of guessing where the packet list ends.
    for match in re.finditer(rb'\x41\x00{3}[\x00\x12]\x00{3}', data):
        start = match.start()
        base = start + 12
        if start % 4 or base > len(data):
            continue
        n = struct.unpack_from('<I', data, start+8)[0]
        if data[start+4] and (start or n!=256):
            continue
        if not 0 < n <= 512 or base + n*40 > len(data):
            continue
        total = 0
        for i in range(n):
            v, nv, normal, nn, prim, np, *groups = struct.unpack_from('<6I8H',data,base+i*40)
            size = sum(k*s for k,s in zip(groups,(20,24,28,32,12,16,16,20)))
            if sum(groups)!=np or (nv and (v < n*40 or base+v+8*nv > len(data))) or (
                nn and base+normal+8*nn > len(data)) or (
                np and base+prim+size > len(data)):
                break
            total += nv
        else:
            if total:
                yield start

def archive(path, data):
    n = struct.unpack_from('<H',data)[0]
    if not n:
        return
    offsets = struct.unpack_from(f'<{n}H',data,2)
    if offsets[0]!=1 or offsets[-1]*2048!=len(data) or sorted(offsets)!=list(offsets):
        raise ValueError(path)
    bank = False
    for i,(a,b) in enumerate(zip(offsets,offsets[1:])):
        if a==b:
            bank = False
            continue
        block = data[a*2048:b*2048]
        meta = dict(source=path.as_posix(), sector=a, slot=i)
        group, suffix = 'blocks','bin'
        if block.startswith(b'pBAV'):
            group, suffix = 'audio/banks','vh'
        elif bank:
            group, suffix = 'audio/banks','vb'
        elif block[:4]==b'\x10\0\0\0' and struct.unpack_from('<I',block,4)[0] in (2,3,8,9):
            group, suffix = 'textures','tim'
        elif locations := list(models(block)):
            if path.name != 'FDAT.T' or i >= 480 or i%10 not in (4,5):
                group = 'models'
            meta['modelOffsets'] = locations
        bank = suffix=='vh'
        save(group,path.with_suffix('')/f'{i:04}.{suffix}',block,**meta)

def extract(image):
    with image.open('rb') as f:
        header = sectors(f,16,2048)
        if header[:7]!=b'\1CD001\1':
            raise ValueError('Expected a raw Mode 2 disc image')
        for path,lba,size in walk(f,header[156:]):
            if path.is_absolute() or path.drive or '..' in path.parts:
                raise ValueError(path)
            if path.suffix in ('.XA','.STR'):
                f.seek(lba*2352)
                length = ((size+2047)//2048)*2352
                data = f.read(length)
                group = 'audio/xa' if path.suffix=='.XA' else 'video'
            else:
                length = size
                data = sectors(f,lba,size)
                group = {'.T':'archives','.TIM':'textures','.MIC':'audio/mic'}.get(path.suffix,'disc')
            if len(data)!=length:
                raise EOFError(path)
            save(group,path,data,lba=lba,isoBytes=size)
            if path.suffix=='.T':
                archive(path,data)
    (root/'index.json').write_text(json.dumps(index,indent=2),encoding='utf8')
    print(counts)

if __name__=='__main__':
    extract(Path(sys.argv[1]) if len(sys.argv)>1 else root.parents[1]/'Shadow_Tower.bin')

