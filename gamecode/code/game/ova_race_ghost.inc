/* Authoritative player poses. A ghost is sent only to the runner who started. */
#include "../../../code/qcommon/ova_race_ghost.h"

#define RACE_GHOST_SAMPLES OVA_RACE_GHOST_SAMPLES
#define RACE_GHOST_STEP_MS 50
#define RACE_GHOST_MAGIC OVA_RACE_GHOST_MAGIC
#define RACE_GHOST_HASTE 1

typedef struct {
    short origin[3];
    short pitch, yaw;
    byte legs, torso, weapon, direction, fired, flags;
} raceGhostPose_t;

static qboolean raceGhostAsync;

typedef struct {
    gentity_t *actor;
    int start, step, count, lastShot, ghostTime;
    qboolean fired;
    raceGhostPose_t pose[RACE_GHOST_SAMPLES];
} raceGhostRun_t;

typedef struct {
    char key[65];
    int bank;
    raceGhostHeader_t header;
    raceGhostPose_t pose[RACE_GHOST_SAMPLES];
} raceGhostRecord_t;

static raceGhostRun_t raceGhostRuns[MAX_CLIENTS];
static raceGhostRecord_t raceGhostRecords[OVA_RECORD_ROUTES];

static void OVA_RaceGhostStop(int clientNum) {
    raceGhostRun_t *run = &raceGhostRuns[clientNum];
    if (run->actor && run->actor->inuse && run->actor->s.generic1 == OVA_RACE_GHOST_ENTITY)
        G_FreeEntity(run->actor);
    run->actor = NULL;
    run->start = run->count = run->lastShot = run->ghostTime = 0;
    run->fired = qfalse;
}

static void OVA_RaceGhostInvalidate(void) {
    int clientNum;
    for (clientNum = 0; clientNum < MAX_CLIENTS; ++clientNum) OVA_RaceGhostStop(clientNum);
    memset(raceGhostRecords, 0, sizeof(raceGhostRecords));
}

static void RaceGhostRead(raceGhostRecord_t *record, int bank) {
    raceGhostHeader_t header;
    fileHandle_t file;
    int size, samples, pending;
    if (raceGhostAsync) {
        pending = trap_OVA_RaceGhostIO(record->key, bank, &record->header, record->pose, sizeof(record->pose), 1);
        if (pending > 0) record->bank = bank;
        if (pending) return;
    }
    size = trap_FS_FOpenFile(va("race-ghosts/%s-%i.dat", record->key, bank), &file, FS_READ);
    if (!file) return;
    if (size >= (int)sizeof(header)) {
        memset(&header, 0, sizeof(header));
        trap_FS_Read(&header, sizeof(header), file);
        if (header.magic == RACE_GHOST_MAGIC && header.count >= 2 && header.count <= RACE_GHOST_SAMPLES &&
            header.step >= RACE_GHOST_STEP_MS && header.step <= 1600 && header.finish > 0 &&
            header.finish <= header.step * header.count + 200 &&
            (!record->header.finish || header.finish < record->header.finish)) {
            samples = header.count * sizeof(raceGhostPose_t);
            if (size == (int)sizeof(header) + samples) {
                trap_FS_Read(record->pose, samples, file);
                record->header = header;
                record->bank = bank;
            }
        }
    }
    trap_FS_FCloseFile(file);
}

/* Only map setup and a movement ruleset change may read the two banks.
 * Invalidation clears the full record before we select its new route key. */
static void OVA_RaceGhostPreload(void) {
    int route, routes = ovaRaceTimerMode ? 1 : ovaRaceCourse.startCount;
    raceGhostAsync = trap_Cvar_VariableIntegerValue("sv_ovaRaceGhostIO") == 1 &&
        sizeof(raceGhostPose_t) == OVA_RACE_GHOST_POSE_BYTES;
    for (route = 0; route < routes && route < OVA_RECORD_ROUTES; route++) {
        const char *key = OVA_RaceTopKey(route);
        raceGhostRecord_t *record = &raceGhostRecords[route];
        if (!*key) continue;
        Q_strncpyz(record->key, key, sizeof(record->key));
        RaceGhostRead(record, 0);
        RaceGhostRead(record, 1);
    }
}

