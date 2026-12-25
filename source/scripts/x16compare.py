#!/usr/bin/env python3
# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      x16compare.py
#       Purpose :   Run a test program here, and in the official emulator, and compare them.
#       Date :      24th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       python3 x16compare.py [-b|-r] <program.asm> [test ...]
#
#       The program is assembled by 64tass. It has numbered tests, described by lines that start
#       ";= <number> <name> : ..." ; which one to run is in $30, and it ends with RTS. Test n's
#       results are the 32 bytes at $5000 + n * 32 (and those of any numbers after it that only
#       have a "-" as the name). A line ";! <number> <offset> : why" is a byte known to differ.
#       A line ";# <number> : <bytes>" is what the results should be, for what the official
#       emulator can't do without its display : it isn't asked. (";~ <number>" needs 512K of RAM.)
#
#       With -b ours is the one on the board, and with -r one already running on the PC, both by
#       control.py : it is reset, stopped, and given each test as if by -test.
#
#       Both are run for each test, several at once. The official emulator is run in its
#       -testbench mode, with no window : build/x16emu-r49 (sources.md says where it is from).
#
# *******************************************************************************************

import concurrent.futures,os,re,subprocess,sys,tempfile
import control

ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)),"..",".."))
OFFICIAL = os.path.join(ROOT,"build","x16emu-r49")
OURS = os.path.join(ROOT,"build","x16")
RESULTS = 0x5000
SIZE = 32
BOARD_FRAMES = 150                                                              # Enough for any of them
LIMIT = 10                                                                      # Seconds, for one test
CPU = []                                                                        # Or -c816
ENVIRONMENT = dict(os.environ,SDL_VIDEODRIVER = "dummy",SDL_AUDIODRIVER = "dummy")

def RunOfficial(program,number,size):
    address = program[0] | (program[1] << 8)
    lines = [ "STM {0:04X} {1:02X}".format(address + i,b) for i,b in enumerate(program[2:]) ]
    lines += [ "STM 0030 {0:02X}".format(number),"RUN {0:04X}".format(address) ]
    lines += [ "RQM {0:04X}".format(RESULTS + number * SIZE + i) for i in range(size) ]
    r = subprocess.run([ os.path.join(OFFICIAL,"x16emu"),"-rom",os.path.join(OFFICIAL,"rom.bin"),"-testbench","-zeroram",
                         "-sound","none","-via2" ] + CPU,input = "\n".join(lines) + "\n",capture_output = True,text = True,
                         timeout = LIMIT,env = ENVIRONMENT)
    values = re.findall(r"^([0-9a-fA-F]{1,2})$",r.stdout,re.M)
    return bytes(int(v,16) for v in values)

def RunOurs(name,number,size,directory):
    dump = os.path.join(directory,"dump{0}.bin".format(number))
    subprocess.run([ OURS,"-ram","512","-speed","0","-frames","2000","-test",name,"-testnumber",str(number),"-dump",dump ] + CPU,
                   capture_output = True,timeout = LIMIT,env = ENVIRONMENT,cwd = directory)
    with open(dump,"rb") as f:
        return f.read()[RESULTS + number * SIZE:][:size]

#
#       One that is running, by control.py.
#
def RunByControl(link,program,number,size):
    address = program[0] | (program[1] << 8)
    link.Command("RESET","1")
    link.Command("PAUSE")
    control.WriteMemory(link,address,program[2:])
    control.WriteMemory(link,0x01FE,b"\xFF\x02")                                # RTS goes to $0300, an STP.
    control.WriteMemory(link,0x0300,b"\xDB")
    control.WriteMemory(link,0x0030,bytes([ number ]))
    link.Command("SETREG","S","FD")
    link.Command("SETREG","PC","{0:X}".format(address))
    link.Command("RUN","{0:X}".format(BOARD_FRAMES))
    control.WaitFrames(link,LIMIT)
    return control.ReadMemory(link,RESULTS + number * SIZE,size)

def Try(function,*arguments):
    try:
        return function(*arguments)
    except subprocess.TimeoutExpired:
        return None

def Expected(values,size):
    return values.ljust(size,b"\0")

def Main():
    if "-c816" in sys.argv:
        sys.argv.remove("-c816")
        CPU.append("-c816")
    port = { "-b":"/dev/ttyACM0","-r":"tcp:localhost:6565" }.get(sys.argv[1] if len(sys.argv) > 1 else "")
    if port: sys.argv.pop(1)
    if len(sys.argv) < 2:
        print("usage : x16compare.py <program.asm> [test ...]")
        return 2
    source,wanted = sys.argv[1],[ int(n) for n in sys.argv[2:] ]
    text = open(source).read()
    tests,known = [],{}
    for number,name in re.findall(r"^;= (\d+) (.*)$",text,re.M):
        if name.strip() == "-": tests[-1][2] += SIZE
        else: tests.append([ int(number),name,SIZE ])
    for number,offset in re.findall(r"^;! (\d+) (\d+) :",text,re.M):
        known.setdefault(int(number),set()).add(int(offset))
    given = { int(n):bytes.fromhex(b) for n,b in re.findall(r"^;# (\d+) : ([0-9A-F ]+)$",text,re.M) }
    tests = [ t for t in tests if not wanted or t[0] in wanted ]
    if port:
        small = [ int(n) for n in re.findall(r"^;~ (\d+)",text,re.M) ]
        for t in tests:
            if t[0] in small: print("skipped {0} : it needs 512K, not 2MB".format(t[1]))
        tests = [ t for t in tests if t[0] not in small ]
        link = control.Link(port)
        link.Command("C816","1" if CPU else "0")
    bad = 0
    with tempfile.TemporaryDirectory() as directory,concurrent.futures.ThreadPoolExecutor(4) as pool,concurrent.futures.ThreadPoolExecutor(1) as own:
        name = os.path.join(directory,"test.prg")
        subprocess.run([ "64tass","-q","--cbm-prg",source,"-o",name ],check = True)
        program = open(name,"rb").read()
        jobs = [ (t,own.submit(Try,RunByControl,link,program,t[0],t[2]) if port else pool.submit(Try,RunOurs,name,t[0],t[2],directory),pool.submit(Expected,given[t[0]],t[2]) if t[0] in given else pool.submit(Try,RunOfficial,program,t[0],t[2])) for t in tests ]
        for (number,title,size),ours,theirs in jobs:
            ours,theirs = ours.result(),theirs.result()
            if ours is None or theirs is None or len(ours) != size or len(theirs) != size:
                print("FAILED  {0} : no answer from {1}".format(title,"ours" if ours is None or len(ours) != size else "the official one"))
                bad += 1
                continue
            different = [ i for i in range(size) if ours[i] != theirs[i] ]
            surprises = [ i for i in different if i not in known.get(number,()) ]
            print("{0:<7} {1}{2}".format("FAILED" if surprises else "ok",title," ({0} known to differ)".format(len(different)) if different and not surprises else ""))
            for i in surprises:
                print("          byte {0:3} : ours {1:02X}, {3} {2:02X}".format(i,ours[i],theirs[i],"should be" if number in given else "official"))
            bad += 1 if surprises else 0
    if port:
        link.Command("C816","0")
        link.Command("RESET","1")
        link.Command("RESUME")
        link.Close()
    print("{0} of {1} agree".format(len(tests) - bad,len(tests)))
    return 1 if bad else 0

if __name__ == "__main__":
    sys.exit(Main())
