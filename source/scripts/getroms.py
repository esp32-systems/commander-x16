# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      getroms.py
#       Purpose :   Gets the X16's ROM from its own project, if it is the right one.
#       Date :      25th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       python3 getroms.py [directory]
#
#       The directory is build/roms/commander-x16 if not given, where the PC's emulator looks as well as in
#       /systems/roms/commander-x16 on its storage. "control.py roms" sends them from there to the SD card. Nothing is
#       written unless all are right. See documents/roms.md.
#
import hashlib,io,os,sys,urllib.request,zipfile

TARGET = os.path.join(os.path.dirname(os.path.abspath(__file__)),"../../build/roms/commander-x16")
SOURCE = "https://github.com/X16Community/x16-rom/releases/download/r49/Release.R49.ROM.Image.zip"
ROMS = { "rom.bin":"b81654cc8c87ed96e3ffc7c8e7c312c9f3b7b870c7bb34de61e61eac931b819a" }  # SHA-256

def Get():
    with urllib.request.urlopen(SOURCE,timeout = 60) as f: pack = zipfile.ZipFile(io.BytesIO(f.read()))
    return { os.path.basename(n):pack.read(n) for n in pack.namelist() if os.path.basename(n) in ROMS }

def Main(target):
    files = Get()
    for name,sha in ROMS.items():
        if hashlib.sha256(files.get(name,b"")).hexdigest() != sha: sys.exit("{0} isn't the right ROM".format(name))
    os.makedirs(target,exist_ok = True)
    for name in ROMS:
        with open(os.path.join(target,name),"wb") as f: f.write(files[name])
    print("{0} ROMs, in {1}".format(len(ROMS),target))

if __name__ == "__main__": Main(sys.argv[1] if len(sys.argv) > 1 else TARGET)
