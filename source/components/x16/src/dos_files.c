// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      dos_files.c
//      Purpose :   The shared directory's DOS : files that are open.
//      Date :      24th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Each has a buffer, as programs read and write a byte at a time. It is what is at bufferAt, for
//      bufferSize bytes.
//

#include "dos_local.h"

static DOSFILE files[DOS_OPEN];

bool DOSFilesInitialise(void) {
    uint8_t *buffers = malloc(DOS_OPEN * DOS_BUFFER * 2);                           // (So it's in PSRAM, on the board)
    for (int i = 0;i < DOS_OPEN && buffers != NULL;i++) files[i].buffer = buffers + i * DOS_BUFFER;
    return buffers != NULL;
}

DOSFILE *DOSGetFile(int index) { return &files[index]; }

int DOSAllocate(void) {
    for (int i = 0;i < DOS_OPEN;i++) {
        if (!files[i].inUse) {
            uint8_t *buffer = files[i].buffer;
            files[i] = (DOSFILE){ .inUse = true,.handle = -1,.buffer = buffer };
            return i;
        }
    }
    return -1;
}

void DOSFree(int index) { files[index].inUse = false; }

int DOSCountOpen(void) {
    int count = 0;
    for (int i = 0;i < DOS_OPEN;i++) count += files[i].inUse;
    return count;
}

/**
 * @brief      Close everything, as a reset does. What was written is kept.
 */
void DOSFreeAll(void) {
    for (int i = 0;i < DOS_OPEN;i++) if (files[i].inUse) DOSClose(i);
}

/**
 * @brief      Write the buffer, if it has been changed.
 */
static bool _Flush(DOSFILE *f) {
    if (!f->changed) return true;
    f->changed = false;
    return FSSeek(f->handle,f->bufferAt) == 0 && FSWrite(f->handle,f->buffer,f->bufferSize) == f->bufferSize;
}

/**
 * @brief      Open a file.
 *
 * @param[in]  index    What it is to use
 * @param[in]  mode     R read, W write a new one, A write at the end, M read and write (making it if need be)
 * @param[in]  replace  W can replace one
 *
 * @return     Status. If it isn't DST_OK it isn't open, but is still allocated.
 */
int DOSOpen(int index,const DOSNAME *name,char mode,bool replace) {
    DOSFILE *f = &files[index];
    char full[DOS_PATH];
    FSOBJECTINFO info;
    int how = FSMODE_READ;
    if ((mode == 'W') && DOSHasWildcards(name->name)) return DST_BADNAME;
    int status = DOSFind(name,(mode == 'W') ? DOS_FILES | DOS_DIRECTORIES : DOS_FILES,full,&info);
    if (mode != 'R') how |= FSMODE_WRITE;
    if (mode == 'W' || (mode == 'M' && status == DST_NOTFOUND)) {                   // A new one
        if (status == DST_OK && (info.isDirectory || !replace)) return DST_EXISTS;
        if (status == DST_OK && info.isProtected) return DST_PROTECTED;
        if (status != DST_OK && status != DST_NOTFOUND) return status;
        if (DOSHasWildcards(name->name)) return DST_BADNAME;
        if (status == DST_NOTFOUND) status = DOSNewName(name,full);
        how |= FSMODE_CREATE;info.size = 0;
    }
    if (status != DST_OK) return status;
    if (mode != 'R' && (dosReadOnly || (!(how & FSMODE_CREATE) && info.isProtected))) return DST_PROTECTED;
    f->handle = FSOpenMode(full,how);
    if (f->handle < 0) return DOSError(f->handle);
    f->reads = mode == 'R' || mode == 'M';f->writes = mode != 'R';
    f->size = info.size;f->position = (mode == 'A') ? info.size : 0;
    return DST_OK;
}

/**
 * @brief      Close it, and free it.
 */
int DOSClose(int index) {
    DOSFILE *f = &files[index];
    bool ok = true;
    if (f->handle >= 0) { ok = _Flush(f);ok = FSClose(f->handle) == 0 && ok; }
    f->handle = -1;
    DOSFree(index);
    return ok ? DST_OK : DST_WRITE;
}

int DOSReadByte(DOSFILE *f) {
    if (f->position >= f->size) return -1;
    uint32_t offset = f->position - f->bufferAt;
    if (offset >= (uint32_t)f->bufferSize) {                                        // (Before the buffer is a huge number)
        _Flush(f);
        f->bufferAt = f->position & ~(DOS_BUFFER - 1);f->bufferSize = 0;
        if (FSSeek(f->handle,f->bufferAt) != 0) return -1;
        const int32_t size = FSRead(f->handle,f->buffer,DOS_BUFFER);
        offset = f->position - f->bufferAt;
        if (size <= (int32_t)offset) return -1;
        f->bufferSize = size;
    }
    f->position++;
    return f->buffer[offset];
}

bool DOSWriteByte(DOSFILE *f,uint8_t data) {
    uint32_t offset = f->position - f->bufferAt;
    bool ok = true;
    if (offset > (uint32_t)f->bufferSize || offset >= DOS_BUFFER) {
        ok = _Flush(f);
        f->bufferAt = f->position;f->bufferSize = 0;offset = 0;
    }
    f->buffer[offset] = data;f->changed = true;
    if ((int)offset == f->bufferSize) f->bufferSize++;
    if (++f->position > f->size) f->size = f->position;
    return ok;
}

void DOSSeek(DOSFILE *f,uint32_t position) { f->position = (position > f->size) ? f->size : position; }