void OVA_RaceGhostShot(gentity_t *ent) {
    if (g_gametype.integer == GT_RACE) raceGhostRuns[ent->s.number].fired = qtrue;
}

static void RaceGhostSample(raceGhostRun_t *run, const playerState_t *ps, int elapsed) {
    raceGhostPose_t *pose;
    int i;
    if (elapsed < run->step * run->count) return;
    if (run->count == RACE_GHOST_SAMPLES) {
        if (run->step >= 1600) return;
        for (i = 0; i < run->count / 2; ++i) {
            run->pose[i] = run->pose[i * 2];
            run->pose[i].fired |= run->pose[i * 2 + 1].fired;
        }
        run->count /= 2;
        run->step *= 2;
    }
    /* Fill a skipped sampling interval with the last server pose. */
    while (run->count > 0 && elapsed >= run->step * (run->count + 1) && run->count < RACE_GHOST_SAMPLES - 1) {
        run->pose[run->count] = run->pose[run->count - 1];
        run->pose[run->count++].fired = qfalse;
    }
    pose = &run->pose[run->count++];
    for (i = 0; i < 3; ++i) pose->origin[i] = (short)Com_Clamp(-32767, 32767, ps->origin[i]);
    pose->pitch = ANGLE2SHORT(ps->viewangles[PITCH]);
    pose->yaw = ANGLE2SHORT(ps->viewangles[YAW]);
    pose->legs = ps->legsAnim;
    pose->torso = ps->torsoAnim;
    pose->weapon = ps->weapon;
    pose->direction = ps->movementDir;
    pose->fired = run->fired;
    /* Older recordings already initialized this byte to zero. */
    pose->flags = ps->powerups[PW_HASTE] > ps->commandTime ? RACE_GHOST_HASTE : 0;
    run->fired = qfalse;
}

static void OVA_RaceGhostFinish(gentity_t *ent, int route, int elapsed) {
    raceGhostRun_t *run = &raceGhostRuns[ent->s.number];
    raceGhostRecord_t *record;
    raceGhostHeader_t header;
    fileHandle_t file;
    int bank, bytes;
    if (!run->start || run->count < 2 || elapsed > run->step * run->count + 200) return;
    OVA_RaceTopLoad(route);
    if (ovaRaceTop[route].rows[0].time && elapsed > ovaRaceTop[route].rows[0].time) return;
    record = &raceGhostRecords[route];
    if (!record->key[0] || (record->header.finish && record->header.finish <= elapsed)) return;
    header.magic = RACE_GHOST_MAGIC;
    header.count = run->count;
    header.step = run->step;
    header.finish = elapsed;
    bank = record->bank ^ 1;
    bytes = header.count * sizeof(raceGhostPose_t);
    if (raceGhostAsync) {
        if (trap_OVA_RaceGhostIO(record->key, bank, &header, run->pose, bytes, 0))
            record->bank = bank;
        else
            G_LogPrintf("OVA_RACE_GHOST_NOT_QUEUED: route=%i session only\n", route);
    } else {
        /* Compatible engines predating the optional archive syscall. */
        trap_FS_FOpenFile(va("race-ghosts/%s-%i.dat", record->key, bank), &file, FS_WRITE);
        if (file) {
            trap_FS_Write(&header, sizeof(header), file);
            trap_FS_Write(run->pose, bytes, file);
            trap_FS_FCloseFile(file);
            record->bank = bank;
        }
    }
    record->header = header;
    memcpy(record->pose, run->pose, bytes);
    G_LogPrintf("OVA_RACE_GHOST_BEST: route=%i time=%i samples=%i\n", route, elapsed, header.count);
}

