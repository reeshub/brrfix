/* Distant vehicles quieter ([sound] distance_volume; the director, 2026-11-16).
 *
 * The game already fades a vehicle's sounds with its distance from the camera: vehicle_sounds
 * (0x415EE0) gives them 256 x (8,192 - distance) / 7,392 of their volume (full within about
 * 1.6 squares, nothing beyond 16), and every sound is scaled by the effects volume (0x44B740)
 * to 0-127. But on Windows ds_set_volume (0x42EBE4) hands DirectSound the byte table at
 * 0x44C058, -110 at 0 up to 0 at 127: a proper loudness curve (half the volume -15, a quarter
 * -32, about 2.5 to a decibel), whereas IDirectSoundBuffer::SetVolume counts hundredths of a
 * decibel. So every sound plays within 1.1 dB of full: the fade, the effects volume option and
 * the quieter knocks can't be heard. Site ds_volume_curve reads brr_ds_volumes instead: the
 * same curve in hundredths of a decibel (20 log10 of volume / 127; 0 silent), as the DOS
 * version's Miles sound library gets a 0-127 volume.
 *
 * Only 3 vehicles' engines play at once, and sound_update_vehicles (0x416520) gathered the
 * other vehicles' sounds lowest vehicle number first, so a far truck could hold an engine's
 * place while a near one was silent. Site sound_nearest_first makes it nearest first
 * (thunks.asm, brr_hook_sound_nearest). Every vehicle is still gathered once, so the game's
 * random numbers (vehicle_sounds calls rand, which the physics shares) are drawn the same
 * number of times: the physics is unchanged.
 *
 * Stereo ([sound] stereo_pan): each vehicle's sounds are panned by the sine of its bearing from
 * the camera (sound_update_vehicles: -128 to 127, right positive), and ds_set_pan (0x42EC8C)
 * scaled that straight to DirectSound's -10,000 to 10,000, which is the far speaker's
 * attenuation in hundredths of a decibel: a truck 30 degrees to one side was 50 dB down on the
 * other speaker, all but hard-panned. Site ds_pan_curve gives DirectSound a balance instead:
 * the far speaker's level falls in proportion (pan 64, half: -6 dB; 127: silent), as the DOS
 * version's Miles pans.
 *
 * 16 or 32 channels ([sound] channels; 32 by default, the director 2026-11-16): the game mixes
 * its effects on 8 DirectSound buffers and gathers at most 8 requests an update; one busy truck
 * (four loops and four events) could fill them all. Its channel tables move to the arrays below,
 * with the same layout for N channels and N requests, and every loop, bound and limit follows
 * (116 sites "snd@ADDRESS:RULE", the rule a formula of N, from a census checked against the
 * executable's own relocation table: work/logs/sound-channels/, KNOWLEDGE "Sound"); every
 * vehicle's engine may play (the game allowed 3). They're patched as the DLL loads, before the
 * game starts DirectSound. */
#include "brrfix.h"
#include <math.h>

int32_t brr_ds_volumes[128];
/* 16 or 32 channels: the game's tables (0x452960 keep, 0x452980 data, 0x4529A0 busy, 0x4543F0
 * requests, 0x4544C8 channels, 0x52F240 DirectSound buffers), long enough for 32 */
int32_t brr_snd_keep[SOUND_CHANNELS_MAX], brr_snd_data[SOUND_CHANNELS_MAX], brr_snd_busy[SOUND_CHANNELS_MAX];
uint8_t brr_snd_requests[SOUND_CHANNELS_MAX * 0x1B], brr_snd_channels[SOUND_CHANNELS_MAX * 0x1B];
void *brr_ds_buffers[SOUND_CHANNELS_MAX];
int32_t brr_ds_pans[255];          /* pan -127..127 at [pan + 127]: DirectSound's pan */
int brr_sound_debug_on;            /* [log] log or [debug] sound_log: thunks.asm calls brr_sound_debug */

