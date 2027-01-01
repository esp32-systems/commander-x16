#!/usr/bin/env python3
# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      x16dos.py
#       Purpose :   Run the ROM's own tests of its DOS, on the shared directory and an SD card.
#       Date :      24th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       python3 x16dos.py [-b|-r] [dos|dos_lfn] [shared|card]           all of them, if none is given
#
#       The tests are the ROM source's test/dos.bas and dos_lfn.bas (build/ref-x16-rom : sources.md
#       says where it is from). Typing them in and saving them here makes programs of them. They stop
#       if anything is wrong. dos_lfn.bas deletes everything on the disk, so each has a new, empty one.
#       What they skip needs a second partition, or is known to be wrong in the DOS itself.
#
#       With -b they are run on the board, and with -r one already running on the PC, both by
#       control.py : in /x16-dostest and /x16-dostest.img on the storage, which are removed.
#
# *******************************************************************************************

import concurrent.futures,os,subprocess,sys,tempfile,time
import control,sdimage

ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)),"..",".."))
OURS = os.path.join(ROOT,"build","x16")
SOURCES = os.path.join(ROOT,"build","ref-x16-rom","test")
TESTS = { "dos":50,"dos_lfn":1 }                                                # How many OKs, SKIPPEDs or KNOWN BADs
FRAMES = 40000                                                                  # Enough for either
VARTAB = 0x03E1
LIMIT = 100
ENVIRONMENT = dict(os.environ,SDL_VIDEODRIVER = "dummy",SDL_AUDIODRIVER = "dummy")
SEEK = b"".join(n.to_bytes(4,"big") for n in range(0,0x500000,4))               # SEEKFILE, which it wants for test 48

def RunOurs(storage,*options):
    r = subprocess.run([ OURS,"-storage",storage,"-speed","0" ] + list(options),env = ENVIRONMENT,capture_output = True,text = True,timeout = LIMIT)
    if r.returncode != 0: raise SystemExit(r.stdout + r.stderr)

def MakeProgram(name,directory):
    lines = open(os.path.join(SOURCES,name + ".bas"),encoding = "latin-1").read().split("\n")
    text = "\\n".join(l for l in lines if l[:1].isdigit() or l.startswith("REM"))
    file = name.upper().replace("_","-") + ".PRG"
    RunOurs(directory,"-type",text + "\\nSAVE\"" + file + "\"\\nPOWEROFF\\n")
    return os.path.join(directory,file)

def Lines(file):                                                                # The screen, from a -dump
    v = open(file,"rb").read()[0x10000 + 0x1B000:]
    code = lambda c: chr(c + 64) if c < 27 else chr(c) if 32 <= c < 64 else "."
    return [ "".join(code(c & 127) for c in v[y*256:y*256+160:2]).rstrip() for y in range(60) ]

def Prepare(name,kind,directory,seek = True):
    """A disk for a test : its directory, or an image."""
    if kind == "shared":
        path = os.path.join(directory,name)
        os.mkdir(path)
        if name == "dos": open(os.path.join(path,"SEEKFILE"),"wb").write(SEEK)
    else:
        path = os.path.join(directory,name + ".img")
        sdimage.create(path,64)
        if name == "dos" and seek: sdimage.Volume(path,True).put("SEEKFILE",SEEK)
    return path

def OnPC(name,kind,program,directory):
    path,dump = Prepare(name,kind,directory),os.path.join(directory,name + kind + ".bin")
    options = [ "-shared",name ] if kind == "shared" else [ "-sdcard",name + ".img" ]
    RunOurs(directory,*options,"-prg",program,"-run","-frames",str(FRAMES),"-dump",dump)
    if kind == "card": Check(path)
    return Lines(dump)

def Check(path):
    """The image is still a good one, if there is something to say so."""
    part = path + ".part"
    with open(path,"rb") as f,open(part,"wb") as g:
        f.seek(1024 * 1024);g.write(f.read())
    try:
        r = subprocess.run([ "/usr/sbin/fsck.fat","-n",part ],capture_output = True,text = True)
    except FileNotFoundError:
        return
    if r.returncode != 0: raise SystemExit("The card is damaged :\n" + r.stdout)

