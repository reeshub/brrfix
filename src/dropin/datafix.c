/* The launcher's Data tab: fixes to the game's own level files, for the Modern renderer, and
 * those marked for both renderers (Japan's hay bales and the cut courses, the director,
 * 2026-11-30) for the Original renderer and Windows 95, 98 and ME too.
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
 * folder), or the folder's short name. With the Original renderer only the fixes for both
 * renderers are made; without any, the game reads its own files, as in 1996. */
#include "brrfix.h"
#include <string.h>
#include "sha256.h"

#define DATA_ADD 0xFFFFFFFFu  /* an edit that adds its bytes at the file's end */
/* An edit at an offset of the file as the game shipped it: `removed` bytes there (checked
 * against `original` unless it's NULL: an insertion, whose bytes the file's SHA-256 checked)
 * replaced by `length` new ones. */
struct data_edit { uint32_t offset, length, removed; const uint8_t *original, *replacement; };
/* A file a fix changes, made from an entry of its own archive or (from_archive, from_file) */
struct data_file {
    int fix; const char *archive, *file, *from_archive, *from_file; uint32_t size; const char *sha256;
    uint32_t first, count;
};
/* Samples the game looks for in `level`'s folder, which the game's folder doesn't have, taken from `folder` */
struct data_folder { int fix; const char *level, *folder; };
#include "datafix.h"

#define FILE_COUNT (sizeof DATA_FILES / sizeof DATA_FILES[0])
#define LIST_MAX 65536u

char brr_data_list[MAX_PATH];
int brr_data_active;
int brr_data_gaps_everywhere;
static int fix_ready[DATA_FIX_COUNT];  /* on, and every file it changes in use */
int brr_data_courses_added;            /* courses the fixes in use add to the single race's list */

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

