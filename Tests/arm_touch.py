"""Simulate the pen, test raw panel mapping and check actual 16-bit FMC writes.
No debug adapter is used. Run after compiling with debug symbols.
"""
from gy87_bus import offsets
from arm_board import Board, UC_HOOK_MEM_READ, UC_HOOK_MEM_WRITE, u32, LOCAL
import struct,sys,zlib

def upgrade(path):
    # Construct a valid V3 slot with the exact former byte layout, touching
    # only the simulated flash. The first V4 save must use the other slot.
    legacy=bytearray(160)
    legacy[0:5]=b'Stars'
    legacy[33:41]=b'testonly'
    legacy[97:102]=b'VEGA3'
    legacy[110:118]=bytes([4,2,0,0,30,0,1,1])
    struct.pack_into('<h3h3H2h6f',legacy,118,-67,30,-9,-11,1800,1640,2200,1,3,0.064,0,-11,0,0.081,-14)
    data=struct.pack('<II',0x4c550103,42)+legacy
    data+=struct.pack('<I',zlib.crc32(data))
    old=0x807e000;new=old+4096
    b=Board(path)
    b.u.mem_write(old,bytes(data))
    b.boot()
    addr=b.sym('desk')+4
    assert b.bytes(addr,160)==bytes(legacy) and b.val(addr+160)==0
    assert not b.erase
    b.call('baro_sample',102252,296)
    assert b.call('set_altitude',23)
    assert b.erase==[new] and b.val(new)==0x4c550104 and b.val(new+4)==43
    assert b.bytes(old,len(data))==data
    reloaded=Board(path)
    reloaded.u.mem_write(old,b.bytes(old,8192))
    reloaded.boot()
    assert reloaded.bytes(addr,160)==legacy
    assert abs(reloaded.val(addr+160)-102530)<=4
    print('PASS',path,'V3 to V4 upgrade, inherited settings, first new write and cold boot',flush=True)

class Pen:
    def __init__(self,b):
        self.b=b
        self.cs=True;self.clk=False;self.din=False;self.dout=False;self.down=False
        self.x=self.y=1888;self.n=0;self.commands=[];self.complete=0
        for port in (0x48000818,0x48000c18):
            b.u.hook_add(UC_HOOK_MEM_WRITE,self.write,begin=port,end=port)
        b.u.hook_add(UC_HOOK_MEM_READ,self.read,begin=0x48000c10,end=0x48000c10)
    def read(self,u,access,a,size,v,ctx):
        self.b.val(a,0xdff7 | (0 if self.down else 8) | (8192 if self.dout else 0))
    def write(self,u,access,a,size,v,ctx):
        if a==0x48000c18:
            if v&(1<<28):self.cs=False;self.n=self.cmd=0
            if v&4096:
                if not self.cs:
                    assert self.n==24,self.n
                    self.complete+=1
                self.cs=True
            return
        if v&8:self.din=True
        if v&(8<<16):self.din=False
        if v&(4<<16):self.clk=False
        if not v&4 or self.clk or self.cs:return
        self.clk=True
        if self.n<8:
            self.cmd=(self.cmd<<1)|int(self.din)
            if self.n==7:
                assert self.cmd in (0x90,0xd0)
                self.commands.append(self.cmd)
                self.value=(self.x if self.cmd==0xd0 else self.y)<<3
        else:self.dout=bool(self.value & (1<<(23-self.n)))
        self.n+=1
    def poll(self,elapsed):
        b=self.b;a=b.sym('desk')
        b.val(a,b.val(a)+elapsed)
        b.call('input_poll')
    def tap(self,x,y):
        # Deliberately swapped channels and inverted axis.
        self.x=3700-y*10;self.y=205+x*15;self.down=True
        self.poll(20);self.poll(56)
        self.down=False;self.poll(17);self.poll(17)
        assert self.commands[-20:]==[0xd0,0x90]*10

def test_image(path):
    off=offsets(path)
    b=Board(path);pen=Pen(b);b.boot()
    desk=b.sym('desk')
    ui=desk+off['Desk']['ui']
    def page():return b.bytes(ui,1)[0]
    assert page()==0 and pen.commands==[0x90]
    pen.tap(105,110);assert page()==9
    for i,(x,y) in enumerate([(23,27),(216,27),(216,292),(23,292),(120,160)]):
        pen.tap(x,y)
        if i<4:assert b.val(ui+off['Ui']['cal_index'])==i+1
    assert page()==0 and b.erase==[0x807e000]
    # A cold boot using the newly written flash must skip the wizard.
    mirror=Board(path)
    mirror.u.mem_write(0x807e000,b.bytes(0x807e000,8192))
    pen2=Pen(mirror);mirror.boot();pen2.tap(72,302)
    assert mirror.bytes(ui,1)[0]==1
    assert not mirror.erase
    for r in range(4):
        b.call('go',0);b.call('rotate_to',r);b.call('render')
        x,y=((96,218) if r%2 else (72,298))
        nx,ny=[(x,y),(239-y,x),(239-x,319-y),(y,319-x)][r]
        pen.tap(nx,ny);assert page()==1,(r,page())
        addr=LOCAL+0x4000
        values=[0x1000+i for i in range(15)]
        b.u.mem_write(addr,struct.pack('<15H',*values))
        old=b.bytes(b.top,4)
        b.u.mem_write(b.top,u32(addr)) # 5th argument as specified by AAPCS
        before=b.npixels
        b.call('hw_flush',5,7,5,3)
        b.u.mem_write(b.top,old)
        assert b.npixels==before+15
        for j in range(3):
            for i in range(5):
                x,y=5+i,7+j
                nx,ny=[(x,y),(239-y,x),(239-x,319-y),(y,319-x)][r]
                pixel=struct.unpack_from('<H',b.screen,2*(240*ny+nx))[0]
                assert pixel==values[j*5+i],(r,i,j,pixel)
    print('PASS',path,'XPT2046 commands',pen.complete+pen2.complete,'5-point calibration, cold boot, 4 physical rotations, asymmetric FMC stamp',flush=True)
if __name__=='__main__':
    for path in sys.argv[1:] or ['build/LUMI.elf']:
        test_image(path)
        upgrade(path)
