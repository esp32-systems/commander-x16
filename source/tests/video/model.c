// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      model.c
//      Purpose :   A slow model of what VERA draws, a pixel at a time, to test the quick one with.
//      Date :      24th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Written from VERA's source (layer_renderer.v, sprite_renderer.v, composer.v) without looking
//      at vera_draw.c : it has to be wrong in a different way, if it is wrong.
//

#include "model.h"

static const uint8_t *ram;
static uint32_t Byte(uint32_t a) { return ram[a & 0x1FFFF]; }

//
//      cur_pixel_color : what the offset does to a colour.
//
static int Coloured(int colour,int offset,bool t256) {
    if (colour >= 1 && colour <= 15) return colour | (offset << 4) | (t256 ? 0x80 : 0);
    return colour;
}

//
//      Pixel n of the data at an address : the first is in the top bits of the first byte.
//
static int Pixel(uint32_t address,int n,int bits) {
    const int bit = n * bits;
    return (Byte(address + bit / 8) >> (8 - bits - bit % 8)) & ((1 << bits) - 1);
}

static int LayerPixel(const VERALAYER *l,int x,int y) {
    const int bits = 1 << (l->config & 3);
    const bool bitmap = l->config & 4,t256 = l->config & 8;
    const int tileWidth = (l->tileBase & 1) ? 16 : 8,tileHeight = (l->tileBase & 2) ? 16 : 8;
    const uint32_t tiles = (l->tileBase >> 2) << 11;
    if (bitmap) {
        const int across = (l->tileBase & 1) ? 640 : 320;
        const int c = Pixel(tiles + y * across * bits / 8,x,bits);
        return (bits == 1) ? c : Coloured(c,l->hScroll >> 8,t256);
    }
    const int mapWidth = 32 << ((l->config >> 4) & 3),mapHeight = 32 << ((l->config >> 6) & 3);
    x += l->hScroll;y += l->vScroll;
    const int column = (x / tileWidth) % mapWidth,line = (y / tileHeight) % mapHeight;
    const uint32_t entry = (l->mapBase << 9) + (line * mapWidth + column) * 2;
    const int data = Byte(entry) | Byte(entry + 1) << 8;
    int inX = x % tileWidth,inY = y % tileHeight;
    const int tileBytes = tileWidth * tileHeight * bits / 8,lineBytes = tileWidth * bits / 8;
    if (bits == 1) {
        const int set = Pixel(tiles + (data & 0xFF) * tileBytes + inY * lineBytes,inX,1);
        if (t256) return set ? data >> 8 : 0;
        return set ? (data >> 8) & 15 : data >> 12;
    }
    if (data & 0x400) inX = tileWidth - 1 - inX;
    if (data & 0x800) inY = tileHeight - 1 - inY;
    return Coloured(Pixel(tiles + (data & 0x3FF) * tileBytes + inY * lineBytes,inX,bits),data >> 12,t256);
}

/**
 * @brief      A line, before scaling, in colour numbers.
 */
void ModelLine(const uint8_t *vram,const VERADISPLAY *d,int y,int width,uint8_t *out) {
    static int colour[1024],depth[1024];
    ram = vram;
    for (int x = 0;x < 1024;x++) colour[x] = depth[x] = 0;
    int clocks = 798;
    for (int i = 0;i < 128;i++) {
        const uint8_t *a = vram + 0x1FC00 + i * 8;
        const int z = (a[6] >> 2) & 3,w = 8 << ((a[7] >> 4) & 3),h = 8 << (a[7] >> 6),bits = (a[1] & 0x80) ? 8 : 4;
        int inY = (y - (a[4] | (a[5] & 3) << 8)) & 1023;
        if (z == 0 || inY >= h) continue;
        clocks -= 3 + w + w * bits / 32 * 2;
        if (clocks < 0) break;
        if (a[6] & 2) inY = h - 1 - inY;
        const uint32_t address = (a[0] | (a[1] & 15) << 8) << 5;
        for (int n = 0;n < w;n++) {
            const int x = ((a[2] | (a[3] & 3) << 8) + n) & 1023;
            const int c = Pixel(address + inY * w * bits / 8,(a[6] & 1) ? w - 1 - n : n,bits);
            if (c != 0 && (colour[x] == 0 || z > depth[x])) { colour[x] = Coloured(c,a[7] & 15,false);depth[x] = z; }
        }
    }
    for (int x = 0;x < width;x++) {
        const int s = (d->video & 0x40) ? colour[x] : 0,z = depth[x];
        const int l0 = (d->video & 0x10) ? LayerPixel(&d->layer[0],x,y) : 0,l1 = (d->video & 0x20) ? LayerPixel(&d->layer[1],x,y) : 0;
        int c = 0;
        if (s != 0 && z == 1) c = s;
        if (l0 != 0) c = l0;
        if (s != 0 && z == 2) c = s;
        if (l1 != 0) c = l1;
        if (s != 0 && z == 3) c = s;
        out[x] = c;
    }
}
