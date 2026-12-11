/* Finished computer trucks that move when hit ([fixes] finished_trucks; the director,
 * 2026-12-11: "if you hit one after passing the finish line, it doesn't move").
 *
 * In a single race or tournament the computer trucks follow the developers' recorded laps
 * (tape_drive_vehicle) and never run the physics: only a truck running vehicle_physics tests
 * the others, and then moves only itself (vehicle_hit_vehicle; docs/simulation/race.md,
 * "Trucks against trucks"). A truck that has finished stops where its recording ends and stands
 * like a wall. With this on, the first time a truck the physics moves (the player's, or one
 * released here) hits a computer truck that has finished, that truck is released: from then on
 * it runs vehicle_physics as a player's truck does, with no controls (site finished_controls:
 * the game's own path for a wrecked truck) and the finished flag's brakes. A hit between two
 * trucks the physics moves takes the game's split-screen response (site finished_hit): both
 * deflected and pushed apart, as two players' trucks are. The tape still advances underneath
 * (the record put back after each step), so the time map a saved recording keeps, which the
 * other opponents follow in a replay, is the race's own; the replay shows the pushed truck
 * where its tape left it. The finished flag is cleared when a race starts
 * (race_vehicles_clear), so a release lasts one race. */
#include "brrfix.h"
#include <string.h>

#define V_GRID      0x2A   /* short: grid position, also its tape slot */
#define V_MODEL     0x26   /* short: -1 for an empty slot */
#define V_STATE     0x30   /* short: 0 follows its tape, 1 player one, 2 player two, 3 network */
#define V_VY        0x236  /* int: vertical speed, positive down */
#define V_FINISHED  0x322  /* byte: 0xFF once its laps are done (vehicle_pass_checkpoint) */
#define V_STRENGTH  0x389  /* int: damage limit */
#define V_DAMAGE    0x38D  /* int: damage points; -1 and below a wreck */
#define V_PERCENT   0x391  /* byte: damage percentage */

#define GAME_TYPE_SINGLE      0x1E
#define GAME_TYPE_TOURNAMENT  0x1F
#define GAME_TYPE_SPLIT       0x20  /* vehicle_hit_vehicle: both trucks deflected and pushed */
#define RACERS                6     /* slots 0-5; slot 6 is the course preview's flyer */

static unsigned char released[RACERS];
static unsigned char saved[GS_vehicle];

static int16_t i16(const uint8_t *v, int off) { return *(const int16_t *)(v + off); }
static int32_t i32(const uint8_t *v, int off) { return *(const int32_t *)(v + off); }

static int single_player(void)
{
    int16_t type = *(volatile int16_t *)G_game_type;
    return *(volatile int16_t *)G_game_mode == 0 && (type == GAME_TYPE_SINGLE || type == GAME_TYPE_TOURNAMENT);
}

static int slot_of(const uint8_t *v)
{
    uint32_t off = (uint32_t)v - (uint32_t)G_vehicles;
    if ((uint32_t)v < (uint32_t)G_vehicles || off % GS_vehicle != 0 || off / GS_vehicle >= RACERS)
        return -1;
    return (int)(off / GS_vehicle);
}

/* a computer truck released here, still finished (a new race clears the flag) */
static int is_released(const uint8_t *v)
{
    int i = slot_of(v);
    return i >= 0 && released[i] && i16(v, V_STATE) == 0 && v[V_FINISHED] != 0;
}

static int moved_by_physics(const uint8_t *v)
{
    int16_t state = i16(v, V_STATE);
    return state == 1 || state == 2 || is_released(v);
}

static void release(uint8_t *v, int i, const uint8_t *by)
{
    int32_t strength = i32(v, V_STRENGTH);
    released[i] = 1;
    /* the tape's vertical speed is the step << 10, the physics' the fine (<< 9) step */
    *(int32_t *)(v + V_VY) /= 2;
    /* the tape's damage is a percentage only (its points 0): points to match, so hits add to it */
    if (i32(v, V_DAMAGE) == 0 && strength > 0)
        *(int32_t *)(v + V_DAMAGE) = (int32_t)v[V_PERCENT] * strength / 100;
    brr_log("finished trucks: truck %d (grid %d) hit by truck %d at tick %ld: moved by the physics from now on",
            i, i16(v, V_GRID), slot_of(by), (long)*(volatile int32_t *)G_tick_count);
}

/* Site finished_tick: race_tick's call of vehicle_tick_mode0 for a truck in state 0 */
void __cdecl brr_finished_tick(uint8_t *v)
{
    int i = slot_of(v);
    /* tests: as if every computer truck had finished (RIG1: the truck behind a parked player's
     * drives into it at tick 414) */
    if (cfg.debug_finished_from_tick > 0 && i >= 0 && *GAME_TICK_COUNT >= cfg.debug_finished_from_tick)
        v[V_FINISHED] = 0xFF;
    if (i < 0 || !is_released(v) || !single_player()) {
        if (i >= 0)
            released[i] = 0;
        GC_vehicle_tick_mode0(v);
        return;
    }
    /* as vehicle_tick_driving, without a player's recording */
    if (i16(v, V_MODEL) < 0 || *(volatile int32_t *)G_race_countdown >= 0)
        return;
    if ((*(volatile uint8_t *)G_tick_count & 1) == 0) {
        memcpy(saved, v, GS_vehicle);
        GC_tape_drive_vehicle(v);
        memcpy(v, saved, GS_vehicle);
        GC_vehicle_physics(v);
    }
    GC_vehicle_effects(v);
}

/* Site finished_hit: the game type vehicle_hit_vehicle chooses its response by, for the truck
 * being moved (collide_vehicle) against OTHER */
int __cdecl brr_finished_hit_type(uint8_t *other)
{
    int type = *(volatile int16_t *)G_game_type;
    uint8_t *mover = *(uint8_t *volatile *)G_collide_vehicle;
    int i = slot_of(other);
    if (i < 0 || !single_player() || !moved_by_physics(mover))
        return type;
    if (i16(other, V_STATE) == 0) {
        if (other[V_FINISHED] == 0)
            return type;  /* still racing on its tape: only the mover moves, as in 1996 */
        if (!is_released(other))
            release(other, i, mover);
    } else if (!moved_by_physics(other)) {
        return type;
    }
    return GAME_TYPE_SPLIT;
}