void brr_sound_setup(void)
{
    int v;
    brr_ds_volumes[0] = -10000;  /* DSBVOLUME_MIN: silent */
    for (v = 1; v < 128; v++)
        brr_ds_volumes[v] = (int32_t)floor(2000.0 * log10(v / 127.0) + 0.5);
    for (v = 0; v < 255; v++) {
        int pan = v - 127, a = 127 - (pan < 0 ? -pan : pan);
        int32_t hundredths = a <= 0 ? 10000 : (int32_t)floor(-2000.0 * log10(a / 127.0) + 0.5);
        if (hundredths > 10000)
            hundredths = 10000;
        brr_ds_pans[v] = pan < 0 ? -hundredths : hundredths;
    }
    brr_sound_debug_on = cfg.debug_sound_log || cfg.log;
    if (cfg.stereo_pan)
        brr_log("sound: stereo as a balance (pan 32 = %ld, 64 = %ld, 96 = %ld hundredths of a dB on the far speaker; "
                "the game's own: 2520, 5039, 7559)", (long)brr_ds_pans[127 + 32], (long)brr_ds_pans[127 + 64],
                (long)brr_ds_pans[127 + 96]);
    if (cfg.distance_volume)
        brr_log("sound: effects at their full volume range (1 = %ld, 32 = %ld, 64 = %ld hundredths of a dB; "
                "the game's table only reached -110), vehicles gathered nearest first",
                (long)brr_ds_volumes[1], (long)brr_ds_volumes[32], (long)brr_ds_volumes[64]);
}

/* The channels in use: how many, the DirectSound buffers made, and each channel's owner and kind
 * as two digits ("-." free) */
static int channel_use(int *made, char *kinds)
{
    const uint8_t *channels = cfg.sound_channels > 8 ? (const uint8_t *)brr_snd_channels : (const uint8_t *)G_sound_channels;
    void *const *buffers = cfg.sound_channels > 8 ? (void *const *)brr_ds_buffers : (void *const *)G_ds_buffers;
    int busy = 0, n = cfg.sound_channels, i;
    *made = 0;
    for (i = 0; i < n; i++) {
        busy += channels[i * 0x1B] != 0xFF;
        *made += buffers[i] != NULL;
        kinds[i * 2] = channels[i * 0x1B] == 0xFF ? '-' : (char)('0' + channels[i * 0x1B] % 10);
        kinds[i * 2 + 1] = channels[i * 0x1B] == 0xFF ? '.' : (char)('0' + channels[i * 0x1B + 1] % 10);
    }
    kinds[n * 2] = 0;
    return busy;
}

/* From sound_update_vehicles (site sound_nearest_first, thunks.asm), as each vehicle is gathered,
 * with [log] log or [debug] sound_log; frame: its frame, the vehicles' pans at +0 and distances
 * at +0x1C (7 each). Logs each new most channels playing at once (the director, 2026-11-17: do
 * races use 16 or 32?). With [debug] sound_log, every 2 seconds, the channels in use and each
 * active vehicle's pan and distance beside where it is from the camera (the engine's last view:
 * right, forward), to check that a vehicle on the right has a positive pan. */
void __cdecl brr_sound_debug(const int32_t *frame)
{
    static int64_t next;
    static int most;
    const volatile int32_t *m = (const volatile int32_t *)G_camera_matrix, *c = (const volatile int32_t *)G_camera_position;
    char kinds[2 * SOUND_CHANNELS_MAX + 1];
    int64_t now;
    int i, made, busy = channel_use(&made, kinds);
    if (busy > most) {
        most = busy;
        brr_log("sound: %d of %d channels playing at once, the most so far (owner and kind per channel: %s)", busy,
                cfg.sound_channels, kinds);
    }
    if (!cfg.debug_sound_log)
        return;
    now = brr_qpc();
    if (now < next)
        return;
    next = now + 2 * brr_qpc_freq();
    brr_log("sound: %d of %d channels playing, %d DirectSound buffers made; owner and kind per channel: %s", busy,
            cfg.sound_channels, made, kinds);
    for (i = 0; i < 7; i++) {
        const int32_t *p = (const int32_t *)(G_vehicles + i * 0x395);
        double dx = p[0] - c[0], dy = p[1] - c[1], dz = p[2] - c[2];
        double right = (m[0] * dx + m[1] * dy + m[2] * dz) / 32768.0;
        double ahead = (m[6] * dx + m[7] * dy + m[8] * dz) / 32768.0;
        if (*(const int16_t *)((const uint8_t *)p + 0x26) < 0)
            continue;
        brr_log("sound: vehicle %d pan %ld distance %ld; from the camera %ld right, %ld ahead", i, (long)frame[i],
                (long)frame[7 + i], (long)right, (long)ahead);
    }
}