/* The same, for others (menunav's car select arrows, navwin.c): kept by the caller */
uint8_t *brr_archive_file(const char *archive, const char *name, uint32_t *size)
{
    return archive_file(archive, name, size);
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

static int same_file(const struct data_file *a, const struct data_file *b)
{
    return !strcmp(a->archive, b->archive) && !strcmp(a->file, b->file);
}

/* Fixes of one group are used together or not at all: each that's on leaves with any that failed */
/* on, and made with the renderer that runs: the Modern one makes them all, the Original only
 * those for both renderers */
static int fix_wanted(int fix)
{
    return data_fix_on(fix) && (brr_renderer_active || data_fix_both[fix]);
}

static void fail_groups(int *failed)
{
    int i, j;
    for (i = 0; i < DATA_FIX_COUNT; i++)
        if (failed[i] && fix_wanted(i))
            for (j = 0; j < DATA_FIX_COUNT; j++)
                if (data_fix_group[j] == data_fix_group[i] && fix_wanted(j) && !failed[j]) {
                    failed[j] = 1;
                    brr_log("data: %s left out with %s (they're used together)", data_fix_names[j], data_fix_names[i]);
                }
}

static int count_failed(const int *failed)
{
    int i, n = 0;
    for (i = 0; i < DATA_FIX_COUNT; i++)
        n += failed[i] != 0;
    return n;
}

void brr_data_prepare(void)
{
    char data_folder[MAX_PATH], prefix[MAX_PATH], path[MAX_PATH], name[16], hex[65], fixes[96];
    char *list = NULL;
    uint32_t list_used = 0, header_used, i, j, k, sizes[FILE_COUNT];
    int any = 0, made = 0, kept = 0, failed[DATA_FIX_COUNT], used_files[DATA_FIX_COUNT], attempt, before;
    uint8_t done[FILE_COUNT], *originals[FILE_COUNT];
    memset(failed, 0, sizeof failed);
    memset(used_files, 0, sizeof used_files);
    memset(done, 0, sizeof done);
    memset(originals, 0, sizeof originals);
    for (i = 0; i < DATA_FIX_COUNT; i++)
        any |= data_fix_on((int)i) != 0;
    if (!any)
        return;
    if (!brr_renderer_active) {
        for (i = 0, any = 0; i < DATA_FIX_COUNT; i++)
            any |= fix_wanted((int)i);
        brr_log("data: the Original renderer: only the fixes for both renderers (Japan's hay bales, the cut "
                "courses)%s", any ? "" : ", none of them on: the game reads its own files, as in 1996");
        if (!any)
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
    /* first every file each fix that's on needs, read and checked: a fix with any file missing
     * or not the one it was made for is left out whole (a course in the list without its laps
     * would stop the game) */
    for (i = 0; i < FILE_COUNT; i++) {
        const struct data_file *d = &DATA_FILES[i];
        const char *from_archive = d->from_archive ? d->from_archive : d->archive;
        const char *from_file = d->from_file ? d->from_file : d->file;
        int wanted = 0;
        if (done[i])
            continue;
        for (j = i; j < FILE_COUNT; j++)
            if (same_file(&DATA_FILES[j], d)) {
                done[j] = 1;
                wanted |= fix_wanted(DATA_FILES[j].fix) != 0;
            }
        if (!wanted)
            continue;
        originals[i] = archive_file(from_archive, from_file, &sizes[i]);
        if (!originals[i]) {
            brr_log("data: %s's %s can't be read from the game's folder", from_archive, from_file);
        } else {
            hash_hex(originals[i], sizes[i], hex);
            if (sizes[i] != d->size || strcmp(hex, d->sha256)) {
                brr_log("data: %s's %s isn't the file the fixes were made for (%lu bytes, SHA-256 %s; v2.25's is "
                        "%lu bytes, %s): left as it is", from_archive, from_file, (unsigned long)sizes[i], hex,
                        (unsigned long)d->size, d->sha256);
                release(originals[i]);
                originals[i] = NULL;
            }
        }
        if (!originals[i])
            for (j = i; j < FILE_COUNT; j++)
                if (same_file(&DATA_FILES[j], d) && fix_wanted(DATA_FILES[j].fix))
                    failed[DATA_FILES[j].fix] = 1;
    }
    /* then the copies; a fix that fails here takes its group with it, and the copies are made
     * again without them (a file two groups share, such as TOURN.TXT, mustn't keep its edits) */
    header_used = list_used;
    for (attempt = 0; attempt < DATA_FIX_COUNT + 1; attempt++) {
    fail_groups(failed);
    before = count_failed(failed);
    list_used = header_used;
    made = kept = 0;
    memset(used_files, 0, sizeof used_files);
    for (i = 0; i < FILE_COUNT; i++) {
        const struct data_file *d = &DATA_FILES[i];
        const uint8_t *original = originals[i];
        uint8_t *copy = NULL;
        uint32_t size = sizes[i], grow = 0, count = 0, n = 0, e, pos = 0, used = 0;
        struct { uint32_t edit; int fix; } *order = NULL;
        int bad = 0, result;
        if (!original)
            continue;
        fixes[0] = 0;
        for (j = i; j < FILE_COUNT; j++)  /* every fix's entry for this file */
            if (same_file(&DATA_FILES[j], d) && fix_wanted(DATA_FILES[j].fix) && !failed[DATA_FILES[j].fix]) {
                for (k = DATA_FILES[j].first; k < DATA_FILES[j].first + DATA_FILES[j].count; k++)
                    grow += DATA_EDITS[k].length;
                count += DATA_FILES[j].count;
                if (lstrlenA(fixes) + 24 < (int)sizeof fixes)
                    wsprintfA(fixes + lstrlenA(fixes), "%s%s", fixes[0] ? ", " : "", data_fix_names[DATA_FILES[j].fix]);
            }
        if (!fixes[0])
            continue;  /* only fixes left out (above) */
        copy = alloc(size + grow);
        order = alloc(count * sizeof *order);
        bad = !copy || !order;
        /* the edits in the order they're made: by offset (the additions at the end last),
         * insertions before a replacement at the same place, otherwise the fixes' order */
        for (j = i; j < FILE_COUNT && !bad; j++)
            if (same_file(&DATA_FILES[j], d) && fix_wanted(DATA_FILES[j].fix) && !failed[DATA_FILES[j].fix])
                for (k = DATA_FILES[j].first; k < DATA_FILES[j].first + DATA_FILES[j].count; k++) {
                    const struct data_edit *x = &DATA_EDITS[k];
                    for (e = n; e > 0; e--) {
                        const struct data_edit *y = &DATA_EDITS[order[e - 1].edit];
                        if (y->offset < x->offset || (y->offset == x->offset && (!y->original || x->original)))
                            break;
                        order[e] = order[e - 1];
                    }
                    order[e].edit = k;
                    order[e].fix = DATA_FILES[j].fix;
                    n++;
                }
        for (e = 0; e < n && !bad; e++) {
            const struct data_edit *x = &DATA_EDITS[order[e].edit];
            if (x->offset == DATA_ADD)
                break;
            if (x->offset < pos || x->offset + x->removed > size) {
                brr_log("data: %s's %s: %s's edit at +0x%lX overlaps another or is past the file's end: %s skipped",
                        d->archive, d->file, data_fix_names[order[e].fix], (unsigned long)x->offset, fixes);
                bad = 1;
            } else if (x->original && memcmp(original + x->offset, x->original, x->length)) {
                brr_log("data: %s's %s: %s's edit at +0x%lX doesn't find its old value: %s skipped", d->archive,
                        d->file, data_fix_names[order[e].fix], (unsigned long)x->offset, fixes);
                bad = 1;
            } else {
                memcpy(copy + used, original + pos, x->offset - pos);
                used += x->offset - pos;
                memcpy(copy + used, x->replacement, x->length);
                used += x->length;
                pos = x->offset + x->removed;
            }
        }
        if (!bad) {
            memcpy(copy + used, original + pos, size - pos);
            used += size - pos;
            for (; e < n; e++) {
                memcpy(copy + used, DATA_EDITS[order[e].edit].replacement, DATA_EDITS[order[e].edit].length);
                used += DATA_EDITS[order[e].edit].length;
            }
            stem(d->archive, name, sizeof name);
            wsprintfA(path, "%s%s", data_folder, name);
            CreateDirectoryA(path, NULL);
            wsprintfA(path, "%s%s\\%s", data_folder, name, d->file);
            hash_hex(copy, used, hex);
            result = write_copy(path, copy, used, hex);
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
                        result == 2 ? (n ? "copied and corrected" : "copied") : "copy kept, already made", fixes,
                        (unsigned long)n, (unsigned long)used, hex);
            }
        }
        for (j = i; j < FILE_COUNT; j++)
            if (same_file(&DATA_FILES[j], d) && fix_wanted(DATA_FILES[j].fix) && !failed[DATA_FILES[j].fix])
                used_files[DATA_FILES[j].fix] += !bad;
        for (j = i; j < FILE_COUNT && bad; j++)
            if (same_file(&DATA_FILES[j], d) && fix_wanted(DATA_FILES[j].fix))
                failed[DATA_FILES[j].fix] = 1;
        release(order);
        release(copy);
    }
    fail_groups(failed);
    if (count_failed(failed) == before)
        break;
    }
    for (i = 0; i < FILE_COUNT; i++)
        release(originals[i]);
    if (made + kept) {
        wsprintfA(brr_data_list, "%sPATCHES.TXT", data_folder);
        hash_hex(list, list_used, hex);
        if (write_copy(brr_data_list, (const uint8_t *)list, list_used, hex)) {
            brr_data_active = 1;
            for (i = 0; i < DATA_FIX_COUNT; i++)
                if (!strcmp(data_fix_names[i], "close_gaps"))
                    brr_data_gaps_everywhere = fix_wanted((int)i) && used_files[i] && !failed[i];
        } else {
            brr_log("data: %s couldn't be written: the Data tab's fixes are off", brr_data_list);
        }
    }
    for (i = 0; i < DATA_FIX_COUNT; i++)
        if (fix_wanted((int)i)) {
            fix_ready[i] = brr_data_active && !failed[i];
            brr_log("data: %s: %s", data_fix_names[i], fix_ready[i] ? "in use" : "off: a file it needs is missing, "
                    "isn't the one it was made for, or couldn't be written (above)");
            if (fix_ready[i] && used_files[i] == 0)
                fix_ready[i] = 0;
            if (fix_ready[i])
                brr_data_courses_added += data_fix_courses[i];
        }
    if (brr_data_courses_added)
        brr_log("data: %d course(s) added to the single race's list; the attract demo picks from the others "
                "(site demo_courses)", brr_data_courses_added);
    if (brr_data_active)
        brr_log("data: %d copies made, %d kept; the game reads them through %s (paths from the game's folder: %s)%s",
                made, kept, brr_data_list, prefix,
                brr_data_gaps_everywhere ? "; close_gaps' copies place the level pieces, so the renderer "
                                           "doesn't move them for drawing (site scenery_snap)" : "");
    release(list);
}

