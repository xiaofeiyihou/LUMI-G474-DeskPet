"""Lossless PNG export directly from the simulated 16-bit screen bus."""
from pathlib import Path
import re, struct, zlib
root = Path(__file__).resolve().parents[1]
dst=root/'Docs'/'screens'
dst.mkdir(parents=True,exist_ok=True)
def chunk(key, data):
    return struct.pack('>I',len(data))+key+data+struct.pack('>I',zlib.crc32(key+data))
def dump(path,width,height,raw):
    head=struct.pack('>IIBBBBB',width,height,8,2,0,0,0)
    assert len(raw)==3*width*height
    rows=b''.join(b'\x00'+raw[i:i+width*3] for i in range(0,len(raw),width*3))
    path.write_bytes(b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',head)+chunk(b'IDAT',zlib.compress(rows,9))+chunk(b'IEND',b''))
def read(f):
    width,height=map(int,re.search(r'(\d+)x(\d+)$',f.stem).groups())
    raw=bytearray()
    for (v,) in struct.iter_unpack('<H',f.read_bytes()):
        raw.extend((int((v>>11)*255/31),int(((v>>5)&63)*255/63),int((v&31)*255/31)))
    return width,height,bytes(raw)
for f in (root/'build').glob('*.565'):
    dump(dst/(f.stem+'.png'),*read(f))
def sheet(names,w,h,path,gap=10):
    frames=[[read(root/f'build/{k}-{w}x{h}.565')[2] for k in row] for row in names]
    fullw=(w+gap)*len(names[0])+gap
    bg=b'\x04\x0a\x13'
    pixels=bytearray(bg*gap*fullw)
    for row in frames:
        for y in range(h):
            pixels+=bg*gap
            for frame in row:pixels+=frame[y*w*3:(y+1)*w*3]+bg*gap
        pixels+=bg*gap*fullw
    dump(root/path,fullw,(h+gap)*len(names)+gap,pixels)
sheet([['home','compass','level','wifi'],['weather','settings','hotspot','keyboard']],240,320,'Docs/portrait.png')
sheet([['home','compass','level'],['wifi','settings','hotspot'],['keyboard','clock','weather']],320,240,'Docs/landscape.png')
sheet([['touch','clock','diag','magcal'],['offline','forget','violet','symbols']],240,320,'build/extra.png')
sheet([['home','happy','compass','level']],240,320,'Docs/preview.png',8)
sheet([['diag','sensor','level','altimeter']],240,320,'Docs/sensors.png',8)
sheet([['diag','sensor','altimeter']],320,240,'build/instruments-wide.png',8)
print('Exported',len(list(dst.glob('*.png'))),'raw LCD captures')
