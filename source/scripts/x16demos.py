# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      x16demos.py
#       Purpose :   Run demos here and in the official emulator, and compare the pictures.
#       Date :      24th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       python3 x16demos.py [-s <seconds>] [-f <frames>,...] <program.prg or .bas> ...
#
#       The official one records all it shows (-gif), and ours saves its display after each of the
#       numbers of frames. A demo that moves isn't at the same place in both, so each of ours is
#       compared with all of theirs, and the nearest counts : how many pixels in a hundred differ.
#       Pictures of both go in build/demos/compare. Those that use random numbers can't be the same,
#       so are looked at.
#
# *******************************************************************************************

import struct,concurrent.futures,os,shutil,subprocess,sys,time
import numpy
from PIL import Image

ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)),"..",".."))
OFFICIAL = os.path.join(ROOT,"build","x16emu-r49")
WORK = os.path.join(ROOT,"build","demos","compare")
START = "LOAD\"DEMO.PRG\"\nRUN\n"
NEAR = 12                                                                       # Colours lose a few bits in ours
ENVIRONMENT = dict(os.environ,SDL_VIDEODRIVER = "dummy",SDL_AUDIODRIVER = "dummy")

#
#       (Its sound is left on, to nowhere : without it the PCM buffer never empties, and some wait for that.)
#
def Theirs(name,options,seconds):
    if os.path.exists(name + ".gif"): os.remove(name + ".gif")
    try:
        subprocess.run([ os.path.join(OFFICIAL,"x16emu"),"-rom",os.path.join(OFFICIAL,"rom.bin"),"-ram","2048","-warp",
                         "-gif",name + ".gif" ] + options,env = ENVIRONMENT,capture_output = True,timeout = seconds,cwd = WORK)
    except subprocess.TimeoutExpired:
        pass

def Ours(name,options,frames):
    picture = "{0}-{1}.ppm".format(name,frames)
    subprocess.run([ os.path.join(ROOT,"build","x16"),"-ram","2048","-speed","0","-frames",str(frames),"-screenshot",picture ] + options,
                   env = ENVIRONMENT,capture_output = True,timeout = 60,cwd = WORK)
    a = numpy.asarray(Image.open(picture).convert("RGB"),dtype = numpy.int16)[:,160:1120]
    os.remove(picture)
    across,down = [ numpy.arange(n) // 2 * 3 + (numpy.arange(n) & 1) * 2 for n in (640,480) ] # The middle of each 3 is mixed.
    return a[down][:,across]

#
#       Both load the same file, from a directory of its own, so they show the same. The official one makes it from
#       a listing : it is typed, and saved.
#
def Prepare(program,where):
    shutil.rmtree(where,ignore_errors = True);os.makedirs(where)                # (Ours, in build)
    beside = os.path.dirname(program)
    for f in os.listdir(beside):                                                # What it may load, and directories of it
        path = os.path.join(beside,f)
        if os.path.isdir(path) and sum(len(files) for _,_,files in os.walk(path)) < 100: shutil.copytree(path,os.path.join(where,f))
        elif os.path.isdir(path): shutil.copytree(path,os.path.join(where,f),copy_function = os.link)
        elif f.upper() == "AUTOBOOT.X16": continue                              # (It would start by itself, in the middle of the typing)
        elif os.path.getsize(path) < 4000000: shutil.copy(path,os.path.join(where,f.upper()))
        else: os.link(path,os.path.join(where,f.upper()))                       # Films, and so on
    made = os.path.join(where,"DEMO.PRG")
    if not program.lower().endswith(".bas"):
        shutil.copy(program,made)
        return
    with open(program,encoding = "utf8",errors = "ignore") as f: lines = [ l.strip() for l in f if l.strip() ]
    lines = [ l for l in lines if l[0].isdigit() ]
    with open(os.path.join(where,"LISTING.TXT"),"w") as f: f.write("\n".join(lines) + "\nSAVE\"DEMO.PRG\"\n")
    run = subprocess.Popen([ os.path.join(OFFICIAL,"x16emu"),"-rom",os.path.join(OFFICIAL,"rom.bin"),"-sound","none","-warp","-fsroot",where,
                             "-startin",where,"-bas",os.path.join(where,"LISTING.TXT") ],env = ENVIRONMENT,cwd = where,
                           stdout = subprocess.DEVNULL,stderr = subprocess.DEVNULL)
    end = time.time() + 25
    while time.time() < end and not (os.path.exists(made) and os.path.getsize(made) > 0): time.sleep(0.2)
    time.sleep(0.5);run.kill();run.wait()
    if not os.path.exists(made): raise OSError("it wasn't saved")

def Compare(program,seconds,frames):
    name = os.path.join(WORK,os.path.splitext(os.path.basename(program))[0].replace(" ","_"))
    Prepare(os.path.abspath(program),name)
    with open(name + ".txt","w") as f: f.write(START)
    Theirs(name,[ "-fsroot",name,"-startin",name,"-bas",name + ".txt" ],seconds)
    ours = [ "-storage",name,"-type",START.replace("\n","\\n") ]
    pictures = [ Ours(name,ours,f) for f in frames ]
    best = [ (101,None) ] * len(pictures)
    count = 0
    with Image.open(name + ".gif") as gif:
        while True:
            try:
                gif.seek(count)
                b = numpy.asarray(gif.convert("RGB"),dtype = numpy.int16)
            except (EOFError,OSError,ValueError,SyntaxError,IndexError,struct.error):                   # (It was stopped in the middle of one.)
                break
            count += 1
            for i,a in enumerate(pictures):
                if best[i][0] == 0: continue
                wrong = 100 * (numpy.abs(a[::3] - b[::3]).max(axis = 2) > NEAR).mean() # (A third of the lines)
                if wrong < best[i][0]: best[i] = (wrong,b)
    os.remove(name + ".gif")
    if count == 0: return "nothing was recorded"
    both = Image.new("RGB",(1280,480 * len(pictures)))
    for i,a in enumerate(pictures):
        both.paste(Image.fromarray(a.astype(numpy.uint8)),(0,480 * i))
        both.paste(Image.fromarray(best[i][1].astype(numpy.uint8)),(640,480 * i))
    both.save(name + ".png")
    blank = [ (a == a[0,0]).all() for a in pictures ]                           # The same as anything with nothing on it
    return ", ".join("{0:.2f}%{1}".format(w," BLANK" if e else "") for (w,_),e in zip(best,blank)) + " ({0} frames)".format(count)

def Main():
    arguments,seconds,frames = sys.argv[1:],20,[ 400,700 ]
    while arguments and arguments[0] in ("-s","-f"):
        if arguments[0] == "-s": seconds = float(arguments[1])
        else: frames = [ int(f) for f in arguments[1].split(",") ]
        arguments = arguments[2:]
    if not arguments:
        print("usage : x16demos.py [-s <seconds>] [-f <frames>,...] <program> ...")
        return 2
    os.makedirs(WORK,exist_ok = True)
    with concurrent.futures.ThreadPoolExecutor(8) as pool:
        for program,job in [ (p,pool.submit(Compare,p,seconds,frames)) for p in arguments ]:
            try: result = job.result()
            except (OSError,subprocess.TimeoutExpired) as e: result = str(e)
            print("{0:<24} {1}".format(os.path.basename(program),result),flush = True)
    return 0

if __name__ == "__main__":
    sys.exit(Main())
