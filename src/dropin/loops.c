/* Sound effects' loop points, as the DOS version plays them ([sound] loop_points; the director,
 * 2026-12-15: a bugfix, for both experiences).
 *
 * The first four numbers of a vehicle's sound line (formats/sounds.md, "The six numbers") say
 * how a looping sound plays: n1, where its loop starts, and n2, where it ends (bytes into the
 * samples), n3 0 (loop until stopped) and n4, how it stops. The DOS version (RACING.EXE
 * sound_channel_play 0x398C0 and its end-of-buffer callback 0x397D4, over Miles) plays bytes 0
 * to n1 once (the start-up), then n1 to n2 for ever: a loop never plays the part after n2. When
 * the game stops a vehicle's loop (vehicle_sounds and sound_stop_vehicles call
 * sound_channel_stop 0x39A80), one with n4 = 0 and a start-up plays on to the end of its
 * start-up or of the pass under way, then ends (Miles' loop count 1, with the sample's second
 * buffer marked done by miles_init_sample 0x49FC0, ends it at that buffer's end); every other
 * loop is cut. The 1996 Windows version never reads n1, n2 or n4: sound_channel_play (0x4136BC)
 * loads the whole file into one static DirectSound buffer (ds_load_sample 0x42E9A8) and loops all
 * of it, start-up and wind-down included, and every stop cuts. 18 of the 749 samples loop part of
 * their file: most engines, the nitros and the water noises (sound-check).
 *
 * Site loop_load (sound_channel_play's call of ds_load_sample, thunks.asm brr_hook_loop_load)
 * gives a loop whose n1..n2 isn't the whole file a buffer laid out for it:
 *  - no start-up (n1 = 0): bytes 0 to n2, which DirectSound loops as before;
 *  - a start-up: B bytes, a whole number of loop lengths L = n2 - n1, holding the loop again and
 *    again with a pass starting at every multiple of L, except that the start-up sits just
 *    before the first multiple at or beyond n1 (k L). The buffer plays from k L - n1, so the
 *    start-up leads into the loop. Once the start-up has played, brr_loops_tick (each 70 Hz
 *    tick, hooks.c) writes the loop over it, and from then on the buffer is the loop alone. The
 *    loop runs at least a second at the sample's top rate (n5 + n6: an engine at full revs)
 *    before coming round to the start-up again, so a tick has time to do it.
 * Sites loop_stop_* (vehicle_sounds' six and sound_stop_vehicles' four calls of
 * sound_channel_stop, thunks.asm brr_hook_loop_stop) stop as DOS does: a laid-out loop with
 * n4 = 0 plays to the end of its start-up, or of the pass under way at DirectSound's write
 * cursor (the first byte still to be mixed), then silence; it plays on without looping, and the
 * tick stops it once that pass is over. The game's own stop still frees the channel and the
 * samples (DirectSound has its own copy); its DirectSound stop finds no buffer meanwhile. As in
 * DOS, the channel isn't idle until the sound ends. Site loop_cut (sound_stop_all's call, on a
 * level change; brr_hook_loop_cut) ends one still finishing, as DOS's sound_stop_all ends every
 * sample. Sounds that play once are left alone: DOS plays them whole too. */
#include "brrfix.h"

#define DS_READY (*(volatile uint8_t *)G_ds_ready)
/* IDirectSoundBuffer's methods, by vtable slot (dsound.h) */
#define DS_GET_POSITION 4
#define DS_GET_STATUS   9
#define DS_LOCK         11
#define DS_PLAY         12
#define DS_SET_POSITION 13
#define DS_STOP         18
#define DS_UNLOCK       19
#define DSBSTATUS_PLAYING 1u
#define METHOD(buffer, slot) ((*(void ***)(buffer))[slot])
typedef HRESULT (WINAPI *ds_position_fn)(void *self, DWORD *play, DWORD *write);
typedef HRESULT (WINAPI *ds_status_fn)(void *self, DWORD *status);
typedef HRESULT (WINAPI *ds_lock_fn)(void *self, DWORD offset, DWORD bytes, void **part1, DWORD *bytes1,
                                     void **part2, DWORD *bytes2, DWORD flags);
