# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      x16input.py
#       Purpose :   Test the pads and the mouse, in BASIC, with pretend USB ones.
#       Date :      24th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       python3 x16input.py [-r]        -r : the PC's emulator (started with -control), not the board
#
#       The machine is reset first, and a program typed that puts what BASIC reads in memory. The control part's REPORT hands over what a USB pad or mouse would send.
#       Then the pad plays a game : catch what falls, by moving left and right.
#
# *******************************************************************************************

import struct,sys,time
import control

PAD = "081FE401"                                                                # The driver of these is the simplest.
MOUSE = "046DC077"
BUTTONS = {                                                                     # What JOY() should say, and the pad's bytes 0, 1, 5 and 6
    "nothing" : (0x000,0x7F,0x7F,0x0F,0),  "right" : (0x001,0xFF,0x7F,0x0F,0), "left" : (0x002,0x00,0x7F,0x0F,0),
    "down" :    (0x004,0x7F,0xFF,0x0F,0),  "up" :    (0x008,0x7F,0x00,0x0F,0), "start" : (0x010,0x7F,0x7F,0x0F,0x20),
    "select" :  (0x020,0x7F,0x7F,0x0F,0x10),"Y" :    (0x040,0x7F,0x7F,0x8F,0), "B" :     (0x080,0x7F,0x7F,0x4F,0),
    "R" :       (0x100,0x7F,0x7F,0x0F,2),  "L" :     (0x200,0x7F,0x7F,0x0F,1), "X" :     (0x400,0x7F,0x7F,0x1F,0),
    "A" :       (0x800,0x7F,0x7F,0x2F,0),  "A, up and left" : (0x80A,0x00,0x00,0x2F,0) }
# (No line may be over 80 characters : the X16 would only take the last row of it.)
PROGRAM = """1 MOUSE1
2 P=PEEK($7020):J=JOY(P):POKE$7010,JAND255:POKE$7011,(J/256)AND255
3 POKE$7013,MXAND255:POKE$7014,MYAND255:POKE$7015,MB
4 POKE$7012,JOY(P+1)AND255:POKE$7016,PEEK($7016)+1AND255
5 IFPEEK($7000)=0GOTO2
10 X=20:S=0
20 FORN=1TO5:C=INT(RND(1)*36)+2:FORR=2TO20:J=JOY(P)
30 X=X+2*((JAND2)>0)-2*((JAND1)>0):IFX<2THENX=2
40 IFX>37THENX=37
50 POKE$7001,C:POKE$7002,X:SLEEP2:NEXT:IFABS(C-X)<3THENS=S+1
60 NEXT:POKE$7004,S:POKE$7000,2
RUN
"""

def Pad(link,name):
    _,x,y,five,six = BUTTONS[name]
    link.Command("REPORT","G",PAD,bytes([x,y,0x7F,0x7F,0x7F,five,six,0]).hex())

def Mouse(link,buttons,x,y):
    link.Command("REPORT","M",MOUSE,struct.pack("<hhhBBB",x,y,0,buttons & 1,buttons >> 1 & 1,buttons >> 2).hex())

def Read(link):                                                                 # JOY(1), JOY(2), MX, MY and MB, once they are new
    old = control.ReadMemory(link,0x7016,1)[0]
    end = time.time() + 3
    while (control.ReadMemory(link,0x7016,1)[0] - old) & 255 < 3:
        if time.time() > end: raise control.ControlError("the BASIC program isn't running")
        time.sleep(0.01)
    m = control.ReadMemory(link,0x7010,6)
    joy = m[0] + m[1] * 256
    return [ joy - 65536 if joy > 32767 else joy,m[2] ] + list(m[3:])

def Report(ok,name,said = ""):
    print("{0}  {1}{2}".format("ok    " if ok else "FAILED",name,"" if ok else " : " + str(said)),flush = True)
    return ok

def Main():
    link = control.Link(control.RUNTIME_PORT if "-r" in sys.argv else control.DEFAULT_PORT)
    good = []
    try:
        link.Command("SPEED","1");link.Command("RESET","1");link.Command("RESUME");time.sleep(3)
        control.WriteMemory(link,0x7000,bytes(32) + b"\1")
        control.TypeText(link,PROGRAM);time.sleep(0.5)
        said = Read(link)[:2]
        if said[0] != -1:                                                       # There is a real one, so be the next.
            print("(A real pad is plugged in)")
            control.WriteMemory(link,0x7020,b"\2")
            said = Read(link)[:2]
        good.append(Report(said == [ -1,255 ],"no pad",said))
        link.Command("REPORT","D",PAD)                                          # Plugged in
        for name,values in BUTTONS.items():
            Pad(link,name)
            said = Read(link)[:2]
            good.append(Report(said == [ values[0],255 ],"pad : " + name,said))
        Pad(link,"nothing")
        Mouse(link,0,0,0);time.sleep(0.1)
        for x,y in ((-100,-100),) * 8 + ((50,30),): Mouse(link,0,x,y);time.sleep(0.05)
        said = Read(link)[2:]
        good.append(Report(40 <= said[0] <= 60 and 20 <= said[1] <= 40 and said[2] == 0,"mouse : 50 along, 30 down",said))
        sprite = control.ReadMemory(link,0x1FC00,8,"VRAM")
        at = (sprite[2] + sprite[3] * 256,sprite[4] + sprite[5] * 256)
        good.append(Report(at == (said[0],said[1]) and sprite[6] & 0x0C,"its pointer is there",(at,sprite.hex())))
        for buttons,name in ((1,"left"),(2,"right"),(4,"middle")):
            Mouse(link,buttons,0,0);time.sleep(0.05)
            said = Read(link)[4]
            good.append(Report(said == buttons,"mouse : {0} button".format(name),said))
        Mouse(link,0,0,0)
        control.WriteMemory(link,0x7000,b"\1")
        end = time.time() + 15
        while time.time() < end:
            done,c,x,_,score = control.ReadMemory(link,0x7000,5)
            if done == 2: break
            Pad(link,"left" if c < x - 1 else "right" if c > x + 1 else "nothing")
            time.sleep(0.02)
        good.append(Report(done == 2 and score >= 4,"a game, by pad : {0} of 5 caught".format(score),(done,score)))
    finally:
        link.Command("REPORT","U",PAD);link.Command("REPORT","U",MOUSE)
        link.Command("RESET","1");link.Close()
    print("{0} of {1} pass".format(sum(map(bool,good)),len(good)))
    return 0 if all(good) else 1

if __name__ == "__main__":
    sys.exit(Main())