/* sound_sample_load's path for file_load_direct (site sample_folder; the samples are loose files
 * the game's own patch list can't redirect): "LEVEL\NAME.WAV" for a level folder a fix sends
 * elsewhere becomes "FOLDER\NAME.WAV". */
const char *brr_data_sample_path(const char *path)
{
    static char moved[MAX_PATH];
    static uint8_t said[DATA_FOLDER_COUNT + 1];
    char start[16];
    int i, n;
    if (!path)
        return path;
    for (i = 0; i < DATA_FOLDER_COUNT; i++) {
        const struct data_folder *f = &DATA_FOLDERS[i];
        n = lstrlenA(f->level);
        if (!fix_ready[f->fix] || n >= (int)sizeof start || lstrlenA(path) <= n || path[n] != '\\'
            || lstrlenA(path) + lstrlenA(f->folder) >= (int)sizeof moved)
            continue;
        lstrcpynA(start, path, n + 1);
        if (lstrcmpiA(start, f->level))
            continue;
        wsprintfA(moved, "%s%s", f->folder, path + n);
        if (!said[i]) {
            said[i] = 1;
            brr_log("data: %s: the samples the game looks for in %s\\ come from %s\\ (%s)", data_fix_names[f->fix],
                    f->level, f->folder, moved);
        }
        return moved;
    }
    return path;
}