typedef HRESULT (WINAPI *ds_play_fn)(void *self, DWORD reserved, DWORD priority, DWORD flags);
typedef HRESULT (WINAPI *ds_set_position_fn)(void *self, DWORD position);
typedef HRESULT (WINAPI *ds_stop_fn)(void *self);
typedef HRESULT (WINAPI *ds_unlock_fn)(void *self, void *part1, DWORD bytes1, void *part2, DWORD bytes2);

#define SILENCE   0x80     /* 8-bit samples: the middle */
#define TOP_RATE  100000   /* DirectSound's highest frequency (DSBFREQUENCY_MAX) */
#define LOG_LOADS 32       /* laid-out loops logged with [log] log (then only with [debug] sound_log) */

static struct loop {
    void *buffer;          /* the channel's DirectSound buffer, laid out here (NULL: none) */
    uint8_t *loop;         /* a copy of the loop (n1..n2), until it is written over the start-up */
    uint32_t size;         /* B, a multiple of the loop's length */
    uint32_t start;        /* where the start-up begins: k L - n1 */
    uint32_t loop_start;   /* where it ends and the loop begins: k L */
    uint32_t length;       /* L */
    uint32_t guard;        /* 1/20 s at the sample's top rate: room round the cursors */
    uint32_t end;          /* stopping: where its last pass ends */
    int finishes;          /* n4 = 0: a stop lets the pass finish */
    int stopping;
    char name[9];
} loops[SOUND_CHANNELS_MAX];
static unsigned laid_out, overwritten, finished;

static void **channel_buffers(void)
{
    return cfg.sound_channels > 8 ? (void **)brr_ds_buffers : (void **)G_ds_buffers;
}

static int32_t read32(const uint8_t *p)
{
    return *(const int32_t *)p;  /* the descriptors' numbers aren't aligned */
}

static void forget(struct loop *l)
{
    if (l->loop)
        HeapFree(GetProcessHeap(), 0, l->loop);
    memset(l, 0, sizeof *l);
}

/* Bytes [from, from + bytes) of the buffer: each from the loop (once the start-up is played) or
 * silence (loop NULL) */
static int buffer_write(struct loop *l, uint32_t from, uint32_t bytes, const uint8_t *loop)
{
    void *part1 = NULL, *part2 = NULL;
    DWORD bytes1 = 0, bytes2 = 0, i;
    if (((ds_lock_fn)METHOD(l->buffer, DS_LOCK))(l->buffer, from, bytes, &part1, &bytes1, &part2, &bytes2, 0) != 0)
        return 0;
    for (i = 0; i < bytes1; i++)
        ((uint8_t *)part1)[i] = loop ? loop[(from + i) % l->length] : SILENCE;
    ((ds_unlock_fn)METHOD(l->buffer, DS_UNLOCK))(l->buffer, part1, bytes1, part2, bytes2);
    return 1;
}

/* With [debug] sound_log: the whole buffer is now the loop, every pass where it should be */
static void check_buffer(struct loop *l)
{
    void *part1 = NULL, *part2 = NULL;
    DWORD bytes1 = 0, bytes2 = 0, i, wrong = 0;
    if (((ds_lock_fn)METHOD(l->buffer, DS_LOCK))(l->buffer, 0, l->size, &part1, &bytes1, &part2, &bytes2, 0) != 0)
        return;
    for (i = 0; i < bytes1; i++)
        wrong += ((const uint8_t *)part1)[i] != l->loop[i % l->length];
    ((ds_unlock_fn)METHOD(l->buffer, DS_UNLOCK))(l->buffer, part1, 0, part2, 0);
    brr_log("loops: %s's buffer checked: %lu of %lu bytes the loop's, %lu not", l->name, (unsigned long)(bytes1 - wrong),
            (unsigned long)bytes1, (unsigned long)wrong);
}

/* The start-up, once played and with the cursors clear of it, becomes the loop */
static void overwrite_start_up(struct loop *l, DWORD play, DWORD write)
{
    uint32_t start_up = l->loop_start - l->start, way = l->size - start_up;  /* from its end round to its start */
    uint32_t played = (play + l->size - l->loop_start) % l->size, written = (write + l->size - l->loop_start) % l->size;
    if (played < l->guard || played + l->guard > way || written < l->guard || written + l->guard > way)
        return;
    if (!buffer_write(l, l->start, start_up, l->loop))
        return;
    overwritten++;
    if (cfg.debug_sound_log)
        check_buffer(l);
    HeapFree(GetProcessHeap(), 0, l->loop);
    l->loop = NULL;
}

