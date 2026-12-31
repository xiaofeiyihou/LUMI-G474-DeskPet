"""Build, test, and check LUMI. Python 3.9+; all generated assets are committed."""
import argparse, os, shutil, subprocess, sys, struct, hashlib, time
from pathlib import Path
from concurrent.futures import ThreadPoolExecutor
ROOT = Path(__file__).resolve().parents[1]
os.chdir(ROOT)
OUT = Path("build")
OUT.mkdir(exist_ok=True)
FW = Path("Firmware")
FW.mkdir(exist_ok=True)
ARM = os.environ.get("ARM_GCC", "arm-none-eabi-")
HOST = os.environ.get("HOST_CC", "gcc")
if os.name=="nt":
    if not shutil.which(ARM+"gcc") and Path(r"D:\gcc-arm-none-eabi\bin\arm-none-eabi-gcc.exe").is_file():
        ARM = r"D:\gcc-arm-none-eabi\bin\arm-none-eabi-"
    if not shutil.which(HOST):
        for d in (r"D:\QT5.12\Tools\mingw810_64\bin",r"D:\MinGW\bin"):
            if (Path(d)/"gcc.exe").exists():
                os.environ["PATH"] = d+os.pathsep+os.environ["PATH"]
                break

def run(args, capture=False):
    return subprocess.run(list(map(str,args)),check=True,stdout=subprocess.PIPE if capture else None).stdout

def files(folder):
    return sorted(Path(folder).glob("*.c"))

def verify(stem):
    b = stem.with_suffix(".bin").read_bytes()
    image = {}
    base = 0
    ended = False
    for line in stem.with_suffix(".hex").read_text(encoding="ascii").splitlines():
        assert line.startswith(":") and not ended
        raw=bytes.fromhex(line[1:])
        assert sum(raw)%256==0 and len(raw)==raw[0]+5
        addr=int.from_bytes(raw[1:3],"big")
        kind=raw[3];data=raw[4:-1]
        if kind==4: base=int.from_bytes(data,"big")<<16
        elif kind==2: base=int.from_bytes(data,"big")<<4
        elif kind==0:
            for i,c in enumerate(data):
                loc=base+addr+i
                assert 0x08000000<=loc<0x0807e000 and loc not in image
                image[loc]=c
                assert b[loc-0x08000000]==c
        elif kind==1: ended=True
        else: assert kind in (3,5)
    assert ended and len(b)==max(image)-0x08000000+1 and len(b)<504*1024
    sp,reset=struct.unpack_from("<II",b)
    assert 0x20000000<sp<=0x20018000 and sp%8==0
    for num in (1,15,16+39):
        ptr=struct.unpack_from("<I",b,4*num)[0]
        assert ptr&1 and 0x08000000<ptr<0x08000000+len(b)
    print(f"{stem}: {len(b):,} B. SP 0x{sp:08X}, reset 0x{reset:08X}. HEX checksum, vectors, BIN, reserved Flash OK.")
    print("SHA256",hashlib.sha256(b).hexdigest())

def firmware(objects_only=False):
    objdir=OUT/"arm";objdir.mkdir(exist_ok=True)
    common=["-mcpu=cortex-m4","-mthumb","-mfpu=fpv4-sp-d16","-mfloat-abi=hard"]
    flags=common+["-Os","-g2","-ffunction-sections","-fdata-sections","-fno-common","-fstack-usage",
        "-DUSE_HAL_DRIVER","-DSTM32G474xx","-DHSE_VALUE=8000000U","-IApp","-IBoard",
        "-IDrivers/STM32G4xx_HAL_Driver/Inc","-IDrivers/CMSIS/Include",
        "-IDrivers/CMSIS/Device/ST/STM32G4xx/Include","-finput-charset=UTF-8","-fexec-charset=UTF-8"]
    sources=files("App")+files("Board")+files("Drivers/STM32G4xx_HAL_Driver/Src")+[Path("GCC/startup_stm32g474xx.s")]
    def compile_one(p):
        obj=objdir/(p.stem+".o")
        opts=flags+([] if p.suffix==".s" else ["-std=c11","-Wall","-Wextra"])
        if p.parent.name in ("App","Board"): opts+=["-Werror"]
        run([ARM+"gcc",*opts,"-c",p,"-o",obj])
        return obj
    with ThreadPoolExecutor(max_workers=4) as pool:
        obj=list(pool.map(compile_one,sources))
    print(len(obj),"objects built")
    if objects_only:return
    elf=OUT/"LUMI.elf"
    run([ARM+"gcc",*common,"-T","GCC/STM32G474VE.ld","-Wl,--gc-sections,-Map=build/LUMI.map",
         "--specs=nano.specs","--specs=nosys.specs",*obj,"-Wl,--start-group","-lc","-lm","-lnosys","-Wl,--end-group","-o",elf])
    for fmt,ext in (("binary","bin"),("ihex","hex")):
        run([ARM+"objcopy","-O",fmt,elf,FW/("LUMI."+ext)])
    run([ARM+"size",elf])
    verify(FW/"LUMI")

def host(kind):
    base="capture_host" if kind=="sim" else "test_core"
    exe=OUT/(base+(".exe" if os.name=="nt" else ""))
    args=[HOST,"-std=c11","-O2","-Wall","-Wextra","-Werror","-finput-charset=UTF-8","-fexec-charset=UTF-8","-IApp"]
    if os.name=="nt":args+=["-D__USE_MINGW_ANSI_STDIO=1","-static"]
    if kind=="test":
        args+=["Tests/test_core.c"]
        if not Path("App/ui.c").exists():args+=["-DNO_DISPLAY"]
    else:
        args+=["Simulator/simulator.c"]
    args+=files("App")+["-o",exe,"-lm"]
    if kind=="sim" and os.name=="nt":args+=["-mwindows","-lgdi32","-luser32"]
    run(args)
    if kind=="test":run([exe])
    if kind=="sim":
        run([exe,"--frames"])
        if os.name=="nt":
            for attempt in range(12):
                try:
                    shutil.copyfile(exe,Path("Simulator/LUMI_Simulator.exe"))
                    break
                except PermissionError:
                    if attempt==11:
                        alternate=Path("Simulator/LUMI_Simulator_next.exe")
                        shutil.copyfile(exe,alternate)
                        print("Running simulator preserved. Updated simulator:",alternate)
                        break
                    time.sleep(0.25)

def main():
    p=argparse.ArgumentParser()
    p.add_argument("target",choices=["all","firmware","objects","test","sim","verify"],nargs="?",default="firmware")
    target=p.parse_args().target
    if target in ("test","all"):host("test")
    if target in ("firmware","objects","all"):firmware(target=="objects")
    if target in ("sim","all"):host("sim")
    if target=="verify":verify(FW/"LUMI")
if __name__=="__main__":
    try:main()
    except subprocess.CalledProcessError as e:sys.exit(e.returncode)
