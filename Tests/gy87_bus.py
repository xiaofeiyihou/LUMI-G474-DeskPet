"""Drive PB6/PB7 at the GPIO boundary of the compiled Cortex-M4 firmware.
The test emulates addressed I2C devices and their byte order, not analog timing.
Requires the optional packages described in Docs/TESTS.md.
"""
import sys,struct
from arm_board import Board,UC_HOOK_MEM_READ,UC_HOOK_MEM_WRITE,ELFFile
IDR=0x48000410
BSRR=0x48000418

def offsets(path):
    result={}
    with open(path,'rb') as f:
        for cu in ELFFile(f).get_dwarf_info().iter_CUs():
            for t in cu.iter_DIEs():
                if t.tag!='DW_TAG_typedef' or 'DW_AT_name' not in t.attributes:continue
                name=t.attributes['DW_AT_name'].value.decode()
                if name not in ('Desk','SensorInfo','Motion','Barometer','Ui'):continue
                result[name]={f.attributes['DW_AT_name'].value.decode():f.attributes['DW_AT_data_member_location'].value
                    for f in t.get_DIE_from_attribute('DW_AT_type').iter_children() if f.tag=='DW_TAG_member'}
            if len(result)==5:break
    return result

class Bus:
    def __init__(self,b,part=0x0d,ident=0xff,aux=False,mpu=0x68,baro=0x77):
        self.b=b;self.part=part;self.aux=aux;self.mpu=mpu;self.baro=baro
        self.devices={};self.pointers={};self.writes=[];self.seen=set()
        self.scl=self.sda=self.released=True
        self.stuck=False;self.active=False;self.ptr=0;self.stage='idle'
        self.fail_bypass=False;self.nack_ctrl=False
        self.ad=0
        if mpu:
            self.imu=m=self.devices[mpu]=bytearray(256)
            m[0x75]=0x68;m[0x6b]=0x40
            m[0x3b:0x49]=struct.pack('>hhhhhhh',0,0,8192,0,0,0,0)
        if part:
            self.mag=g=self.devices[part]=bytearray(256)
            if part==0x2c:
                g[0]=0x80;g[1:7]=struct.pack('<hhh',-1500,0,-875);g[9]=1
            elif part==0x1e:
                g[0x0a:0x0d]=b'H43';g[3:9]=struct.pack('>hhh',-436,-254,0);g[9]=1
            else:
                g[13]=ident;g[:6]=struct.pack('<hhh',-1200,0,-700);g[6]=1
        if baro:
            self.bmp=p=self.devices[baro]=bytearray(256)
            if baro==0x77:
                p[0xd0]=0x55
                p[0xaa:0xc0]=struct.pack('>hhhHHHhhhhh',408,-72,-14383,32741,32757,23153,6190,4,-32768,-8711,2868)
            else:
                p[0xd0]=0x58
                p[0x88:0xa0]=struct.pack('<HhhHhhhhhhhh',27504,26435,-1000,36477,-10685,3024,2855,140,-7,15500,-14600,6000)
                p[0xf7:0xfd]=(415148<<4).to_bytes(3,'big')+(519888<<4).to_bytes(3,'big')
        b.u.hook_add(UC_HOOK_MEM_WRITE,self.drive,begin=BSRR,end=BSRR)
        b.u.hook_add(UC_HOOK_MEM_READ,self.read_lines,begin=IDR,end=IDR)
    def read_lines(self,u,access,address,size,val,ctx):
        self.b.val(IDR,0xff3f|(64 if self.scl else 0)|(128 if self.sda and self.released and not self.stuck else 0))
    def available(self,a):
        if not a or a not in self.devices:return False
        if a!=self.part or not self.mpu:return True
        return not self.aux and bool(self.imu[0x37]&2) and not (self.imu[0x6a]&0x20)
    def save(self,a,r,v):
        self.writes.append((a,r,v));self.devices[a][r]=v
        if a==self.mpu:
            m=self.imu
            if r==0x37 and self.fail_bypass:m[0x37]=0
            if r==0x34 and v&0x80 and m[0x6a]&0x20:
                ad=m[0x31]&127;reg=m[0x32]
                assert not m[0x37]&2
                m[0x34]=0;m[0x36]=0x40
                if ad!=self.part or not self.part or not self.aux:m[0x36]|=0x10
                elif m[0x31]&0x80:m[0x35]=self.mag[reg]
                else:self.save(ad,reg,m[0x33])
            if r==0x27 and v&0x80:
                assert (m[0x25]&0x7f)==self.part
                n=v&15;begin=m[0x26]
                m[0x49:0x49+n]=self.mag[begin:begin+n]
        if a==self.baro and a==0x77 and r==0xf4:
            assert v in (0x2e,0xf4)
            if v==0x2e:self.bmp[0xf6:0xf8]=(27898).to_bytes(2,'big')
            else:self.bmp[0xf6:0xf9]=(23843<<8).to_bytes(3,'big')
        if a==self.part and self.nack_ctrl and r==9:self.mag[r]=0
    def receive(self,v):
        if self.stage=='address':
            self.ad=v>>1
            if not self.available(self.ad):return False,'idle'
            self.seen.add(self.ad)
            if v&1:return True,'read'
            return True,'reg'
        if self.stage=='reg':
            self.pointers[self.ad]=v
            return True,'write'
        if self.stage=='write':
            ptr=self.pointers[self.ad]
            self.save(self.ad,ptr,v);self.pointers[self.ad]=(ptr+1)&255
            return True,'write'
        raise AssertionError(self.stage)
    def drive(self,u,access,address,size,val,ctx):
        old_clk,old_dat=self.scl,self.sda
        if val&64:self.scl=True
        if val&128:self.sda=True
        if val&(64<<16):self.scl=False
        if val&(128<<16):self.sda=False
        if self.scl and old_clk and old_dat!=self.sda and self.released:
            self.active=not self.sda
            self.stage='address' if self.active else 'idle'
            self.count=self.value=0
            return
        if not self.active or self.scl==old_clk:return
        if self.scl:
            if self.stage in ('address','reg','write'):
                self.value=(self.value<<1)|int(self.sda)
                self.count+=1
            elif self.stage=='read':self.count+=1
            elif self.stage=='master_ack':self.next='idle' if self.sda else 'read'
            return
        if self.stage=='ack':
            self.released=True;self.stage=self.next;self.count=self.value=0
        elif self.stage in ('address','reg','write') and self.count==8:
            ack,self.next=self.receive(self.value)
            self.released=not ack;self.stage='ack'
        elif self.stage=='master_ack':
            self.stage=self.next;self.count=0
        elif self.stage=='read' and self.count==8:
            self.pointers[self.ad]=(self.pointers[self.ad]+1)&255
            self.released=True;self.stage='master_ack'
        if self.stage=='read':
            p=self.pointers[self.ad]
            self.released=bool(self.devices[self.ad][p]&(0x80>>self.count))