/* Site loop_load (thunks.asm brr_hook_loop_load): sound_channel_play loading sample (its
 * descriptor) on the channel; data and length as the game would load them */
void __cdecl brr_loop_load(int channel, uint8_t *data, int32_t length, const uint8_t *sample)
{
    struct loop *l;
    int32_t n1, n2, top;
    uint32_t k, m, i;
    uint8_t *layout;
    if (channel < 0 || channel >= SOUND_CHANNELS_MAX) {
        GC_ds_load_sample((int16_t)channel, data, length);
        return;
    }
    l = &loops[channel];
    forget(l);
    n1 = read32(sample + 0x21);
    n2 = read32(sample + 0x25);
    if (!cfg.loop_points || !data || read32(sample + 0x29) != 0 || n1 < 0 || n2 <= n1 || n2 > length
        || (n1 == 0 && n2 == length)) {
        GC_ds_load_sample((int16_t)channel, data, length);  /* plays once, or loops the whole file */
        return;
    }
    lstrcpynA(l->name, (const char *)sample + 0x18, sizeof l->name);
    if (n1 == 0) {  /* the loop alone */
        if (laid_out++ < LOG_LOADS || cfg.debug_sound_log)
            brr_log("loops: %s on channel %d loops bytes 0-%ld of %ld", l->name, channel, (long)n2, (long)length);
        GC_ds_load_sample((int16_t)channel, data, n2);
        return;
    }
    top = read32(sample + 0x31) + (read32(sample + 0x35) > 0 ? read32(sample + 0x35) : 0);  /* revs reach 256 */
    if (top < 1000 || top > TOP_RATE)
        top = TOP_RATE;
    l->length = (uint32_t)(n2 - n1);
    k = ((uint32_t)n1 + l->length - 1) / l->length;
    m = ((uint32_t)n1 + (uint32_t)top + l->length - 1) / l->length;  /* a second's loop after the start-up */
    if (m < k + 1)
        m = k + 1;
    l->size = m * l->length;
    l->loop_start = k * l->length;
    l->start = l->loop_start - (uint32_t)n1;
    l->guard = (uint32_t)top / 20;
    l->finishes = read32(sample + 0x2D) == 0;
    l->loop = (uint8_t *)HeapAlloc(GetProcessHeap(), 0, l->length);
    layout = (uint8_t *)HeapAlloc(GetProcessHeap(), 0, l->size);
    if (!l->loop || !layout) {
        if (layout)
            HeapFree(GetProcessHeap(), 0, layout);
        forget(l);
        GC_ds_load_sample((int16_t)channel, data, length);
        return;
    }
    memcpy(l->loop, data + n1, l->length);
    for (i = 0; i < l->size; i += l->length)
        memcpy(layout + i, l->loop, l->length);
    memcpy(layout + l->start, data, (size_t)n1);
    GC_ds_load_sample((int16_t)channel, layout, (int32_t)l->size);  /* DirectSound copies it */
    HeapFree(GetProcessHeap(), 0, layout);
    l->buffer = DS_READY ? channel_buffers()[channel] : NULL;
    if (!l->buffer || ((ds_set_position_fn)METHOD(l->buffer, DS_SET_POSITION))(l->buffer, l->start) != 0) {
        brr_log("loops: %s on channel %d: no buffer to lay out (DirectSound not started?)", l->name, channel);
        forget(l);
        return;
    }
    if (laid_out++ < LOG_LOADS || cfg.debug_sound_log)
        brr_log("loops: %s on channel %d plays bytes 0-%ld once, then loops %ld-%ld (of %ld; buffer of %lu bytes, "
                "from %lu)%s", l->name, channel, (long)n1, (long)n1, (long)n2, (long)length, (unsigned long)l->size,
                (unsigned long)l->start, l->finishes ? "; a stop lets its pass finish" : "");
}

/* Each tick (hooks.c, the menus' tick, which runs on every screen): start-ups written over, and
 * stopping loops ended once their last pass is over */
