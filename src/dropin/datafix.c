/* The launcher's Data tab: fixes to the game's own level files, for the Modern renderer.
 *
 * Each fix ([data] in BRRFIX.INI; data/dropin-data.json, made into datafix.h by dropin-build)
 * changes a few files inside the game's archives: a level's MAP.DAT (where its objects stand)
 * or MAP.GRP (the zones the game finds them by). At start-up, before patching, each file a fix
 * that's on needs is read from the player's own archive in the game's folder, checked against
 * the size and SHA-256 it was made for (any other version is left alone, and logged), changed
 * (each edit's old bytes checked first) and written to the Data folder beside PATCH.DLL, where
 * the copy is checked by SHA-256 again (an unchanged copy is kept, not written again). The
 * player's files are never changed.
 *
 * The game reads the copies through its own mechanism (file_patch_lookup 0x4119C0): a patch
 * list, PATCHES.TXT unless -PATCH names another, whose lines "ARCHIVE FILE PATH" make it read
 * PATH whenever it asks for FILE while ARCHIVE is open. Its name's pointer (patch_file_name,
 * site data_patch_list) is set to the Data folder's own list, which also carries the lines of
 * a PATCHES.TXT in the game's folder, if there is one, first. The list splits its lines at
 * spaces, so PATH is relative to the game's folder (..\Data\ when it is the launcher's Game
 * folder), or the folder's short name. With the Original renderer none of this happens: the
 * game reads its own files, as in 1996. */
#include "brrfix.h"
#include <string.h>
#include "sha256.h"

#define DATA_ADD 0xFFFFFFFFu  /* an edit that adds its bytes at the file's end */
struct data_edit { uint32_t offset, length; const uint8_t *original, *replacement; };
struct data_file {
    int fix; const char *archive, *file; uint32_t size; const char *sha256; uint32_t first, count;
};
#include "datafix.h"

#define FILE_COUNT (sizeof DATA_FILES / sizeof DATA_FILES[0])
#define LIST_MAX 65536u

char brr_data_list[MAX_PATH];
int brr_data_active;
int brr_data_gaps_everywhere;

static void *alloc(uint32_t size) { return HeapAlloc(GetProcessHeap(), 0, size ? size : 1); }
static void release(void *p) { if (p) HeapFree(GetProcessHeap(), 0, p); }
static uint32_t le32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }

/* An archive entry's bytes unpacked (scripts/wap.py; the game's wap_unpack 0x42A614): methods 0
 * stored, 1 run-length, 2-5 LZSS with a 4,096 to 512-byte window starting at position 1 */
static int unpack(int method, const uint8_t *in, uint32_t in_size, uint8_t *out, uint32_t size)
{
    uint32_t i = 0, n = 0;
    if (method == 0) {
        if (in_size < size)
            return 0;
        memcpy(out, in, size);
        return 1;
    }
    if (method == 1) {
        while (n < size && i + 1 < in_size) {
            uint32_t control = in[i], count;
            if (control < 0x80) {
                count = control + 1;
                if (i + 1 + count > in_size || n + count > size)
                    return 0;
                memcpy(out + n, in + i + 1, count);
                i += 1 + count;
            } else {
                count = control - 0x7D;
                if (n + count > size)
                    return 0;
                memset(out + n, in[i + 1], count);
                i += 2;
            }
            n += count;
        }
        return n == size;
    }
    if (method >= 2 && method <= 5) {
        static uint8_t window[4096];
        uint32_t bits = 14 - (uint32_t)method, mask = (1u << bits) - 1, at = 1, flags = 0, flag = 0;
        memset(window, 0, sizeof window);
        while (n < size) {
            if (!flag) {
                if (i >= in_size)
                    return 0;
                flags = in[i++];
                flag = 1;
            }
            if (flags & flag) {
                if (i >= in_size)
                    return 0;
                out[n++] = window[at] = in[i++];
                at = (at + 1) & mask;
            } else {
                uint32_t word, source, count;
                if (i + 1 >= in_size)
                    return 0;
                word = in[i] | in[i + 1] << 8;
                i += 2;
                source = word & mask;
                for (count = (word >> bits) + 2; count && n < size; count--) {
                    out[n++] = window[at] = window[source];
                    at = (at + 1) & mask;
                    source = (source + 1) & mask;
                }
            }
            flag = (flag << 1) & 0xFF;
        }
        return 1;
    }
    return 0;
}

