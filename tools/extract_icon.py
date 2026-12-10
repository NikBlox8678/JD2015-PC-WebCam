"""Extract the title thumbnail from an owner's Xbox LIVE/PIRS/CON container.
The PNG is stored inside ICO without modification; no image library is needed.
"""
import argparse,struct,zlib
from pathlib import Path
p=argparse.ArgumentParser();p.add_argument('container',type=Path);p.add_argument('--output',type=Path,default=Path(__file__).resolve().parents[1]/'private/icon/jd2015.ico');a=p.parse_args()
with a.container.open('rb') as f: data=f.read(0xB000)
if data[:4] not in (b'LIVE',b'PIRS',b'CON '): raise SystemExit('Expected an Xbox content container, not default.xex or ISO.')
# Xbox content header: package/title thumbnail lengths and slots.
candidates=[]
for size_at,start in [(0x1716,0x571A),(0x1712,0x171A)]:
    size=struct.unpack_from('>I',data,size_at)[0]
    png=data[start:start+size]
    if 24<=size<=0x4000 and len(png)==size and png[:8]==b'\x89PNG\r\n\x1a\n':
        w,h=struct.unpack_from('>II',png,16)
        if 0<w<=256 and 0<h<=256: candidates.append((w*h,w,h,png))
if not candidates: raise SystemExit('No supported PNG thumbnail in this container.')
_,w,h,png=max(candidates,key=lambda x:x[0])
a.output.parent.mkdir(parents=True,exist_ok=True)
ico=struct.pack('<HHH',0,1,1)+struct.pack('<BBBBHHII',w%256,h%256,0,0,1,32,len(png),22)+png
a.output.write_bytes(ico)
print('Extracted original title icon:',a.output,w,h)