void brr_loops_tick(void)
{
    void **buffers = channel_buffers();
    int i, n = cfg.sound_channels > 8 ? cfg.sound_channels : 8;
    if (!cfg.loop_points)
        return;
    for (i = 0; i < n; i++) {
        struct loop *l = &loops[i];
        DWORD status = 0, play = 0, write = 0;
        if (!l->buffer)
            continue;
        if (!DS_READY || buffers[i] != l->buffer) {  /* released, or the channel reused */
            forget(l);
            continue;
        }
        if (((ds_status_fn)METHOD(l->buffer, DS_GET_STATUS))(l->buffer, &status) != 0 || !(status & DSBSTATUS_PLAYING)
            || ((ds_position_fn)METHOD(l->buffer, DS_GET_POSITION))(l->buffer, &play, &write) != 0)
            continue;  /* not started, paused or over */
        if (l->loop && !l->stopping)
            overwrite_start_up(l, play, write);
        if (l->stopping && l->end + l->guard < l->size && play >= l->end + l->guard) {
            ((ds_stop_fn)METHOD(l->buffer, DS_STOP))(l->buffer);  /* only silence after its last pass */
            if (cfg.debug_sound_log)
                brr_log("loops: %s on channel %d over at %lu (its last pass ended at %lu)", l->name, i,
                        (unsigned long)play, (unsigned long)l->end);
            forget(l);
        }
    }
}

/* Sites loop_stop_* (thunks.asm brr_hook_loop_stop): the game stopping a vehicle's loop */
void __cdecl brr_loop_stop(int channel)
{
    void **buffers = channel_buffers();
    struct loop *l = channel >= 0 && channel < SOUND_CHANNELS_MAX ? &loops[channel] : NULL;
    DWORD status = 0, play = 0, write = 0;
    void *b;
    if (!l || !l->buffer || !l->finishes || l->stopping || !DS_READY || buffers[channel] != l->buffer
        || ((ds_status_fn)METHOD(l->buffer, DS_GET_STATUS))(l->buffer, &status) != 0 || !(status & DSBSTATUS_PLAYING)
        || ((ds_position_fn)METHOD(l->buffer, DS_GET_POSITION))(l->buffer, &play, &write) != 0) {
        GC_sound_channel_stop(channel);  /* cut, as DOS cuts these */
        return;
    }
    b = l->buffer;
    if (l->loop)
        overwrite_start_up(l, play, write);
    if (l->loop && write >= l->start && write < l->loop_start)
        l->end = l->loop_start;  /* still in its start-up: to its end */
    else if (write < play)
        l->end = l->size;  /* mixed round the buffer's end already: that pass ends there */
    else  /* the end of the pass under way (one just starting plays whole) */
        l->end = ((write > play ? write : write + 1) + l->length - 1) / l->length * l->length;
    if (l->end < l->size)
        buffer_write(l, l->end, l->size - l->end, NULL);
    ((ds_play_fn)METHOD(b, DS_PLAY))(b, 0, 0, 0);  /* on to the buffer's end, no more looping */
    l->stopping = 1;
    if (finished++ < LOG_LOADS || cfg.debug_sound_log)
        brr_log("loops: %s on channel %d stopped at %lu (write cursor %lu): it finishes its %s at %lu", l->name,
                channel, (unsigned long)play, (unsigned long)write, l->end == l->loop_start && l->loop ? "start-up" : "pass",
                (unsigned long)l->end);
    buffers[channel] = NULL;  /* the game frees the channel and its samples, and stops no buffer */
    GC_sound_channel_stop(channel);
    buffers[channel] = b;
}

/* Site loop_cut (thunks.asm brr_hook_loop_cut): sound_stop_all, on a level change */
void __cdecl brr_loop_cut(int channel)
{
    if (channel >= 0 && channel < SOUND_CHANNELS_MAX && loops[channel].buffer) {
        struct loop *l = &loops[channel];
        if (l->stopping && DS_READY && channel_buffers()[channel] == l->buffer)
            ((ds_stop_fn)METHOD(l->buffer, DS_STOP))(l->buffer);
        forget(l);
    }
    GC_sound_channel_stop(channel);
}

/* For the log at the end */
void brr_loops_summary(void)
{
    if (laid_out)
        brr_log("loops: %u loops laid out for their loop points, %u start-ups written over, %u stopped as DOS "
                "(their pass finished)", laid_out, overwritten, finished);
}
