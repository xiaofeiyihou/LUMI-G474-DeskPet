"""Instruction-level ST-12 bench. Only the ELF and simulated memory are touched.
Run after building. Optional test dependencies: unicorn 2.1.x, pyelftools 0.33.
This is deliberately not an electrical or real-time HIL test.
"""
from pathlib import Path
import sys,struct,os,hashlib
ROOT=Path(__file__).resolve().parents[1]
os.chdir(ROOT)
sys.path.insert(0,str(ROOT/'build/arm_emulator_pkgs'))
from elftools.elf.elffile import ELFFile
from unicorn import *
from unicorn.arm_const import *

FLASH=0x08000000
RAM=0x20000000
RCC=0x40021000
FCTRL=0x40022000
RTC=0x40002800
LCD=0x60000000
DATA=0x60020000
RET=0x0807dc00
LOCAL=0x10000000
def u32(v):return struct.pack('<I',v&0xffffffff)

class Board:
    def __init__(self,path='build/LUMI.elf',ili=False,dual=True):
        self.path=str(path)
        self.ili=ili
        self.dual=dual
        self.lcd_command=0
        self.xy={42:[0,239],43:[0,319]}
        self.screen=bytearray(240*320*2)
        self.npixels=0
        self.usart1=bytearray()
        self.usart3=bytearray()
        self.random=12898
        self.tick=0
        self.cycles=0
        self.mask_flash=False
        self.erase=[]
        self.u=u=Uc(UC_ARCH_ARM,UC_MODE_THUMB|UC_MODE_MCLASS)
        u.ctl_set_cpu_model(UC_CPU_ARM_CORTEX_M4)
        for base,size in [(FLASH,0x80000),(RAM,0x18000),(LOCAL,0x8000),(0x1fff7000,0x1000),
            (0x40000000,0x30000),(0x48000000,0x8000),(0x50060000,0x2000),
            (LCD,0x1000),(DATA,0x1000),(0xa0000000,0x2000),(0xe0000000,0x10000)]:
            u.mem_map(base,size)
        u.mem_write(FLASH,b'\xff'*0x80000)
        with open(path,'rb') as f:
            elf=ELFFile(f)
            for seg in elf.iter_segments():
                if seg['p_type']=='PT_LOAD' and seg['p_filesz']:
                    u.mem_write(seg['p_paddr'],seg.data())
            self.symbols={s.name:s['st_value'] for s in elf.get_section_by_name('.symtab').iter_symbols() if s.name}
        self.sp,self.start=struct.unpack('<II',u.mem_read(FLASH,8))
        self.val(0x1fff75e0,512)
        self.val(RCC,(1<<8)|(1<<10))
        self.val(RCC+0x0c,0x1000)
        self.val(FCTRL+0x20,0x400000 if dual else 0)
        self.val(0x4001381c,0xc0)
        self.val(0x4000481c,0xc0)
        for i in range(6):self.val(0x48000010+i*0x400,0xffff)
        for a,b in [(RCC,RCC+0xac),(0xe0001004,0xe0001004),(DATA,DATA),(RTC+12,RTC+12),
                    (self.sym('uwTick'),self.sym('uwTick')),(0x50060804,0x50060808),
                    (FCTRL+0x10,FCTRL+0x14)]:
            u.hook_add(UC_HOOK_MEM_READ,self.read_hook,begin=a,end=b)
        for addr in [0x40013828,0x40004828,LCD,DATA,FCTRL+0x14]:
            u.hook_add(UC_HOOK_MEM_WRITE,self.write_hook,begin=addr,end=addr)
        u.hook_add(UC_HOOK_MEM_INVALID,self.invalid)
        u.reg_write(UC_ARM_REG_SP,self.sp)
        u.reg_write(UC_ARM_REG_XPSR,0x01000000)
        u.reg_write(UC_ARM_REG_FPEXC,0x40000000)
        u.reg_write(UC_ARM_REG_C1_C0_2,0x00f00000)
    def sym(self,name):return self.symbols[name]
    def pc(self):return self.u.reg_read(UC_ARM_REG_PC)
    def val(self,addr,value=None):
        if value is None:return struct.unpack('<I',self.u.mem_read(addr,4))[0]
        self.u.mem_write(addr,u32(value))
    def invalid(self,u,access,address,size,value,context):
        print('Unexpected address',hex(address),'PC',hex(self.pc()),'mode',access,'size',size)
        return False
    def read_hook(self,u,access,a,size,v,ctx):
        if a==self.sym('uwTick'):
            self.tick+=1;self.val(a,self.tick)
        elif a==0xe0001004:
            self.cycles+=190;self.val(a,self.cycles)
        elif a==RCC:
            v=self.val(a)
            for i,j in [(8,10),(16,17),(24,25)]:
                v=(v&~(1<<j))|(((v>>i)&1)<<j)
            self.val(a,v)
        elif a==RCC+8:
            v=self.val(a);self.val(a,(v&~12)|((v&3)<<2))
        elif a==RCC+0x90 or a==RCC+0x98:self.val(a,self.val(a)|2)
        elif a==RTC+12:self.val(a,self.val(a)|0x70)
        elif a==0x50060804:self.val(a,1)
        elif a==0x50060808:
            self.random=(self.random*1664525+1013904223)&0xffffffff
            self.val(a,self.random)
        elif a==DATA:
            self.val(a,self.read_bytes.pop(0) if self.read_bytes else 0)
        elif a==FCTRL+0x10:self.val(a,0)
        elif a==FCTRL+0x14:self.val(a,self.val(a)&~(0x80010000))
    def write_hook(self,u,access,a,size,v,ctx):
        if a==0x40013828:self.usart1.append(v&255)
        elif a==0x40004828:self.usart3.append(v&255)
        elif a==FCTRL+0x14 and v&0x10000 and v&2:
            page=(v>>3)&255;bank=1 if v&(1<<11) else 0
            page_length=2048 if self.dual else 4096
            base=FLASH+page*page_length+bank*0x40000
            assert base in (0x0807e000,0x0807f000),hex(base)
            self.erase.append(base)
            u.mem_write(base,b'\xff'*page_length)
        elif a==LCD:
            self.lcd_command=v;self.params=[]
            self.read_bytes=([0,0,0x93,0x41] if self.ili and v==0xd3 else
                             ([0,0x85,0x85,0x52] if not self.ili and v==4 else [0,0,0,0]))
            if v==44:self.x=self.xy[42][0];self.y=self.xy[43][0]
        elif a==DATA:
            if self.lcd_command in (42,43):
                self.params.append(v)
                if len(self.params)==4:
                    p=self.params
                    self.xy[self.lcd_command]=[p[0]*256+p[1],p[2]*256+p[3]]
            elif self.lcd_command==44:
                assert 0<=self.x<=self.xy[42][1]<240 and 0<=self.y<=self.xy[43][1]<320
                i=(self.y*240+self.x)*2
                struct.pack_into('<H',self.screen,i,v)
                self.npixels+=1;self.x+=1
                if self.x>self.xy[42][1]:
                    self.x=self.xy[42][0];self.y+=1
    def run(self,begin,end,count=35000000):
        try:self.u.emu_start(begin|1,end&~1,timeout=0,count=count)
        except UcError as exc:
            raise RuntimeError(f'{exc} at 0x{self.pc():08X}, LR 0x{self.u.reg_read(UC_ARM_REG_LR):08x}, UART1 {self.usart1!r}') from exc
        if self.pc()!=(end&~1):
            candidates=sorted(((x,n) for n,x in self.symbols.items() if x<=self.pc() and not n.startswith('$')),reverse=True)[:3]
            raise RuntimeError(f'Stopped at {self.pc():08x} {candidates}, expected {end&~1:08x}, tick {self.tick}, UART1 {self.usart1!r}')
    def boot(self):
        self.run(self.start,self.sym('uart_poll'))
        self.top=self.u.reg_read(UC_ARM_REG_SP)
        assert self.val(self.sym('SystemCoreClock'))==170000000
        assert self.npixels==153600,self.npixels
        assert (b'ILI9341' if self.ili else b'ST7789V') in self.usart1
        assert b'Ready.' in self.usart1
        return self
    def call(self,name,*args):
        u=self.u
        u.reg_write(UC_ARM_REG_SP,self.top)
        for reg,val in zip((UC_ARM_REG_R0,UC_ARM_REG_R1,UC_ARM_REG_R2,UC_ARM_REG_R3),args):u.reg_write(reg,val&0xffffffff)
        u.reg_write(UC_ARM_REG_LR,RET|1)
        self.run(self.sym(name),RET)
        return u.reg_read(UC_ARM_REG_R0)
    def tap(self,x,y):
        self.call('desk_point',1,x,y)
        self.call('desk_point',0,0,0)
        self.call('render')
    def bytes(self,addr,length):return bytes(self.u.mem_read(addr,length))
    def snapshot(self,name):
        Path('build/arm_'+name+'.rgb').write_bytes(self.screen)
        return hashlib.sha256(self.screen).hexdigest()[:12]
    def serial_in(self,data):
        # Raise RXNE once per byte on the simulated USART3. Use the actual IRQ
        # handler, circular buffer and foreground parser from the ARM image.
        for b in data:
            self.val(0x4000481c,0xe0)
            self.val(0x40004824,b)
            self.call('USART3_IRQHandler')
        self.val(0x4000481c,0xc0)
        self.call('uart_poll')
    def serial_out(self):
        for _ in range(2050):
            if not self.val(0x40004800)&0x80:break
            self.call('USART3_IRQHandler')
        assert not self.val(0x40004800)&0x80
        data=bytes(self.usart3);self.usart3.clear()
        return data
    def modem_command(self):
        for _ in range(150):
            self.val(self.sym('desk'),self.val(self.sym('desk'))+20)
            self.call('net_tick')
            data=self.serial_out()
            if data: return data
        raise RuntimeError('Command timeout')

if __name__=='__main__':
    paths=sys.argv[1:] or ['build/LUMI.elf']
    for idx,filename in enumerate(paths):
        board=Board(filename,ili=bool(idx%2),dual=not bool(idx%2)).boot()
        print(filename,board.usart1.decode('ascii'),board.snapshot(f'boot{idx}'),flush=True)
        board.tap(218,306)
        print('Settings',board.snapshot(f'settings{idx}'),flush=True)
        board.tap(65,75)
        assert board.erase==[0x0807e000],board.erase
        board.tap(68,75)
        assert board.erase[-1]==0x0807f000,board.erase
        assert board.npixels>=4*76800
        print('PASS boot, panel ID, 170 MHz configuration, menu taps and both Flash slots; pixels',board.npixels)
