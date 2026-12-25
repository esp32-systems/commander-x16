# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      x16sound.py
#       Purpose :   Play the same things here and in the official emulator, and compare the recordings.
#       Date :      24th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       python3 x16sound.py [-k <directory>] [test ...]
#
#       Each test is a list of writes to the sound chips, and waits (in frames). It is made into a
#       program, which both run and record : -wav in each. Compared, for pieces of a twentieth of a second :
#
#           pitch       the strongest frequency (of a test with one note), to 0.1%, and with what it should be
#           loudness    to 1dB, wherever it can be heard
#           spectrum    the loudness of each third of an octave, to 3dB, of those that matter
#
#       VERA's source has the PSG and PCM equally loud, but the official emulator has the PSG twice as
#       loud. Here the PSG and YM2151 are as loud as each other as there, but all is half as loud ; so
#       the PCM is the same.
#
#       -k keeps the programs and recordings.
#
# *******************************************************************************************

import concurrent.futures,os,struct,subprocess,sys,tempfile
import numpy

ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)),"..",".."))
OFFICIAL = os.path.join(ROOT,"build","x16emu-r49")
OURS = os.path.join(ROOT,"build","x16")
ENVIRONMENT = dict(os.environ,SDL_VIDEODRIVER = "dummy",SDL_AUDIODRIVER = "dummy")

PLAYER = """
        * = $0801
        .word next,10
        .byte $9e
        .text "2064",0
next    .word 0
        * = $0810
        sei
        lda #0
        sta $9f25
        sta $9f26
        lda #<data
        sta $22
        lda #>data
        sta $23
        lda #1                      ; (the official emulator starts recording)
        sta $9fb6
loop    jsr get
        cmp #1
        beq ym
        cmp #2
        beq psg
        cmp #3
        beq wait
        cmp #4
        beq reg
        cmp #5
        beq fill
        lda #0
        sta $9fb6
        ldx #$42                    ; off, by the SMC
        ldy #1
        lda #0
        jsr $fec9
        jmp *
ym      bit $9f41
        bmi ym
        jsr get
        sta $9f40
        jsr get
        nop
        nop
        sta $9f41
        jmp loop
psg     jsr get
        sta $9f20
        lda #$f9
        sta $9f21
        lda #1
        sta $9f22
        jsr get
        sta $9f23
        jmp loop
wait    jsr get
        tax
frame   lda #1
        sta $9f27
same    lda $9f27
        and #1
        beq same
        dex
        bne frame
        jmp loop
reg     jsr get
        tax
        jsr get
        sta $9f00,x
        jmp loop
fill    jsr get                     ; the FIFO, until it is full : a sawtooth of this step
        sta $24
more    bit $9f3b
        bmi full
        lda $25
        sta $9f3d
        clc
        adc $24
        sta $25
        jmp more
full    jmp loop
get     lda ($22)
        inc $22
        bne done
        inc $23
done    rts
data
"""

def YM(*pairs): return [ b for r,v in pairs for b in (1,r,v) ]
def Wait(frames): return [ 3,frames ]
def Reg(*pairs): return [ b for r,v in pairs for b in (4,r,v) ]
def Voice(n,hz,volume,wave,width = 63,sides = 3):
    step = round(hz * 131072 / (25000000 / 512))
    return [ b for i,v in enumerate([ step & 255,step >> 8,volume | sides << 6,wave << 6 | width ]) for b in (2,0xC0 + n * 4 + i,v) ]

#
#       An FM voice. ops : for M1, M2, C1, C2, (detune << 4 | multiple, level, attack, decay, coarse << 6 | decay 2, sustain << 4 | release)
#
def Patch(ch,algorithm,ops,feedback = 0,sides = 3,vibrato = 0):
    out = YM((0x20 + ch,sides << 6 | feedback << 3 | algorithm),(0x38 + ch,vibrato))
    for i,o in enumerate(ops):
        for j,v in enumerate(o): out += YM((0x40 + j * 0x20 + i * 8 + ch,v))
    return out
def Note(ch,code,fraction = 0): return YM((0x28 + ch,code),(0x30 + ch,fraction << 2),(8,ch))+YM((8,0x78 | ch))
OFF = (1,127,31,0,0,15)
def Sine(level = 0,multiple = 1,attack = 31): return (multiple,level,attack,0,0,15)
ORGAN = [ Sine(30),Sine(30,2),Sine(30,3),Sine(10) ]

A4 = 0x4A
TESTS = {}                                                                      # name : (bytes, the pitch or None)
def Test(name,data,pitch = None): TESTS[name] = (data + [ 0 ],pitch)

for name,shape,width in (("pulse",0,63),("thin pulse",0,8),("sawtooth",1,63),("triangle",2,63),("folded triangle",2,20)):
    Test("psg " + name,Voice(0,440,63,shape,width) + Wait(40),440 if "folded" not in name else None)