/* One file from an archive in the game's folder: each entry is a NUL-terminated name, the
 * packed and unpacked sizes, a method byte and the packed bytes; an empty name ends it.
 * Returns its unpacked bytes (size in *size), or NULL. */
static uint8_t *archive_file(const char *archive, const char *name, uint32_t *size)
{
    HANDLE f = CreateFileA(archive, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    uint8_t head[80], *packed = NULL, *out = NULL;
    DWORD got, at = 0;
    if (f == INVALID_HANDLE_VALUE)
        return NULL;
    for (;;) {
        uint32_t end, packed_size, unpacked_size;
        if (SetFilePointer(f, at, NULL, FILE_BEGIN) == 0xFFFFFFFFu || !ReadFile(f, head, sizeof head, &got, NULL))
            break;
        for (end = 0; end < got && head[end]; end++)
            ;
        if (end == 0 || end + 10 > got)
            break;
        packed_size = le32(head + end + 1);
        unpacked_size = le32(head + end + 5);
        if (!lstrcmpiA((const char *)head, name)) {
            packed = alloc(packed_size);
            out = alloc(unpacked_size);
            if (packed && out && SetFilePointer(f, at + end + 10, NULL, FILE_BEGIN) != 0xFFFFFFFFu
                && ReadFile(f, packed, packed_size, &got, NULL) && got == packed_size
                && unpack(head[end + 9], packed, packed_size, out, unpacked_size)) {
                *size = unpacked_size;
            } else {
                release(out);
                out = NULL;
            }
            break;
        }
        at += end + 10 + packed_size;
    }
    release(packed);
    CloseHandle(f);
    return out;
}

static void hash_hex(const void *data, uint32_t size, char out[65])
{
    uint8_t digest[32];
    brr_sha256(data, size, digest);
    brr_sha256_hex(digest, out);
}

/* The copy as it should be: kept if it already is, otherwise written and read back.
 * 1 kept, 2 made, 0 failed. */
static int write_copy(const char *path, const uint8_t *data, uint32_t size, const char *sha)
{
    char hex[65];
    DWORD got = 0;
    uint32_t old_size;
    uint8_t *old;
    int result = 0, pass;
    for (pass = 0; pass < 2; pass++) {
        HANDLE f = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
        if (f != INVALID_HANDLE_VALUE) {
            old_size = GetFileSize(f, NULL);
            old = old_size == size ? alloc(size) : NULL;
            if (old && ReadFile(f, old, size, &got, NULL) && got == size) {
                hash_hex(old, size, hex);
                if (!strcmp(hex, sha))
                    result = pass ? 2 : 1;
            }
            release(old);
            CloseHandle(f);
        }
        if (result || pass)
            break;
        f = CreateFileA(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
        if (f == INVALID_HANDLE_VALUE)
            break;
        if (!WriteFile(f, data, size, &got, NULL) || got != size) {
            CloseHandle(f);
            break;
        }
        CloseHandle(f);
    }
    return result;
}

/* "DIRT1.LEV" -> "DIRT1" */
static void stem(const char *archive, char *out, int size)
{
    int n = 0;
    while (archive[n] && archive[n] != '.' && n < size - 1) {
        out[n] = archive[n];
        n++;
    }
    out[n] = 0;
}

/* How the list names the Data folder, as the game (in its own folder) opens it, with no spaces:
 * relative from the launcher's Game folder, or its full or short name. 0 if there's none. */
static int folder_for_game(const char *data_folder, char *out, int size)
{
    char game[MAX_PATH], start[MAX_PATH], *slash;
    int n = (int)GetCurrentDirectoryA(sizeof game, game);
    if (n > 0 && n < (int)sizeof game) {
        if (game[n - 1] == '\\')
            game[--n] = 0;
        slash = strrchr(game, '\\');
        if (slash) {
            slash[1] = 0;  /* the game's folder's parent, with its backslash */
            n = lstrlenA(game);
            lstrcpynA(start, data_folder, n + 1 < (int)sizeof start ? n + 1 : (int)sizeof start);
            if (!lstrcmpiA(start, game)) {
                wsprintfA(out, "..\\%s", data_folder + n);
                if (!strchr(out, ' '))
                    return 1;
            }
        }
    }
    if (!strchr(data_folder, ' ')) {
        lstrcpynA(out, data_folder, size);
        return 1;
    }
    n = (int)GetShortPathNameA(data_folder, out, (DWORD)size);
    return n > 0 && n < size && !strchr(out, ' ');
}

void brr_data_prepare(void)
{
    char data_folder[MAX_PATH], prefix[MAX_PATH], path[MAX_PATH], name[16], hex[65], fixes[96];
    char *list = NULL;
    uint32_t list_used = 0, i, j, k;
    int any = 0, made = 0, kept = 0, failed[DATA_FIX_COUNT], used_files[DATA_FIX_COUNT];
    uint8_t done[FILE_COUNT];
    memset(failed, 0, sizeof failed);
    memset(used_files, 0, sizeof used_files);
    memset(done, 0, sizeof done);
    for (i = 0; i < DATA_FIX_COUNT; i++)
        any |= data_fix_on((int)i) != 0;
    if (!any)
        return;
    if (!brr_renderer_active) {
        brr_log("data: the Data tab's fixes are the Modern renderer's: the game reads its own files, as in 1996");
        return;
    }
    brr_path_beside_dll(data_folder, sizeof data_folder, "Data\\");
    CreateDirectoryA(data_folder, NULL);
    if (!folder_for_game(data_folder, prefix, sizeof prefix)) {
        brr_log("data: the Data folder's path (%s) has spaces, and the game's folder isn't the launcher's Game "
                "folder: the game can't be shown the copies, so the Data tab's fixes are off", data_folder);
        return;
    }
    list = alloc(LIST_MAX);
    if (!list)
        return;
    list_used = (uint32_t)wsprintfA(list, "; Big Red Launcher's Data tab: the game reads these copies instead of "
                                          "the files in its archives\r\n");
    {   /* a patch list the player keeps in the game's folder goes first, as the game read it */
        HANDLE f = CreateFileA("PATCHES.TXT", GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
        if (f != INVALID_HANDLE_VALUE) {
            DWORD got = 0;
            if (ReadFile(f, list + list_used, LIST_MAX / 2, &got, NULL) && got) {
                list_used += got;
                list_used += (uint32_t)wsprintfA(list + list_used, "\r\n");
                brr_log("data: the game's own PATCHES.TXT (%lu bytes) is kept, at the list's start", (unsigned long)got);
            }
            CloseHandle(f);
        }
    }
    for (i = 0; i < FILE_COUNT; i++) {
        const struct data_file *d = &DATA_FILES[i];
        uint8_t *original, *copy = NULL;
        uint32_t size = 0, added = 0, edits = 0;
        int wanted = 0, bad = 0, result;
        if (done[i])
            continue;
        fixes[0] = 0;
        for (j = i; j < FILE_COUNT; j++)  /* every fix's entry for this file */
            if (!strcmp(DATA_FILES[j].archive, d->archive) && !strcmp(DATA_FILES[j].file, d->file)) {
                done[j] = 1;
                if (data_fix_on(DATA_FILES[j].fix)) {
                    wanted = 1;
                    for (k = DATA_FILES[j].first; k < DATA_FILES[j].first + DATA_FILES[j].count; k++)
                        if (DATA_EDITS[k].offset == DATA_ADD)
                            added += DATA_EDITS[k].length;
                    if (lstrlenA(fixes) + 24 < (int)sizeof fixes)
                        wsprintfA(fixes + lstrlenA(fixes), "%s%s", fixes[0] ? ", " : "", data_fix_names[DATA_FILES[j].fix]);
                }
            }
        if (!wanted)
            continue;
        original = archive_file(d->archive, d->file, &size);
        if (!original) {
            brr_log("data: %s's %s can't be read from the game's folder: %s skipped", d->archive, d->file, fixes);
            bad = 1;
        } else {
            hash_hex(original, size, hex);
            if (size != d->size || strcmp(hex, d->sha256)) {
                brr_log("data: %s's %s isn't the file the fixes were made for (%lu bytes, SHA-256 %s; v2.25's is "
                        "%lu bytes, %s): left as it is, %s skipped", d->archive, d->file, (unsigned long)size, hex,
                        (unsigned long)d->size, d->sha256, fixes);
                bad = 1;
            }
        }
        if (!bad) {
            copy = alloc(size + added);
            bad = !copy;
            if (copy)
                memcpy(copy, original, size);
        }
        for (j = i; j < FILE_COUNT && !bad; j++) {
            const struct data_file *e = &DATA_FILES[j];
            if (strcmp(e->archive, d->archive) || strcmp(e->file, d->file) || !data_fix_on(e->fix))
                continue;
            for (k = e->first; k < e->first + e->count && !bad; k++) {
                const struct data_edit *x = &DATA_EDITS[k];
                if (x->offset == DATA_ADD) {
                    memcpy(copy + size, x->replacement, x->length);
                    size += x->length;
                } else if (x->offset + x->length > size || memcmp(copy + x->offset, x->original, x->length)) {
                    brr_log("data: %s's %s: %s's edit at +0x%lX doesn't find its old value: %s skipped", d->archive,
                            d->file, data_fix_names[e->fix], (unsigned long)x->offset, fixes);
                    bad = 1;
                } else {
                    memcpy(copy + x->offset, x->replacement, x->length);
                }
                edits++;
            }
        }
        if (!bad) {
            stem(d->archive, name, sizeof name);
            wsprintfA(path, "%s%s", data_folder, name);
            CreateDirectoryA(path, NULL);
            wsprintfA(path, "%s%s\\%s", data_folder, name, d->file);
            hash_hex(copy, size, hex);
            result = write_copy(path, copy, size, hex);
            if (!result) {
                brr_log("data: %s couldn't be written: %s skipped", path, fixes);
                bad = 1;
            } else {
                made += result == 2;
                kept += result == 1;
                if (list_used + 3 * MAX_PATH < LIST_MAX)
                    list_used += (uint32_t)wsprintfA(list + list_used, "%s %s %s%s\\%s\r\n", d->archive, d->file,
                                                     prefix, name, d->file);
                brr_log("data: %s's %s %s (%s: %lu edits; %lu bytes, SHA-256 %s)", d->archive, d->file,
                        result == 2 ? "copied and corrected" : "copy kept, already corrected", fixes,
                        (unsigned long)edits, (unsigned long)size, hex);
            }
        }
        for (j = i; j < FILE_COUNT; j++)
            if (!strcmp(DATA_FILES[j].archive, d->archive) && !strcmp(DATA_FILES[j].file, d->file)
                && data_fix_on(DATA_FILES[j].fix)) {
                failed[DATA_FILES[j].fix] += bad;
                used_files[DATA_FILES[j].fix] += !bad;
            }
        release(original);
        release(copy);
    }
    if (made + kept) {
        wsprintfA(brr_data_list, "%sPATCHES.TXT", data_folder);
        hash_hex(list, list_used, hex);
        if (write_copy(brr_data_list, (const uint8_t *)list, list_used, hex)) {
            brr_data_active = 1;
            for (i = 0; i < DATA_FIX_COUNT; i++)
                if (!strcmp(data_fix_names[i], "close_gaps"))
                    brr_data_gaps_everywhere = data_fix_on((int)i) && used_files[i] && !failed[i];
        } else {
            brr_log("data: %s couldn't be written: the Data tab's fixes are off", brr_data_list);
        }
    }
    for (i = 0; i < DATA_FIX_COUNT; i++)
        if (data_fix_on((int)i))
            brr_log("data: %s: %d file(s) in use%s", data_fix_names[i], brr_data_active ? used_files[i] : 0,
                    failed[i] ? ", some skipped (above)" : "");
    if (brr_data_active)
        brr_log("data: %d copies made, %d kept; the game reads them through %s (paths from the game's folder: %s)%s",
                made, kept, brr_data_list, prefix,
                brr_data_gaps_everywhere ? "; close_gaps' copies place the level pieces, so the renderer "
                                           "doesn't move them for drawing (site scenery_snap)" : "");
    release(list);
}