class Rig:
    def __init__(self,path,off,**kw):
        b=self.b=Board(path);self.bus=Bus(b,**kw)
        b.boot()
        self.addr={}
        for name,typ in (('sensor','SensorInfo'),('motion','Motion'),('baro','Barometer'),('ui','Ui')):
            base=b.sym('desk')+off['Desk'][name]
            for key,pos in off[typ].items():self.addr[name+'.'+key]=base+pos
    def get(self,k,fmt='B'):
        return struct.unpack('<'+fmt,self.b.bytes(self.addr[k],struct.calcsize('<'+fmt)))[0]
    def tick(self,step=35,n=1):
        b=self.b
        for _ in range(n):
            b.val(b.sym('desk'),b.val(b.sym('desk'))+step)
            b.call('gy87_poll');b.call('motion_tick')
    def rescan(self):
        self.b.u.mem_write(self.addr['sensor.rescan'],b'\1')
        self.tick()
    def verify(self,p,expected,aux=False):
        self.tick(n=4)
        g=self.get
        assert g('sensor.part')==expected and g('sensor.addr')==p,self.b.usart1
        assert g('sensor.via_aux')==int(aux)
        assert g('motion.imu')==bool(self.bus.mpu)
        assert g('motion.mag') and g('motion.heading') and g('sensor.state')==5,(p,self.b.usart1)
        assert abs(g('motion.azimuth','f')-90)<0.1,g('motion.azimuth','f')
        assert g('sensor.samples','I')>0
        if self.bus.baro:
            assert g('baro.valid'),self.b.usart1
            pa=g('baro.pa','i')
            assert abs(pa-(69964 if self.bus.baro==0x77 else 100653))<=5,pa
            assert g('baro.temp10','i')==(150 if self.bus.baro==0x77 else 251)
        print('PASS',hex(p),'AUX' if aux else 'I2C','type',expected,'bearing',g('motion.azimuth','f'),'Pa',g('baro.pa','i'),'m',g('baro.altitude_m','i'),flush=True)

def run(path):
    off=offsets(path)
    r=Rig(path,off);r.verify(13,1)
    b=r.b;g=r.get
    print(b.usart1.decode('ascii'))
    assert b.val(0x48000404)&0xc0==0xc0
    assert (0x68,0x37,2) in r.bus.writes and (0x0d,9,0x15) in r.bus.writes
    assert 13 in r.bus.seen
    r.bus.mag[6]=3;r.tick()
    assert g('sensor.state')==6 and not g('motion.mag') and not g('motion.heading')
    r.bus.mag[6]=1;r.tick()
    assert g('motion.mag') and g('motion.heading')
    r.bus.mag[:6]=bytes(6);r.tick()
    assert g('sensor.state')==7 and not g('motion.mag')
    r.bus.mag[:6]=struct.pack('<hhh',-1200,0,-700);r.tick()
    r.bus.imu[0x37]=0;r.tick(n=4)
    assert not g('motion.mag') and g('motion.imu')
    r.tick(800);r.tick();assert g('motion.mag') and r.bus.imu[0x37]==2
    r.bus.stuck=True;r.rescan();assert g('sensor.state')==8 and not g('motion.mag')
    r.bus.stuck=False;r.rescan();r.tick();assert g('motion.mag')
    print('PASS overflow, blank frames, lost bypass, stuck SDA, full recovery',flush=True)
    for kw,p,kind in [
        (dict(part=0x0c,mpu=0x69),12,1),(dict(part=0x2c,baro=0x76),44,2),
        (dict(part=0x1e),30,3),(dict(ident=0),13,4),(dict(mpu=0,baro=0),13,1),
        (dict(aux=True),13,1),(dict(part=0x2c,aux=True),44,2)]:
        q=Rig(path,off,**kw);q.verify(p,kind,kw.get('aux',False))
    q=Rig(path,off,part=0);q.tick(n=4)
    assert q.get('sensor.state')==1 and not q.get('motion.mag') and q.get('motion.imu') and q.get('baro.valid')
    q=Rig(path,off,ident=0x33);q.tick(n=4)
    assert q.get('sensor.state')==2 and not any(a==13 for a,r,v in q.bus.writes)
    q=Rig(path,off);q.bus.nack_ctrl=True;q.rescan();q.tick()
    assert q.get('sensor.state')==3 and not q.get('motion.mag')
    print('PASS no magnetometer, unknown ID (no writes), control register readback failure',flush=True)
if __name__=='__main__':
    for path in sys.argv[1:] or ['build/LUMI.elf']:run(path)
