#!/usr/bin/env python3
# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      x16modes.py
#       Purpose :   Compare the screen modes with the official emulator, a pixel at a time.
#       Date :      24th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       python3 x16modes.py [mode ...]
#
#       Each mode is set by a BASIC program, typed in, that prints and (in 128) draws. Ours is a
#       screenshot, 960 x 720 of it, and theirs the last frame of its -gif, 640 x 480. Of each 3 of
#       our pixels the middle one is mixed, so only the others are looked at. The official one is in
#       build/x16emu-r49. Pictures of any that differ are left in build/modes.
#
# *******************************************************************************************

import concurrent.futures,os,subprocess,sys
from PIL import Image,ImageSequence

ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)),"..",".."))
OFFICIAL = os.path.join(ROOT,"build","x16emu-r49")
WORK = os.path.join(ROOT,"build","modes")
MODES = list(range(12)) + [ 128 ]
LIMIT = 30                                                                      # Seconds, for one mode
NEAR = 12                                                                       # Colours lose a few bits in ours
ENVIRONMENT = dict(os.environ,SDL_VIDEODRIVER = "dummy",SDL_AUDIODRIVER = "dummy")

def Program(mode):                                                              # Ends turned off, which ends both
    code = [ "NEW","10 SCREEN {0}".format(mode),"20 COLOR 1,{0}:CLS".format(0 if mode == 128 else 6),
             "30 FOR I=0 TO 230:PRINT CHR$(33+(I AND 63));:NEXT:COLOR 7,2:PRINT \"SCREEN {0}\"".format(mode) ]
    if mode == 128:                                                             # (Text has no background, or it hides them.)
        code += [ "31 FOR I=0 TO 15:FRAME I*20,I*10,I*20+18,I*10+60,I","32 RECT I*20,150,I*20+15,180,I*16+5",
                  "33 LINE 0,199,I*20,80,I:NEXT" ]
    return code + [ "40 POKE $9FB5,2:FOR I=0 TO 300:NEXT:POWEROFF","RUN","" ]

def Compare(mode):
    name = os.path.join(WORK,str(mode))
    text = "\n".join(Program(mode))
    with open(name + ".txt","w") as f: f.write(text)
    if os.path.exists(name + ".gif"): os.remove(name + ".gif")
    subprocess.run([ os.path.join(OFFICIAL,"x16emu"),"-rom",os.path.join(OFFICIAL,"rom.bin"),"-pastewarp","-sound","none",
                     "-gif",name + ".gif,wait","-bas",name + ".txt" ],env = ENVIRONMENT,capture_output = True,timeout = LIMIT)
    subprocess.run([ os.path.join(ROOT,"build","x16"),"-speed","0","-frames","20000","-type",text.replace("\n","\\n"),
                     "-screenshot",name + ".ppm" ],env = ENVIRONMENT,capture_output = True,timeout = LIMIT)
    ours = Image.open(name + ".ppm").convert("RGB").crop((160,0,1120,720)).load()
    for frame in ImageSequence.Iterator(Image.open(name + ".gif")): last = frame.convert("RGB")
    theirs,small = last.load(),Image.new("RGB",(640,480))
    pixels,wrong = small.load(),0
    for y in range(480):
        for x in range(640):
            pixels[x,y] = ours[x // 2 * 3 + (x & 1) * 2,y // 2 * 3 + (y & 1) * 2]
            if max(abs(a - b) for a,b in zip(pixels[x,y],theirs[x,y])) > NEAR: wrong += 1
    small.save(name + "-ours.png");last.save(name + "-official.png")
    return wrong,len(set(last.getdata()))

def Main():
    os.makedirs(WORK,exist_ok = True)
    modes,failed = [ int(m) for m in sys.argv[1:] ] or MODES,0
    with concurrent.futures.ThreadPoolExecutor(6) as pool:
        for mode,job in [ (m,pool.submit(Compare,m)) for m in modes ]:
            try:
                wrong,colours = job.result()
            except (subprocess.TimeoutExpired,OSError,UnboundLocalError) as e:
                wrong,colours = str(e)[:80],0
            bad = wrong != 0 or colours < 3                                     # (A blank screen proves nothing.)
            failed += bad
            print("{0:7} mode {1:3} : {2} pixels differ, {3} colours".format("FAILED" if bad else "ok",mode,wrong,colours))
    return 1 if failed else 0

if __name__ == "__main__":
    sys.exit(Main())
