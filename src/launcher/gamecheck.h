/* The game's files checked against the v2.25 game's, file by file (gamecheck.c) */
#ifndef BRR_GAMECHECK_H
#define BRR_GAMECHECK_H

#define BRR_CHECK_NAMES 8

struct brr_game_check {
    int total;                        /* the game's files */
    int present;                      /* of those, the ones in the folder */
    int wrong;                        /* missing or different */
    int listed;                       /* names below */
    char names[BRR_CHECK_NAMES][64];  /* the first ones missing or different */
};

/* called every few files, and at the end (done == total) */
typedef void (*brr_check_progress)(int done, int total, void *context);

void brr_check_game_files(const char *game_folder, struct brr_game_check *out, brr_check_progress progress,
                          void *context);

#endif
