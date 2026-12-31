"""Reproduce the observed ST-12 sample in an emulated ARM image.
Uses no USB, network, or real configuration. Weather fields are a dated fixture.
"""
from arm_board import Board,LOCAL
from gy87_bus import Rig,offsets
import json,sys,struct

# Pressure & field values only. Never store SSIDs, AP keys or user settings.
FRAMES=[
    (1305,2587,765,-256,102253),
    (2059,2573,742,-237,102248),
    (4186,2093,1194,-578,102249),
    (6473,2208,1103,-570,102249),
    (8502,2175,1181,-595,102257),
]
REPORT={'current_units':{'pressure_msl':'hPa'},'current':{
    'time':'2026-12-22T17:00','interval':900,'temperature_2m':-0.6,
    'relative_humidity_2m':44,'weather_code':1,'wind_speed_10m':0.25,
    'is_day':0,'pressure_msl':1025.3}}
def check(file):
    off=offsets(file)
    q=Rig(file,off,part=0x2c)
    b=q.b
    a=b.sym('desk')
    g=q.get
    assert [g('sensor.part'),g('sensor.addr'),g('sensor.id')]==[2,44,128]
    assert [g('baro.addr'),g('baro.id')]==[119,85]
    assert b.bytes(q.addr['sensor.found'],3)==b'\x2c\x68\x77'
    # Preserve raw X/Y/Z, feed through the same I2C burst and status paths.
    # Pressure samples are already factory-compensated, use baro_sample().
    q.bus.mag[9]=0x19
    for ms,x,y,z,pa in FRAMES:
        q.bus.mag[1:7]=struct.pack('<hhh',x,y,z)
        q.tick(22)
        assert g('motion.mag') and g('motion.heading') and g('sensor.state')==5
        assert struct.unpack('<hhh',b.bytes(q.addr['sensor.raw'],6))==(x,y,z)
    b.u.mem_write(q.addr['baro.valid'],b'\0')
    for ms,x,y,z,pa in FRAMES:
        b.val(a,ms);b.call('baro_sample',pa,296)
    assert g('baro.reference_pa','i')==101325
    assert g('baro.altitude_m','i')==-77
    # Inject only simulated modem replies. Route a weather HTTP response
    # through actual ARM USART3 IRQ, AT parser and fragmented +IPD handling.
    b.call('net_init')
    for _ in range(24):
        cmd=b.modem_command()
        b.serial_in(b'OK\r\n')
        if cmd.startswith(b'AT+CIPDINFO'):break
    b.u.mem_write(LOCAL+0x5000,b'Demo-Sky\0')
    b.u.mem_write(LOCAL+0x5100,b'12345678\0')
    assert b.call('net_join',LOCAL+0x5000,LOCAL+0x5100)
    assert b.modem_command().startswith(b'AT+CWJAP')
    b.serial_in(b'WIFI CONNECTED\r\nWIFI GOT IP\r\nOK\r\n')
    assert b.modem_command().startswith(b'AT+CIFSR')
    b.serial_in(b'+CIFSR:STAIP,"192.0.2.5"\r\nOK\r\n')
    assert b.modem_command().startswith(b'AT+CIPSNTPCFG')
    b.serial_in(b'ERROR\r\n')
    assert b.modem_command().startswith(b'AT+CIPSSLCSNI')
    b.serial_in(b'OK\r\n')
    assert b.modem_command().startswith(b'AT+CIPSTART=4,"SSL"')
    b.serial_in(b'4,CONNECT\r\nOK\r\n')
    assert b.modem_command().startswith(b'AT+CIPSEND=4')
    b.serial_in(b'OK\r\n> ')
    raw=b.serial_out()
    assert b'pressure_msl' in raw and b'latitude=39.73&longitude=116.34' in raw
    b.serial_in(b'SEND OK\r\n')
    body=json.dumps(REPORT,separators=(',',':')).encode()
    response=b'HTTP/1.1 200 OK\r\nConnection: close\r\nContent-Length: '+str(len(body)).encode()+b'\r\n\r\n'+body
    for off0 in range(0,len(response),39):
        chunk=response[off0:off0+39]
        b.serial_in(b'+IPD,4,'+str(len(chunk)).encode()+b':'+chunk)
    b.serial_in(b'4,CLOSED\r\n')
    b.call('net_tick')
    b.call('baro_sample',102254,296)
    assert g('baro.reference_pa','i')==102530
    assert g('baro.altitude_m','i')==23
    b.call('go',2);b.call('render')
    b.tap(120,218)
    assert g('ui.page')==14
    assert g('ui.target_m','i')==23
    b.tap(209,206);b.tap(190,293)
    assert g('baro.altitude_m','i')==33
    b.call('cfg_load');b.call('baro_update')
    assert g('baro.altitude_m','i')==33
    b.tap(41,290)
    assert g('baro.altitude_m','i')==23
    b.val(a,b.val(a)+7200001);b.call('baro_sample',102254,296)
    assert g('baro.reference_pa','i')==101325 and g('baro.altitude_m','i')==-77
    print('PASS',file,'2C/68/77, magnetic data, pressure, UART forecast, altitude -77 -> 23 -> 33 -> 23 -> -77 m',flush=True)
if __name__=='__main__':
    for file in sys.argv[1:] or ['build/LUMI.elf']:check(file)