def ByControl(link,name,kind,program,directory):
    storage = control.Storage(link)
    if kind == "shared":
        control.SetDisk(link,"shared","/x16-dostest")
    else:
        storage.WriteImage("/x16-dostest.img",Prepare(name,kind,directory,False))        # (SEEKFILE takes too long to send)
        control.SetDisk(link,"card","/x16-dostest.img")
    end = time.time() + 30
    while "READY." not in control.ScreenLines(link) and time.time() < end: time.sleep(0.2)
    data = open(program,"rb").read()
    control.WriteMemory(link,0x0801,data[2:])
    control.WriteMemory(link,VARTAB,(0x0801 + len(data) - 2).to_bytes(2,"little"))
    control.TypeText(link,"RUN\\n")                                             # (At real speed, or keys repeat)
    link.Command("SPEED","0")
    end = time.time() + LIMIT * 3
    while time.time() < end:
        time.sleep(1)
        lines = [ l for l in control.ScreenLines(link) if l ]
        if lines and lines[-1] == "READY." and lines[-2] != "RUN" and not lines[-2].startswith("...."): break
    link.Command("SPEED","1")
    control.SetDisk(link,"shared","/software/commander-x16")
    storage.Delete("/x16-dostest.img" if kind == "card" else "/x16-dostest")
    return lines

def VideoLoad(kind,directory):
    """Loading into video RAM, from BASIC : the KERNAL has all of it go to VERA's one address."""
    data = bytes((i * 7 + (i >> 8)) & 255 for i in range(3000))
    path = Prepare("vload",kind,directory)
    if kind == "shared": open(os.path.join(path,"PICTURE.BIN"),"wb").write(b"\0\0" + data)
    else: sdimage.Volume(path,True).put("PICTURE.BIN",b"\0\0" + data)
    dump = os.path.join(directory,"vload" + kind + ".bin")
    RunOurs(directory,*([ "-shared","vload" ] if kind == "shared" else [ "-sdcard","vload.img" ]),
            "-type","VLOAD\"PICTURE.BIN\",8,0,$4000\\n","-frames","600","-dump",dump)
    ok = open(dump,"rb").read()[0x10000 + 0x4000:][:len(data)] == data
    print("{0:<7} loading into video RAM from {1}".format("ok" if ok else "FAILED","the shared directory" if kind == "shared" else "an SD card"))
    return ok

def Report(name,kind,lines):
    good = sum(l.endswith(("OK","SKIPPED","KNOWN BAD")) for l in lines)
    stopped = any(l.startswith(("BREAK","?")) for l in lines)
    ok = good >= TESTS[name] and not stopped
    print("{0:<7} {1} on {2}".format("ok" if ok else "FAILED",name,"the shared directory" if kind == "shared" else "an SD card"))
    if not ok: print("\n".join("        " + l for l in lines if l))
    return ok

def Main():
    port = { "-b":"/dev/ttyACM0","-r":"tcp:localhost:6565" }.get(sys.argv[1] if len(sys.argv) > 1 else "")
    wanted = [ a for a in sys.argv[1:] if a[0] != "-" ]
    jobs = [ (n,k) for n in TESTS for k in ("shared","card") if all(w in (n,k) for w in wanted) ]
    with tempfile.TemporaryDirectory() as directory,concurrent.futures.ThreadPoolExecutor(4) as pool:
        programs = dict(zip(TESTS,pool.map(lambda n: MakeProgram(n,directory),TESTS)))
        if port:
            link = control.Link(port)
            results = [ ByControl(link,n,k,programs[n],directory) for n,k in jobs ]
            link.Close()
        else:
            results = list(pool.map(lambda j: OnPC(j[0],j[1],programs[j[0]],directory),jobs))
        bad = [ j for j,lines in zip(jobs,results) if not Report(j[0],j[1],lines) ]
        if not port and not wanted:
            for kind in ("shared","card"):
                jobs.append(("vload",kind))
                if not VideoLoad(kind,directory): bad.append(kind)
    print("{0} of {1} passed".format(len(jobs) - len(bad),len(jobs)))
    return 1 if bad else 0

if __name__ == "__main__":
    sys.exit(Main())