/* hair_colours (sites head_slot_race, head_slot_preview and head_slot_jeep; thunks.asm): a driver's
 * head is shape slot first + driver, the six TEAMS.TEA heads, the red ones; with the fix in use,
 * TEAMS.TXT also loads Derek's (driver 0) other five colours into slots 6-10 and Georgio's
 * (driver 3) into 11-15 (data_fixes.py, hair_colours), so for colours 1-5 those are taken, once
 * the model there is the one expected (the model cache's name, HEAD1n or HEAD4n): anything else
 * keeps the game's red head */
int __cdecl brr_head_slot(int32_t first, int32_t driver, int32_t colour)
{
    static int fix = -2;
    static uint8_t logged[2][6];
    int32_t slot = first + driver, alt;
    const char *name;
    int who;
    if (fix == -2) {
        int i;
        for (fix = -1, i = 0; i < DATA_FIX_COUNT; i++)
            if (strcmp(data_fix_names[i], "hair_colours") == 0)
                fix = i;
    }
    if (fix < 0 || !fix_ready[fix] || (driver != 0 && driver != 3) || colour < 1 || colour > 5)
        return slot;
    who = driver == 3;
    alt = first + 6 + 5 * who + colour - 1;
    if (alt < 0 || alt >= 200)
        return slot;
    name = brr_model_name(((void *const *)G_shape_table)[alt]);
    if (strncmp(name, who ? "HEAD4" : "HEAD1", 5) != 0 || name[5] != '1' + colour || (name[6] && name[6] != '.')) {
        if (!logged[who][colour]++)
            brr_log("hair colours: slot %ld is %s, not %s's head for colour %ld: the red one kept", (long)alt, name,
                    who ? "Georgio" : "Derek", (long)colour);
        return slot;
    }
    if (!logged[who][colour]++)
        brr_log("hair colours: %s for %s, colour %ld (slot %ld)", name, who ? "Georgio" : "Derek", (long)colour, (long)alt);
    return alt;
}
