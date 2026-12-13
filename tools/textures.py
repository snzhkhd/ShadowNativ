from pathlib import Path
from struct import unpack_from
from PIL import Image

assets = Path(__file__).resolve().parents[1]/'assets'

def color(c):
    return tuple(((c >> shift)&31)*255//31 for shift in (0,5,10)) + (255 if c else 0,)

def decode(data):
    mode = unpack_from('<I',data,4)[0]
    offset = 8
    if mode in (8,9):
        length = unpack_from('<I',data,offset)[0]
        count = 16 if mode==8 else 256
        if length < 12+count*2:
            raise ValueError('short palette')
        palette = [color(c) for c in unpack_from(f'<{count}H',data,20)]
        offset += length
    length,x,y,w,h = unpack_from('<I4H',data,offset)
    if not w*h or length < 12+w*h*2 or offset+length>len(data):
        raise ValueError('bad pixel block')
    raw = data[offset+12:offset+12+w*h*2]
    if mode==2:
        img = Image.frombytes('I;16',(w,h),raw)
        result = Image.new('RGBA',(w,h))
        result.putdata([color(c) for c in img.getdata()])
        return result
    if mode==3:
        return Image.frombytes('RGB',(w*2//3,h),raw,'raw','RGB',w*2)
    if mode==8:
        raw = bytes(v for byte in raw for v in (byte&15,byte>>4))
    img = Image.frombytes('P',(len(raw)//h,h),raw)
    img.putpalette(bytes(v for entry in palette for v in entry),'RGBA')
    return img.convert('RGBA')

if __name__=='__main__':
    total = 0
    for p in (assets/'textures').rglob('*'):
        if p.suffix.lower()!='.tim':
            continue
        out = assets/'png'/p.relative_to(assets/'textures').with_suffix('.png')
        out.parent.mkdir(parents=True,exist_ok=True)
        try:
            decode(p.read_bytes()).save(out)
            total += 1
        except ValueError as error:
            print(p,error)
    print(total,'PNG files')