/* ---- Quiet course introductions ([sound] quiet_intros, the director, 2026-12-02: "while it's
 * playing I think we should stop all other menu audio") ----
 * With commentary on, the course screen (track_select_enter 0x40B968) asks for a fade to the
 * course's spoken introduction, a short CD track (12-29, 33-38), then its music:
 * cd_audio_fade_to (0x40A1C0) sets the next track to the introduction and the loop track to the
 * music, and cd_audio_poll (0x40A048) plays the loop track once the introduction ends. No other
 * call makes the two differ (cd_audio_switch_track sets both), so the introduction is under way
 * from that fade until the music starts: while the fade's next track (state 1) or the track
 * playing (state 3) isn't the loop track. The game's own state, so it holds with a real CD and
 * with ripped tracks alike; it ends by itself when the music moves on (the race's start, or
 * leaving the screen, switch tracks).
 * Meanwhile, away from races, sound_play_sample (0x415A28: every menu sound, and our click) plays
 * nothing (site sound_play_entry, thunks.asm brr_hook_sound_play), and whatever effects were
 * playing as it began (the OK that chose the course, with commentary a voice clip) fade out over
 * 10 ticks (a seventh of a second) and stop. */
#define CD_ENABLED     (*(volatile int32_t *)G_cd_audio_enabled)
#define CD_STATE       (*(volatile int32_t *)G_cd_audio_state)
#define CD_TRACK       (*(volatile int32_t *)G_cd_audio_track)
#define CD_NEXT_TRACK  (*(volatile int32_t *)G_cd_audio_next_track)
#define CD_LOOP_TRACK  (*(volatile int32_t *)G_cd_audio_loop_track)
#define SOUND_SCREEN   (*(volatile uint16_t *)G_screen_current)
#define DS_READY_NOW   (*(volatile uint8_t *)G_ds_ready)
#define FADE_TICKS     10
#define FADE_DEPTH     4000   /* hundredths of a dB the fade goes down before the stop */
/* IDirectSoundBuffer's methods, by vtable slot (dsound.h) */
#define DSB_GET_VOLUME 6
#define DSB_GET_STATUS 9
#define DSB_SET_VOLUME 15
#define DSB_STOP       18
#define DSB_PLAYING    1u
typedef HRESULT (WINAPI *dsb_get_fn)(void *self, LONG *value);
typedef HRESULT (WINAPI *dsb_status_fn)(void *self, DWORD *status);
typedef HRESULT (WINAPI *dsb_set_fn)(void *self, LONG value);
typedef HRESULT (WINAPI *dsb_stop_fn)(void *self);
#define DSB_METHOD(buffer, slot) ((*(void ***)(buffer))[slot])

static int intro_quiet;                        /* the menus are quiet for an introduction */
static int fade_tick = -1;                     /* the fade's tick, -1 when none */
static void *fading[SOUND_CHANNELS_MAX];       /* the buffers fading out, and their own volume */
static LONG fading_volume[SOUND_CHANNELS_MAX];
static uint32_t held_back;
static int after_logged = 3;                   /* plays logged since an introduction ended (3: none to log) */

