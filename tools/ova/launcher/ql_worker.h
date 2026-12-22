/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef OVA_LAUNCHER_QL_WORKER_H
#define OVA_LAUNCHER_QL_WORKER_H

#include <stdint.h>

typedef enum {
    OVA_QL_WORKER_IDLE,
    OVA_QL_WORKER_RUNNING,
    OVA_QL_WORKER_READY,
    OVA_QL_WORKER_BASE_READY,
    OVA_QL_WORKER_NEEDS_SETUP,
    OVA_QL_WORKER_FAILED,
    OVA_QL_WORKER_CANCELED
} ovaQLWorkerResult_t;

typedef struct {
    uintptr_t process, job;
    int verifyOnly, canceled;
    char progressPath[1024], nonce[17];

    /* Stage zero means the worker has not reported measurable progress. */
    int stage, done, total;
    char asset[48];
} ovaQLWorker_t;

/* Initialize worker to zero. Paths are absolute UTF-8. legacyMapDirectory may be NULL. */
int OVA_QLWorkerStart(ovaQLWorker_t *worker, const char *packageRoot,
    const char *installation, const char *legacyMapDirectory, int verifyOnly);

int OVA_EditorStart(ovaQLWorker_t *worker,const char *packageRoot,const char *profileDir,
                    const char *profile,const char *page,const char *preset,const char *renderer,
                    const char *installation,const char *receipt,const char *language);

/* Copies an explicitly selected legacy profile into an existing portable root. */
int OVA_PortableProfileCopyStart(ovaQLWorker_t *worker,const char *packageRoot,
    const char *source,const char *destination);
int OVA_QLConfigImportStart(ovaQLWorker_t *worker,const char *packageRoot,
    const char *installation,const char *portableProfile,const char *source,const char *renderer);

/* Poll periodically until a terminal result. Progress is unavailable for verify-only jobs. */
ovaQLWorkerResult_t OVA_QLWorkerPoll(ovaQLWorker_t *worker);

/* Signal the worker and its child processes. Poll to reap before restarting. */
void OVA_QLWorkerCancel(ovaQLWorker_t *worker);

#endif