Test("psg volumes",sum([ Voice(0,1000,v,2) + Wait(12) for v in (63,50,40,30,20,10,4,2) ],[]))
Test("psg noise",Voice(0,8000,63,3) + Wait(60))
Test("psg high",Voice(0,9000,63,2) + Wait(30),9000)
Test("psg sixteen",sum([ Voice(i,200 + i * 97,40,i % 3,63) for i in range(16) ],[]) + Wait(40))
Test("psg left",Voice(0,440,63,0,63,1) + Wait(30),440)
Test("pcm 8 bit",Reg((0x3C,0),(0x3B,0x8F)) + [ 5,1 ] + Reg((0x3C,64)) + Wait(9))
Test("pcm 16 bit stereo",Reg((0x3C,0),(0x3B,0xBF)) + [ 5,3 ] + Reg((0x3C,8)) + Wait(24))
Test("pcm volume",sum([ Reg((0x3C,0),(0x3B,0x80 | v)) + [ 5,4 ] + Reg((0x3C,64)) + Wait(9) for v in (15,12,8,3) ],[]))
Test("ym sine",Patch(0,7,[ OFF,OFF,OFF,Sine() ]) + Note(0,A4) + Wait(40),440)
Test("ym low",Patch(0,7,[ OFF,OFF,OFF,Sine() ]) + Note(0,0x2A) + Wait(60),110)
Test("ym high",Patch(0,7,[ OFF,OFF,OFF,Sine() ]) + Note(0,0x7A,20) + Wait(30),3520 * 2 ** (20 / 768))
Test("ym left",Patch(0,7,[ OFF,OFF,OFF,Sine() ],0,1) + Note(0,A4) + Wait(30),440)
for a in range(8): Test("ym algorithm {0}".format(a),Patch(1,a,ORGAN,3) + Note(1,A4) + Wait(40))
Test("ym feedback",Patch(2,7,[ Sine(),OFF,OFF,OFF ],7) + Note(2,0x3A) + Wait(40))
Test("ym detune",Patch(0,7,[ (0x31,10,31,0,0,15),(0x51,10,31,0,0,15),(1,10,31,0,0x40,15),(1,10,31,0,0xC0,15) ]) + Note(0,0x5A) + Wait(60))
Test("ym levels",sum([ Patch(0,7,[ OFF,OFF,OFF,Sine(l) ]) + Note(0,A4) + Wait(12) for l in (0,8,16,24,40,60) ],[]))
Test("ym envelope",Patch(0,7,[ OFF,OFF,OFF,(1,0,14,12,8,0x47) ]) + Note(0,A4) + Wait(100) + YM((8,0)) + Wait(60))
Test("ym slow attack",Patch(0,7,[ OFF,OFF,OFF,(1,0,9,20,14,0x24) ]) + Note(0,A4) + Wait(100) + YM((8,0)) + Wait(100))
Test("ym key scaling",Patch(0,7,[ OFF,OFF,OFF,(1,0,0xD2,6,4,0x35) ]) + Note(0,0x6A) + Wait(60) + YM((8,0)) + Wait(40))
Test("ym tremolo",YM((0x18,0xC0),(0x19,0x40),(0x1B,2)) + Patch(0,7,[ OFF,OFF,OFF,(1,0,31,0x80,0,15) ],0,3,1) + Note(0,A4) + Wait(100))
Test("ym vibrato",YM((0x18,0xC4),(0x19,0xFF),(0x1B,2)) + Patch(0,7,[ OFF,OFF,OFF,Sine() ],0,3,0x60) + Note(0,A4) + Wait(100))
Test("ym noise",YM((0x0F,0x94)) + Patch(7,7,[ OFF,OFF,OFF,Sine() ]) + Note(7,A4) + Wait(60))
Test("ym eight",sum([ Patch(c,c,ORGAN,c) + Note(c,0x30 + c * 5) for c in range(8) ],[]) + Wait(60))
Test("both",Voice(0,300,63,2) + Patch(0,7,[ OFF,OFF,OFF,Sine() ]) + Note(0,0x5A) + Wait(40))

#
#       How much more to allow : for what is random, for beats that start at other times, and for the PCM's
#       volumes, where the official emulator's aren't those of VERA's source.
#
LOOSE = { "psg noise":2.5,"ym noise":2.5,"ym eight":3,"psg folded triangle":1.2,"pcm volume":4.5 }

def Run(command,directory):
    subprocess.run(command,capture_output = True,timeout = 60,env = ENVIRONMENT,cwd = directory)

