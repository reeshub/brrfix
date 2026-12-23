/* The game's files checked against the v2.25 game, file by file (size and SHA-256), as Install
 * Game Files.ps1 checks them: once, before Big Red Launcher first starts (launcher.c,
 * confirm_game_files). The installer's rules: the 1996 installer's own files (DEFAULT.CFG,
 * DIG.INI, VIDEO.BAT, which the DOS sound set-up rewrites) only need to be there; a file that the
 * DOS patch or an earlier launcher changes is fine when its .ORI is the original (gamefiles.h's
 * GF_ORI); and WINRACE.EXE as launchers before 2026-11-15 corrected it in place is fine. Files
 * the game doesn't have (players' .CFG files, recordings, screenshots) are left alone. */
#include <windows.h>
#include <string.h>
#include "gamecheck.h"
#include "gamefiles.h"
#include "sha256.h"
#include "game.h"

/* a file's size and SHA-256; 0 if it isn't a file that can be read */
static int file_digest(const char *path, DWORD *size, uint8_t digest[32])
{
    static uint8_t buffer[65536];
    struct brr_sha256_state state;
    DWORD got, attributes = GetFileAttributesA(path);
    HANDLE f;
    if (attributes == 0xFFFFFFFFu || (attributes & FILE_ATTRIBUTE_DIRECTORY))
        return 0;
    f = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE)
        return 0;
    *size = GetFileSize(f, NULL);
    brr_sha256_init(&state);
    while (ReadFile(f, buffer, sizeof buffer, &got, NULL) && got)
        brr_sha256_update(&state, buffer, got);
    CloseHandle(f);
    brr_sha256_final(&state, digest);
    return 1;
}

static int is_record(DWORD size, const uint8_t digest[32], const struct game_file *file)
{
    char hex[65];
    brr_sha256_hex(digest, hex);
    return size == file->size && !memcmp(hex, file->sha256, 64);
}

void brr_check_game_files(const char *game_folder, struct brr_game_check *out, brr_check_progress progress,
                          void *context)
{
    char path[MAX_PATH + 64], *dot;
    uint8_t digest[32];
    int i;
    memset(out, 0, sizeof *out);
    out->total = GAME_FILE_COUNT;
    for (i = 0; i < GAME_FILE_COUNT; i++) {
        const struct game_file *file = &game_files[i];
        DWORD size, attributes;
        int fine = 0;
        if (progress && i % 16 == 0)
            progress(i, GAME_FILE_COUNT, context);
        wsprintfA(path, "%s\\%s", game_folder, file->name);
        attributes = GetFileAttributesA(path);
        if (attributes != 0xFFFFFFFFu && !(attributes & FILE_ATTRIBUTE_DIRECTORY)) {
            int read = !(file->flags & GF_INSTALLER) && file_digest(path, &size, digest);
            out->present++;
            fine = (file->flags & GF_INSTALLER) || (read && is_record(size, digest, file));
            if (!fine && read && !lstrcmpiA(file->name, "WINRACE.EXE")) {
                char hex[65];
                brr_sha256_hex(digest, hex);
                fine = size == GAME_EXE_SIZE && !lstrcmpiA(hex, GAME_EXE_CORRECTED_SHA256);
            }
            if (!fine && (file->flags & GF_ORI) && (dot = strrchr(path, '.')) != NULL) {
                lstrcpyA(dot, ".ORI");
                fine = file_digest(path, &size, digest) && is_record(size, digest, file);
            }
        }
        if (!fine) {
            if (out->listed < BRR_CHECK_NAMES)
                lstrcpynA(out->names[out->listed++], file->name, sizeof out->names[0]);
            out->wrong++;
        }
    }
    if (progress)
        progress(GAME_FILE_COUNT, GAME_FILE_COUNT, context);
}
