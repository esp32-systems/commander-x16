// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      dos_names.c
//      Purpose :   The shared directory's DOS : file names and paths.
//      Date :      24th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      A name is [drive][path]:[name]. A path from the root is //A/B/ and one from the current
//      directory /A/B/. What the X16 has as the root is a directory of the storage. Case doesn't matter. ? is any character, and * all the rest.
//

#include "dos_local.h"

#ifdef RUNTIME
static char root[DOS_PATH] = "";                                                    // What the X16 can see : it can't get
#else                                                                               // out of this. "" is everything
static char root[DOS_PATH] = "/software/commander-x16";
#endif
static char current[DOS_PATH];                                                      // The current directory, with root in it

void DOSNamesReset(void) { strcpy(current,root); }
bool DOSIsRoot(const char *path) { return strcmp(path,root) == 0; }

/**
 * @brief      Choose the directory that is device 8, making it if need be. (Then X16SetShared())
 *
 * @param[in]  name  Its whole path on the storage, "" or "/" for all of it
 */
void X16SetSharedDirectory(const char *name) {
    snprintf(root,DOS_PATH,"%s%s",(*name == '/' || *name == '\0') ? "" : "/",name);
    while (root[0] != '\0' && root[strlen(root) - 1] == '/') root[strlen(root) - 1] = '\0';
}

const char *X16GetSharedDirectory(void) { return root; }
const char *DOSCurrentDirectory(void) { return current; }

// *******************************************************************************************
//
//                                      Character sets
//
// *******************************************************************************************

static const uint8_t special8[] = { 0xA4,0xA6,0xA8,0xB4,0xB8,0xBC,0xBD,0xBE };      // ISO-8859-15 is Unicode but for these
static const uint16_t special16[] = { 0x20AC,0x160,0x161,0x17D,0x17E,0x152,0x153,0x178 };

/**
 * @brief      The X16's character for a Unicode one, or a question mark.
 */
static uint8_t _FromUnicode(uint32_t c) {
    for (int i = 0;i < 8;i++) {
        if (special16[i] == c) return special8[i];
        if (special8[i] == c) return '?';
    }
    return (c > 0xFF || c == ',') ? '?' : c;                                        // (A comma would start the options)
}

void DOSFromUTF8(const char *text,char *name) {
    const uint8_t *p = (const uint8_t *)text;
    int size = 0;
    while (*p != 0 && size < DOS_NAME - 1) {
        uint32_t c = *p++;
        int more = (c >= 0xF0) ? 3 : (c >= 0xE0) ? 2 : (c >= 0xC0) ? 1 : 0;
        if (more != 0) c &= 0x3F >> more;
        while (more-- > 0 && (*p & 0xC0) == 0x80) c = (c << 6) | (*p++ & 0x3F);
        name[size++] = _FromUnicode(c);
    }
    name[size] = '\0';
}

/**
 * @brief      Add a name to a path, as UTF-8.
 *
 * @return     false if it is too long.
 */
static bool _Append(char *full,const char *name) {
    int size = strlen(full);
    if (size + 1 >= DOS_PATH) return false;
    full[size++] = '/';
    for (;*name != '\0';name++) {
        uint16_t c = (uint8_t)*name;
        for (int i = 0;i < 8;i++) if (special8[i] == c) { c = special16[i];break; }
        if (size + 4 >= DOS_PATH) return false;
        if (c < 0x80) full[size++] = c;
        else if (c < 0x800) { full[size++] = 0xC0 | (c >> 6);full[size++] = 0x80 | (c & 0x3F); }
        else { full[size++] = 0xE0 | (c >> 12);full[size++] = 0x80 | ((c >> 6) & 0x3F);full[size++] = 0x80 | (c & 0x3F); }
    }
    full[size] = '\0';
    return true;
}

static uint8_t _Lower(uint8_t c) {
    return ((c >= 'A' && c <= 'Z') || (c >= 0xC0 && c <= 0xDE && c != 0xD7)) ? c + 32 : c;
}

bool DOSHasWildcards(const char *name) { return strpbrk(name,"*?") != NULL; }

bool DOSMatches(const char *pattern,const char *name) {
    for (;;pattern++,name++) {
        if (*pattern == '*') return true;                                           // (Whatever comes after it)
        if (*pattern == '\0' || *name == '\0') return *pattern == *name;
        if (*pattern != '?' && _Lower(*pattern) != _Lower(*name)) return false;
    }
}

// *******************************************************************************************
//
//                                          Parsing
//
// *******************************************************************************************

const char *DOSSkipCommand(const char *p) {
    while (*p != '\0' && *p != '/' && *p != ':' && (*p < '0' || *p > '9')) p++;
    return p;
}

/**
 * @brief      Read a number, 0 if there isn't one.
 */
bool DOSParseNumber(const char **text,int *number) {
    *number = 0;
    for (;**text >= '0' && **text <= '9';(*text)++) {
        *number = *number * 10 + **text - '0';
        if (*number > 255) return false;
    }
    return true;
}

bool DOSParseName(char *text,DOSNAME *name) {
    char *colon = strchr(text,':');
    const char *path = "";
    name->drive = 0;name->path[0] = '\0';
    if (colon != NULL) { *colon = '\0';path = text;text = colon + 1; }
    snprintf(name->name,DOS_PATH,"%s",text);
    if (!DOSParseNumber(&path,&name->drive)) return false;
    if (*path == '\0') return true;
    const int size = strlen(path);
    if (size < 2 || path[0] != '/' || path[size - 1] != '/') name->drive = 0;       // A bad path is the same as none.
    else snprintf(name->path,DOS_PATH,"%s",path + 1);
    return true;
}