#
#       From when it can first be heard, and its rate. (The official emulator is turned off by the program,
#       and then doesn't write how long it is ; and it records 48,828 samples a second.)
#
def Read(name,scale = 1):
    with open(name,"rb") as f: data = f.read()
    rate = struct.unpack_from("<I",data,24)[0]
    samples = numpy.frombuffer(data[44:44 + (len(data) - 44) // 4 * 4],"<i2").reshape(-1,2).astype(float)
    heard = numpy.nonzero(numpy.abs(samples).max(axis = 1) > 20 * scale)[0]
    return (samples[heard[0]:heard[-1] + 1] if len(heard) else samples[:0]) / scale,rate

def Loudness(x): return 20 * numpy.log10(numpy.sqrt((x ** 2).mean()) + 0.01)

def Pitch(x,rate):
    x = x - x.mean()
    n = len(x)
    f = numpy.abs(numpy.fft.rfft(x * numpy.hanning(n),n * 8))
    i = int(f.argmax())
    a,b,c = numpy.log(f[i - 1:i + 2] + 1e-9)
    return (i + 0.5 * (a - c) / (a - 2 * b + c)) * rate / (n * 8)

def Bands(x,rate):
    f = numpy.abs(numpy.fft.rfft(x * numpy.hanning(len(x)))) ** 2
    hz = numpy.arange(len(f)) * rate / len(x)
    edges = 60 * 2 ** (numpy.arange(26) / 3)
    return numpy.array([ 10 * numpy.log10(f[(hz >= a) & (hz < b)].sum() + 1) for a,b in zip(edges,edges[1:]) ])

def Compare(ours,theirs,pitch,loose):
    problems,facts = [],[]
    (ours,ourRate),(theirs,theirRate) = ours,theirs
    p,q = ourRate // 20,theirRate // 20                                         # A piece
    seconds = len(ours) / ourRate,len(theirs) / theirRate
    if abs(seconds[0] - seconds[1]) > 0.025: problems.append("{0:.3f}s, official {1:.3f}".format(*seconds))
    n = min(len(ours) // p,len(theirs) // q)
    if n == 0: return problems + [ "too short" ],[]
    worst = 0
    for side in (0,1):
        for i in range(n):
            a,b = ours[i * p:(i + 1) * p,side],theirs[i * q:(i + 1) * q,side]
            la,lb = Loudness(a),Loudness(b)
            if max(la,lb) < 20: continue
            if abs(la - lb) > abs(worst): worst = la - lb
        a,b = ours[:n * p,side],theirs[:n * q,side]
        if max(Loudness(a),Loudness(b)) < 20: continue
        ba,bb = Bands(a,ourRate),Bands(b,theirRate)
        for i in numpy.nonzero((numpy.maximum(ba,bb) > bb.max() - 30) & (numpy.abs(ba - bb) > 3 * loose))[0]:
            problems.append("{0:.0f}Hz : {1:+.1f}dB".format(60 * 2 ** (i / 3),ba[i] - bb[i]))
        if pitch:
            pa,pb = Pitch(a,ourRate),Pitch(b,theirRate)
            facts.append("{0:.2f}Hz, official {1:.2f}".format(pa,pb))
            if abs(pa / pitch - 1) > 0.001: problems.append("pitch {0:.2f}, should be {1:.2f}".format(pa,pitch))
    facts.append("loudness {0:+.2f}dB".format(worst))
    if abs(worst) > loose: problems.append("loudness")
    return problems,facts

def Do(name,directory):
    data,pitch = TESTS[name]
    base = os.path.join(directory,name.replace(" ","_"))
    with open(base + ".asm","w") as f:
        f.write("        .cpu \"65c02\"\n" + PLAYER)
        for i in range(0,len(data),16): f.write("        .byte " + ",".join(str(b) for b in data[i:i + 16]) + "\n")
    subprocess.run([ "64tass","-q","--cbm-prg",base + ".asm","-o",base + ".prg" ],check = True)
    Run([ os.path.join(OFFICIAL,"x16emu"),"-rom",os.path.join(OFFICIAL,"rom.bin"),"-prg",base + ".prg","-run","-warp",
          "-wav",base + "_official.wav,wait" ],directory)
    Run([ OURS,"-speed","0","-prg",base + ".prg","-run","-wav",base + "_ours.wav","-frames","3000" ],directory)
    scale = 1 if name.startswith("pcm") else 0.5
    return Compare(Read(base + "_ours.wav",scale),Read(base + "_official.wav"),pitch,LOOSE.get(name,1))

def Main():
    arguments = sys.argv[1:]
    keep = None
    if arguments[:1] == [ "-k" ]: keep,arguments = arguments[1],arguments[2:]
    names = [ n for n in TESTS if not arguments or any(a in n for a in arguments) ]
    bad = 0
    with tempfile.TemporaryDirectory() as t,concurrent.futures.ThreadPoolExecutor(6) as pool:
        if keep: os.makedirs(keep,exist_ok = True)
        for name,job in [ (n,pool.submit(Do,n,os.path.abspath(keep) if keep else t)) for n in names ]:
            try:
                problems,facts = job.result()
            except (subprocess.TimeoutExpired,OSError,ValueError) as e:
                problems,facts = [ str(e) ],[]
            print("{0:<7} {1:<22} {2}".format("FAILED" if problems else "ok",name,", ".join(facts)))
            for p in problems[:8]: print("          " + p)
            bad += 1 if problems else 0
    print("{0} of {1} agree".format(len(names) - bad,len(names)))
    return 1 if bad else 0

if __name__ == "__main__":
    sys.exit(Main())