static void OVA_RaceGhostFrame(gentity_t *ent) {
    const int clientNum = ent->s.number;
    const qboolean active = ovaRaceTimerMode ? ovaRaceTimerRuns[clientNum].active : ovaRaceRuns[clientNum].active;
    const int route = ovaRaceTimerMode ? 0 : ovaRaceRuns[clientNum].route;
    const int start = ovaRaceTimerMode ? ovaRaceTimerRuns[clientNum].start : ovaRaceRuns[clientNum].startTime;
    raceGhostRun_t *run = &raceGhostRuns[clientNum];
    raceGhostRecord_t *record;
    const raceGhostPose_t *a, *b;
    gentity_t *actor;
    int elapsed, index, i;
    float phase;
    vec3_t origin;
    if (!ent->client || ent->client->pers.connected != CON_CONNECTED || (ent->r.svFlags & SVF_BOT) ||
        ent->health <= 0 || !active || start <= 0 || route < 0 || route >= OVA_RECORD_ROUTES ||
        ent->client->sess.sessionTeam == TEAM_SPECTATOR) {
        if (run->start) OVA_RaceGhostStop(clientNum);
        return;
    }
    record = &raceGhostRecords[route];
    if (run->start != start) {
        OVA_RaceGhostStop(clientNum);
        run->start = start;
        run->step = RACE_GHOST_STEP_MS;
        OVA_RaceTopLoad(route);
        if (!ovaRaceTop[route].loaded && !ovaRaceTop[route].pending) OVA_RaceTopRefresh(route);
        if (!ovaRaceTop[route].rows[0].time || record->header.finish == ovaRaceTop[route].rows[0].time)
            run->ghostTime = record->header.finish;
    }
    elapsed = MAX(0, ent->client->ps.commandTime - start);
    RaceGhostSample(run, &ent->client->ps, elapsed);
    if (!run->ghostTime || record->header.finish != run->ghostTime || elapsed > run->ghostTime) {
        if (run->actor) {
            G_FreeEntity(run->actor);
            run->actor = NULL;
        }
        return;
    }
    if (!run->actor) {
        if (!G_EntitiesFree()) return;
        run->actor = G_Spawn();
        run->actor->classname = "ova_race_ghost";
        run->actor->r.svFlags = SVF_SINGLECLIENT | SVF_BROADCAST;
        run->actor->r.singleClient = clientNum;
        run->actor->s.generic1 = OVA_RACE_GHOST_ENTITY;
        run->actor->s.clientNum = clientNum;
    }
    actor = run->actor;
    index = MIN(elapsed / record->header.step, record->header.count - 1);
    phase = (float)(elapsed % record->header.step) / record->header.step;
    a = &record->pose[index];
    b = &record->pose[MIN(index + 1, record->header.count - 1)];
    for (i = 0; i < 3; ++i) origin[i] = a->origin[i] + phase * (b->origin[i] - a->origin[i]);
    G_SetOrigin(actor, origin);
    actor->s.pos.trType = TR_INTERPOLATE;
    /* TR_INTERPOLATE follows the recorded position. The delta drives player lean. */
    for (i = 0; i < 3; ++i)
        actor->s.pos.trDelta[i] = (b->origin[i] - a->origin[i]) * (1000.0f / record->header.step);
    if (VectorLengthSquared(actor->s.pos.trDelta) > 4096.0f * 4096.0f)
        VectorClear(actor->s.pos.trDelta);
    actor->s.powerups = (a->flags & RACE_GHOST_HASTE) ? 1 << PW_HASTE : 0;
    actor->s.apos.trType = TR_INTERPOLATE;
    actor->s.apos.trBase[PITCH] = LerpAngle(SHORT2ANGLE(a->pitch), SHORT2ANGLE(b->pitch), phase);
    actor->s.apos.trBase[YAW] = LerpAngle(SHORT2ANGLE(a->yaw), SHORT2ANGLE(b->yaw), phase);
    actor->s.angles2[YAW] = a->direction & 7;
    actor->s.legsAnim = (a->legs & ~ANIM_TOGGLEBIT) < MAX_ANIMATIONS ? a->legs : LEGS_IDLE;
    actor->s.torsoAnim = (a->torso & ~ANIM_TOGGLEBIT) < MAX_ANIMATIONS ? a->torso : TORSO_STAND;
    actor->s.weapon = a->weapon < WP_NUM_WEAPONS ? a->weapon : WP_NONE;
    if (index + 1 > run->lastShot) {
        run->lastShot = index + 1;
        if (a->fired) actor->s.time2 = level.time;
    }
    trap_LinkEntity(actor);
}
