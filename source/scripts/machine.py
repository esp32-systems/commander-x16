#!/usr/bin/env python3
# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      machine.py
#       Purpose :   What belongs to the Commander X16 in control.py.
#       Date :      27th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       control.py is the same in every emulator. The settings, and what they do, are at its start.
#
# *******************************************************************************************
# *******************************************************************************************

import time
from control import *

NAME = "the Commander X16"
GREETING = "X16CONTROL"
ROMS = "commander-x16"
HAS = "sound network profile regs load type nmi screen"
FRAME_RATE = 25000000 / (800 * 525)   # 59.52 frames a second
REGISTERS = ["A","X","Y","S","P","PC","RAM","ROM"]
FLAGS = ("P","NV-BDIZC")
MEMORIES = { "bank":("BANK {0}",None,"a bank of its RAM"),"rom":("BANK 1{0:0>2}",None,"a bank of its ROM"),"video":("VRAM","VPOKE","the VERA's") }

ALIASES.update({ "vpeek":"peek video","vpoke":"poke video","bank":"peek bank" }) # Old words for them

#
#       The text on the screen, from video RAM : layer 1, as the KERNAL has it.
#
def ScreenLines(link):
    lines = []
    regs = ReadMemory(link,0x9F34,3)
    width,height = 32 << ((regs[0] >> 4) & 3),32 << (regs[0] >> 6)
    data = ReadMemory(link,regs[1] << 9,width * height * 2,"VRAM")
    size = ReadMemory(link,0x9F2A,2)                                            # The scale, so how much is shown
    columns,rows = min(width,80 * size[0] // 128),min(height,60 * size[1] // 128)
    for y in range(rows):
        line = ""
        for x in range(columns):
            c = data[(y * width + x) * 2] & 0x7F
            line += chr(c + 0x40) if c < 0x20 else chr(c) if c < 0x40 else "."
        lines.append(line.rstrip())
    return lines

def SetDisk(link,kind,name = "",megabytes = None):
    letters = { "shared":"S","card":"C","new":"N" }
    if kind not in letters or (kind != "shared" and not name) or (kind == "new") != (megabytes is not None):
        raise ControlError("disk [shared [dir] | card <image> | new <image> <megabytes>]")
    words = [ letters[kind],Name(name) ] if name else [ letters[kind] ]
    link.Command("DISK",*words,*([ "{0:X}".format(int(megabytes)) ] if megabytes else []),timeout = 120)
    link.Command("RESET","1")

SHIFTED = dict(zip('!@#$%^&*()_+{}|:"~<>?',"1234567890-=[]\\;'`,./"))
def TypeText(link,text,timeout = 60):
    for c in text.replace("\\n","\n"):
        name = { "\n":"return"," ":"space","\t":"tab" }.get(c,c)
        shift = c in SHIFTED                                                    # (Capitals are what the keys give : with
                                                                                # SHIFT they are graphics.)
        PressKeys(link,("shift+" if shift else "") + SHIFTED.get(c,name.lower()),0.03)
        time.sleep(0.02)

@Command("cart [name | -]","what cartridge is in, or change it, and restart","media",(0,1))
def Cart(link,storage,words,args):
    name = link.Command("CART",*[ "-" if TakenOut(w) else Name(w) for w in words ],timeout = 60)
    if words: link.Command("RESET","1")
    ShowIn("cartridge",Text(name))

@Command("image <local> [file]","copy a card image, but not its empty parts (default /software/commander-x16/card.img)","files",words = (1,2))
def ImageCommand(link,storage,words,args):
    name = words[1] if len(words) > 1 else "/software/commander-x16/card.img"
    storage.WriteImage(name,words[0])

@Command("reset [cold]","reset, as the reset key, or as turning it off and on",words = (0,1))
def ResetCommand(link,storage,words,args):
    link.Command("RESET","1" if words else "0")

@Command("disk\ndisk shared [dir]\ndisk card <image>\ndisk new <image> <megabytes>",
    "what device 8 is\na directory of the storage (default all of it), and reset\nan SD card image, and reset\nan empty one (64 to 2047), and reset","media",words = (0,3))
def DiskCommand(link,storage,words,args):
    if words: SetDisk(link,*words)
    kind,name = (link.Command("DISK") + " ").split(" ")[:2]
    print({ "S":"shared directory ","C":"SD card " }[kind] + (bytes.fromhex(name).decode("utf-8") or "/"))
