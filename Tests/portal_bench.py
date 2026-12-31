"""Route loopback HTTP through the ARM ELF's simulated ESP UART. No real Wi-Fi.
Use --serve to view in a browser. The test PIN and sensor data are synthetic.
Only binds IPv4 loopback. Stops after 5 minutes without a request.
"""
from arm_board import Board,ROOT
from http.server import HTTPServer,BaseHTTPRequestHandler
import re,sys,gzip,json,time
from urllib.parse import urlencode
from elftools.elf.elffile import ELFFile

class Modem:
    def __init__(self,path='build/LUMI.elf'):
        self.board=b=Board(path).boot()
        self.off={}
        with open(b.path,'rb') as f:
            data=ELFFile(f).get_dwarf_info()
            for cu in data.iter_CUs():
                for die in cu.iter_DIEs():
                    if die.tag!='DW_TAG_typedef' or 'DW_AT_name' not in die.attributes:continue
                    typ=die.attributes['DW_AT_name'].value.decode()
                    if typ not in ['Desk','Network','Ui','Config']:continue
                    self.off[typ]={field.attributes['DW_AT_name'].value.decode():field.attributes['DW_AT_data_member_location'].value
                        for field in die.get_DIE_from_attribute('DW_AT_type').iter_children() if field.tag=='DW_TAG_member'}
                if len(self.off)==4:break
        self.net=b.sym('desk')+self.off['Desk']['net']
        b.call('desk_key',2,1)
        for _ in range(32):
            cmd=b.modem_command()
            assert cmd.startswith(b'AT') and cmd.endswith(b'\r\n')
            if cmd.startswith(b'AT+CIFSR'):b.serial_in(b'+CIFSR:APIP,"192.168.4.1"\r\n')
            b.serial_in(b'\r\nOK\r\n')
            if cmd.startswith(b'AT+CIPSTO='):break
        else:raise RuntimeError('AP setup failed')
        assert b.bytes(self.net+self.off['Network']['ip'],11)==b'192.168.4.1'
        self.pin=b.bytes(self.net+self.off['Network']['pin'],6).decode('ascii')
        assert self.pin.isdigit()
        b.call('render')
        b.snapshot('hotspot')
        self.connection=0
    def request(self,request):
        b=self.board
        link=self.connection%5;self.connection+=1
        b.serial_in(f'\r\n{link},CONNECT\r\n'.encode())
        for i in range(0,len(request),337):
            chunk=request[i:i+337]
            b.serial_in(f'\r\n+IPD,{link},{len(chunk)}:'.encode()+chunk)
        reply=bytearray()
        for _ in range(20):
            cmd=b.modem_command().strip()
            if cmd==f'AT+CIPCLOSE={link}'.encode():
                b.serial_in(f'{link},CLOSED\r\nOK\r\n'.encode())
                break
            match=re.fullmatch(rb'AT\+CIPSEND=(\d),(\d+)',cmd)
            if not match:raise RuntimeError(f'Unexpected modem response {cmd!r}')
            assert int(match[1])==link
            b.serial_in(b'OK\r\n> ')
            raw=b.serial_out()
            assert len(raw)==int(match[2])
            reply+=raw
            b.serial_in(b'\r\nSEND OK\r\n')
        header,body=bytes(reply).split(b'\r\n\r\n',1)
        assert int(re.search(rb'Content-Length: (\d+)',header)[1])==len(body)
        return bytes(reply)
    def post(self,action,**kw):
        entry=urlencode(dict(pin=self.pin,action=action,**kw)).encode()
        ans=self.request(b'POST /api/ HTTP/1.1\r\nHost: 192.168.4.1\r\nX-Lumi: 1\r\n'
            b'Content-Type: application/x-www-form-urlencoded;charset=UTF-8\r\nContent-Length: '+str(len(entry)).encode()+b'\r\n\r\n'+entry)
        assert ans.startswith(b'HTTP/1.1 200 OK'),ans[:200]
        return json.loads(ans.split(b'\r\n\r\n',1)[1])
    def verify(self):
        reply=self.request(b'GET / HTTP/1.1\r\nHost: 192.168.4.1\r\n\r\n')
        assert gzip.decompress(reply.split(b'\r\n\r\n',1)[1])==(ROOT/'Web/index.html').read_bytes()
        self.board.call('baro_sample',102252,296)
        status=self.post('read')
        assert status['name']=='LUMI' and status['qnh']==0 and status['alt']==-77 and status['ref']==101325
        r=self.post('profile',name='MOON',rot=1,theme=1,mount=2,mag=7,decl=-80,mins=15,dim=5,qnh=102530)
        assert r['alt']==23 and r['qnh']==102530 and r['ref']==102530
        assert r['name']=='MOON' and r['rot']==1 and r['theme']==1 and r['decl']==-80
        r=self.post('wifi',ssid='蓝天 + TEST',password='demopass')
        assert r['ssid']=='蓝天 + TEST' and 'password' not in r and 'demopass' not in str(r)
        r=self.post('time',time='2026-12-22T19:59:30')
        assert r['valid']==1 and r['rtc']==1 and r['time']=='2026-12-22T19:59:30',r
        self.board.call('cfg_load')
        restored=self.post('read')
        assert restored['name']=='MOON' and restored['qnh']==102530
        r=self.post('profile',name='MOON',rot=1,theme=1,mount=2,mag=7,decl=-80,mins=15,dim=5,qnh=0)
        assert r['ref']==101325 and r['qnh']==0
        assert self.post('forget')['ssid']==''
        print('PASS ARM USART3 IRQ -> +IPD -> portal -> CIPSEND. Embedded page identical, settings saved, RTC set and SSID cleared.')
        print('Flash erase requests:',*[hex(addr) for addr in self.board.erase])

class Handler(BaseHTTPRequestHandler):
    def dispatch(self):
        if self.path not in ('/','/api/') or self.headers.get('Host')!='127.0.0.1:'+str(self.server.server_port):
            self.send_error(404);return
        n=int(self.headers.get('Content-Length','0'))
        if n<0 or n>1300:self.send_error(413);return
        req=self.requestline.encode('ascii')+b'\r\nHost: 192.168.4.1\r\n'
        for key,val in self.headers.items():
            if key.lower()!='host':req+=f'{key}: {val}\r\n'.encode('latin1')
        req+=b'\r\n'+self.rfile.read(n)
        if len(req)>2048:self.send_error(413);return
        ans=self.server.bench.request(req)
        self.wfile.write(ans)
        self.close_connection=True
        self.server.last=time.monotonic()
        print(self.command,self.path,ans.split(b'\r\n')[0].decode(),len(req),'->',len(ans),flush=True)
    def do_GET(self):self.dispatch()
    def do_POST(self):self.dispatch()

def serve():
    with HTTPServer(('127.0.0.1',0),Handler) as server:
        server.bench=Modem()
        server.last=time.monotonic()
        server.timeout=1
        print('Local ARM fixture',f'http://127.0.0.1:{server.server_port}/','DEMO PIN',server.bench.pin,flush=True)
        flag=ROOT/'build'/('stop-'+str(server.server_port))
        while time.monotonic()-server.last<300 and not flag.exists():
            server.handle_request()
        print('Local ARM fixture stopped',flush=True)
if __name__=='__main__':
    if '--serve' in sys.argv:serve()
    else:
        for path in sys.argv[1:] or ['build/LUMI.elf']:Modem(path).verify()