static int intro_playing(void)
{
    if (!CD_ENABLED || CD_LOOP_TRACK <= 0)
        return 0;
    return CD_STATE == 1 ? CD_NEXT_TRACK != CD_LOOP_TRACK : CD_STATE == 3 && CD_TRACK > 0 && CD_TRACK != CD_LOOP_TRACK;
}

static void *const *effect_buffers(int *count)
{
    *count = cfg.sound_channels > 8 ? cfg.sound_channels : 8;
    return cfg.sound_channels > 8 ? (void *const *)brr_ds_buffers : (void *const *)G_ds_buffers;
}

static void fade_start(void)
{
    void *const *buffers;
    int count, i, n = 0;
    fade_tick = -1;
    if (!DS_READY_NOW)
        return;
    buffers = effect_buffers(&count);
    for (i = 0; i < count; i++) {
        void *b = buffers[i];
        DWORD status = 0;
        LONG volume = 0;
        fading[i] = NULL;
        if (!b || ((dsb_status_fn)DSB_METHOD(b, DSB_GET_STATUS))(b, &status) != 0 || !(status & DSB_PLAYING)
            || ((dsb_get_fn)DSB_METHOD(b, DSB_GET_VOLUME))(b, &volume) != 0)
            continue;
        fading[i] = b;
        fading_volume[i] = volume;
        n++;
    }
    if (n)
        fade_tick = 0;
    brr_log("sound: a course's introduction (CD track %ld, then %ld): menu sounds held back, %d playing faded out",
            (long)(CD_STATE == 1 ? CD_NEXT_TRACK : CD_TRACK), (long)CD_LOOP_TRACK, n);
}

/* One tick of the fade: each buffer a step quieter, and at the end stopped and given its own
 * volume back (the game sets a channel's volume as it plays a sound, but not always) */
static void fade_step(void)
{
    void *const *buffers;
    int count, i, last;
    if (fade_tick < 0)
        return;
    last = ++fade_tick >= FADE_TICKS;
    buffers = effect_buffers(&count);
    for (i = 0; i < count; i++) {
        void *b = fading[i];
        if (!b)
            continue;
        if (!DS_READY_NOW || buffers[i] != b) {  /* released or reused meanwhile: not ours to touch */
            fading[i] = NULL;
            continue;
        }
        if (last) {
            ((dsb_stop_fn)DSB_METHOD(b, DSB_STOP))(b);
            ((dsb_set_fn)DSB_METHOD(b, DSB_SET_VOLUME))(b, fading_volume[i]);
            fading[i] = NULL;
        } else {
            LONG v = fading_volume[i] - FADE_DEPTH * fade_tick / FADE_TICKS;
            ((dsb_set_fn)DSB_METHOD(b, DSB_SET_VOLUME))(b, v < -10000 ? -10000 : v);
        }
    }
    if (last)
        fade_tick = -1;
}

/* Every menu tick (hooks.c, after menu_hotspots_tick) */
void brr_intro_tick(void)
{
    int quiet = cfg.quiet_intros && intro_playing();
    if (quiet && !intro_quiet)
        fade_start();
    else if (!quiet && intro_quiet) {
        brr_log("sound: the introduction is over (CD track %ld): menu sounds again (%lu held back)",
                (long)CD_TRACK, (unsigned long)held_back);
        held_back = 0;
        after_logged = 0;
    }
    intro_quiet = quiet;
    fade_step();
}

/* Site sound_play_entry (thunks.asm, brr_hook_sound_play), with the sample's name: 0 to play
 * nothing. The first few held back, and played just after an introduction, are logged. */
int __cdecl brr_sound_play_allowed(const char *name)
{
    if (!intro_quiet || SOUND_SCREEN == 0x80 || !intro_playing()) {
        if (after_logged < 3) {
            if (name)
                brr_log("sound: %.8s played after the introduction (screen 0x%02X)", name, (unsigned)SOUND_SCREEN);
            after_logged++;
        }
        return 1;
    }
    if (held_back++ < 8 && name)
        brr_log("sound: %.8s held back (screen 0x%02X)", name, (unsigned)SOUND_SCREEN);
    return 0;
}
