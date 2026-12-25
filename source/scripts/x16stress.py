# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      x16stress.py
#       Purpose :   Run the stress test, on the board or the PC, with each of its options, and print the figures.
#       Date :      24th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       python3 x16stress.py [-r] [number ...]
#
#       With -r it is the PC version, already running, instead of the board. The program is
#       source/tests/stress, already made and started ("make board" there does both). The
#       numbers say which lines (from 0) of the table to do. Each line takes about 4 seconds : the figures are for 100 frames.
#
# *******************************************************************************************

import re,sys,time
import control

MAP = 0xA000                                                                    # The panel's letters, in video RAM
TRIES = [                                                                       # layer 0, layer 1, sprites, PCM, YM2151, PSG, FX
    (1,1,64,1,1,1,1),(1,1,32,1,1,1,1),(1,1,16,1,1,1,1),(1,1,0,1,1,1,1),(1,0,64,1,1,1,1),(0,1,64,1,1,1,1),
    (0,0,64,1,1,1,1),(1,1,64,0,1,1,1),(1,1,64,1,0,1,1),(1,1,64,1,1,0,1),(1,1,64,1,1,1,0),(1,1,64,0,0,0,0),
    (0,0,0,0,0,0,0)
]

def Panel(link):
    text = control.ReadMemory(link,MAP,512,"VRAM")
    return [ "".join(chr(c + 64) if 0 < c < 27 else chr(c) if 32 <= c < 64 else "?" for c in text[r * 128:r * 128 + 80:2]) for r in range(4) ]

def State(panel):
    on = re.findall(r"(?:ON|OFF)\b",panel[0] + " " + panel[1])
    on = [ int(w == "ON") for w in on ]
    return (on[0],on[1],int(panel[0].split()[-1]),on[2],on[3],on[4],on[5])

def Main():
    numbers = [ int(a) for a in sys.argv[1:] if a.isdigit() ]
    link = control.Link(control.RUNTIME_PORT if "-r" in sys.argv else control.DEFAULT_PORT)
    print("layer 0  layer 1  sprites  PCM  YM  PSG  FX    skipped          in a row  100 frames  core 0")
    tries = [ t for t in TRIES if len(numbers) == 0 or TRIES.index(t) in numbers ]
    for wanted in tries:
        for key in range(7):
            for attempt in range(8):                                            # (A key may need pressing again.)
                if State(Panel(link))[key] == wanted[key]: break
                control.PressKeys(link,str(key + 1),0.06)
                time.sleep(0.3)
        if State(Panel(link)) != wanted: raise SystemExit("It didn't change : " + str(Panel(link)))
        time.sleep(2.4)                                                         # (100 frames are 1.7 seconds.)
        p = Panel(link)
        skipped,row = re.search(r"SKIPPED\s+(\d+)%,\s+[\d.]+ A FRAME, IN A ROW\s+(\d+)",p[2]).groups()
        ms,cpu = re.search(r"IN\s+(\d+)MS, CORE 0\s+([\d.]+)%",p[3]).groups()
        onoff = [ "on" if w else "-" for w in wanted ]
        print("{0:<9}{1:<9}{2:<9}{3:<5}{4:<4}{5:<5}{6:<6}{7:<17}{8:<10}{9:<12}{10}%".format(onoff[0],onoff[1],wanted[2],*onoff[3:],skipped + "%",row,ms + "ms",cpu),flush = True)
    link.Close()

if __name__ == "__main__":
    Main()
