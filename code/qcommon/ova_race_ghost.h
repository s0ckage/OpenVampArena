#ifndef OVA_RACE_GHOST_H
#define OVA_RACE_GHOST_H

/* ET_GENERAL without a model. Older clients already ignore this combination. */
#define OVA_RACE_GHOST_ENTITY 121

/* The original two-bank disk format. Keep the GAME and archive bounds equal. */
#define OVA_RACE_GHOST_SAMPLES 2048
#define OVA_RACE_GHOST_MAGIC 0x3147524f
#define OVA_RACE_GHOST_POSE_BYTES 16

typedef struct {
    int magic, count, step, finish;
} raceGhostHeader_t;

#endif