void DOSRemoveOptions(char *name) { name[strcspn(name,",")] = '\0'; }

// *******************************************************************************************
//
//                                      Finding things
//
// *******************************************************************************************

int DOSError(int32_t error) {
    switch(error) {
        case FSERR_BADNAME:     return DST_BADNAME;
        case FSERR_EXIST:       return DST_NOTFOUND;
        case FSERR_PROTECTED:
        case FSERR_DENIED:      return DST_PROTECTED;
        case FSERR_FOUND:       return DST_EXISTS;
        case FSERR_STORAGE:     return DST_NOTREADY;
        case FSERR_TOOMANY:     return DST_CHANNEL;
    }
    return (error >= 0) ? DST_OK : DST_DIRECTORY;
}

static bool _IsWanted(const FSOBJECTINFO *info,int what) {
    if (!(what & (info->isDirectory ? DOS_DIRECTORIES : DOS_FILES))) return false;
    return !((what & DOS_UNPROTECTED) && info->isProtected);
}

/**
 * @brief      Find something in a directory.
 *
 * @param      full  The directory. If found, it is added to this
 */
static int _FindIn(char *full,const char *pattern,int what,FSOBJECTINFO *info) {
    const int size = strlen(full);
    if (pattern[0] == '\0') return DST_NOTFOUND;
    if (!DOSHasWildcards(pattern)) {                                                // Much quicker
        if (!_Append(full,pattern)) { full[size] = '\0';return DST_BADNAME; }
        int32_t error = FSStatus(full,info);
        if (error == 0 && !_IsWanted(info,what)) error = FSERR_EXIST;
        if (error == 0) snprintf(full + size + 1,DOS_PATH - size - 1,"%s",info->name); else full[size] = '\0';
        return DOSError(error);
    }
    int32_t directory = FSOpenDirectory(size == 0 ? "/" : full);
    if (directory < 0) return DOSError(directory);
    int32_t error;
    bool found = false;
    while (!found && (error = FSReadDirectory(directory,info)) != FSERR_EOF) {
        char name[DOS_NAME];
        if (error == FSERR_BADNAME || error == FSERR_EXIST) continue;               // (Too long, or it has just gone)
        if (error != 0) break;
        if (strcmp(info->name,".") == 0 || strcmp(info->name,"..") == 0 || !_IsWanted(info,what)) continue;
        DOSFromUTF8(info->name,name);
        found = DOSMatches(pattern,name) && size + strlen(info->name) + 2 <= DOS_PATH;
    }
    FSCloseDirectory(directory);
    if (found) snprintf(full + size,DOS_PATH - size,"/%s",info->name);
    return found ? DST_OK : DST_NOTFOUND;
}

/**
 * @brief      Follow a path. Each part of it can have wildcards.
 */
int DOSFindDirectory(const char *path,char *full) {
    strcpy(full,(*path == '/') ? root : current);
    while (*path != '\0') {
        char part[DOS_PATH];
        const size_t size = strcspn(path,"/");
        FSOBJECTINFO info;
        memcpy(part,path,size);part[size] = '\0';
        path += size;path += strspn(path,"/");
        if (size == 0 || strcmp(part,".") == 0) continue;
        if (strcmp(part,"..") == 0) {
            if (DOSIsRoot(full)) return DST_NOTFOUND;
            *strrchr(full,'/') = '\0';
        } else {
            const int status = _FindIn(full,part,DOS_DIRECTORIES,&info);
            if (status != DST_OK) return status;
        }
    }
    return DST_OK;
}

/**
 * @brief      The directory a name is in, and the last part of it : a name can have a path in it too.
 */
static int _FindParent(const DOSNAME *name,char *full,char *last) {
    char path[DOS_PATH * 2];
    if (name->drive > 1) return DST_NOTREADY;                                       // There is only one.
    snprintf(path,sizeof(path),"%s%s",name->path,name->name);
    char *slash = strrchr(path,'/');
    snprintf(last,DOS_PATH,"%.255s",slash != NULL ? slash + 1 : path);
    if (slash == NULL) path[0] = '\0'; else slash[1] = '\0';
    return DOSFindDirectory(path,full);
}

int DOSFind(const DOSNAME *name,int what,char *full,FSOBJECTINFO *info) {
    char last[DOS_PATH];
    const int status = _FindParent(name,full,last);
    return (status != DST_OK) ? status : _FindIn(full,last,what,info);
}

/**
 * @brief      The whole name of something that isn't there yet.
 */
int DOSNewName(const DOSNAME *name,char *full) {
    char last[DOS_PATH];
    const int status = _FindParent(name,full,last);
    if (status != DST_OK) return status;
    if (last[0] == '\0' || strcmp(last,".") == 0 || strcmp(last,"..") == 0) return DST_BADNAME;
    return _Append(full,last) ? DST_OK : DST_BADNAME;
}

int DOSChangeDirectory(const DOSNAME *name) {
    char path[DOS_PATH * 2],full[DOS_PATH];
    if (name->drive > 1) return DST_NOTREADY;
    snprintf(path,sizeof(path),"%s%s",name->path,strcmp(name->name,"_") == 0 ? ".." : name->name); // (_ is the left arrow)
    const int status = DOSFindDirectory(path,full);
    if (status == DST_OK) strcpy(current,full);
    return status;
}
