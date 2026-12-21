/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "ova_integrated_taunt.h"
#include "tr_neko_blend_data.inc"
#include "tr_angelyss_contact_data.inc"

#ifdef _WIN32
#include <windows.h>
#include <process.h>
#else
#include <pthread.h>
#include <semaphore.h>
#include <errno.h>
#endif

/* Both shipped four-tier gait atlases coexist during multiplayer and model changes. */
#define TAUNT_ATLAS_BUDGET (256u * 1024u * 1024u)
#define TAUNT_CACHE_SLOTS 32
#define TAUNT_CACHE_BLOCK_BYTES (512u * 1024u)
#define TAUNT_MAX_BLOCK_BYTES (1024u * 1024u)
#define TAUNT_QUEUE_LIMIT 8

enum { TAUNT_EMPTY, TAUNT_LOADING, TAUNT_READY, TAUNT_INVALID };

#ifdef _WIN32
typedef volatile LONG tauntAtomic_t;
static HANDLE tauntWorker, tauntWake;
static unsigned TauntLoad(tauntAtomic_t *value) {
	return (unsigned)InterlockedCompareExchange(value, 0, 0);
}
static void TauntStore(tauntAtomic_t *value, unsigned next) {
	InterlockedExchange(value, (LONG)next);
}
#else
typedef unsigned tauntAtomic_t;
static pthread_t tauntWorker;
static sem_t tauntWake;
static unsigned TauntLoad(tauntAtomic_t *value) {
	return __atomic_load_n(value, __ATOMIC_ACQUIRE);
}
static void TauntStore(tauntAtomic_t *value, unsigned next) {
	__atomic_store_n(value, next, __ATOMIC_RELEASE);
}
#endif

typedef struct {
	const ovaIntegratedTaunt_t *atlas;
	unsigned stockFrame, gesture, lastUse;
	tauntAtomic_t state;
	byte *data;
	unsigned capacity;
} tauntCacheSlot_t;

static struct {
	tauntCacheSlot_t slots[TAUNT_CACHE_SLOTS];
	unsigned queue[TAUNT_CACHE_SLOTS];
	tauntAtomic_t head, tail, stop;
	qboolean running;
	byte *storage;
	unsigned atlasBytes;
} tauntCache;

static void TauntSignalWorker(void) {
#ifdef _WIN32
	ReleaseSemaphore(tauntWake, 1, NULL);
#else
	sem_post(&tauntWake);
#endif
}

#ifdef _WIN32
static unsigned __stdcall TauntDecodeWorker(void *unused)
#else
static void *TauntDecodeWorker(void *unused)
#endif
{
	unsigned tail = 0;
	(void)unused;
	for (;;) {
#ifdef _WIN32
		if (WaitForSingleObject(tauntWake, INFINITE) != WAIT_OBJECT_0) break;
#else
		int result;
		do { result = sem_wait(&tauntWake); } while (result != 0 && errno == EINTR);
		if (result != 0) break;
#endif
		if (TauntLoad(&tauntCache.stop)) break;
		/* Acquire the submitted head before reading the job and its key. */
		if (tail == TauntLoad(&tauntCache.head)) continue;

		tauntCacheSlot_t *slot = &tauntCache.slots[tauntCache.queue[tail % TAUNT_CACHE_SLOTS]];
		const qboolean valid = OVA_TauntDecodeBlock(slot->atlas, slot->stockFrame, slot->gesture,
			slot->data, slot->capacity);
		TauntStore(&slot->state, valid ? TAUNT_READY : TAUNT_INVALID);
		TauntStore(&tauntCache.tail, ++tail);
	}
	return 0;
}

static qboolean TauntCacheStart(void) {
	/* puff builds its fixed Huffman tables on first use. Prime them before
	 * the shared renderer instance is called from the decode worker. */
	byte fixedEmpty[] = { 3, 0 }, scratch[1];
	uint32_t input = sizeof(fixedEmpty), output = sizeof(scratch);
	unsigned i;

	if (tauntCache.running) return qtrue;
	if (puff(scratch, &output, fixedEmpty, &input) != 0 || output != 0) return qfalse;
	tauntCache.storage = ri.Malloc(TAUNT_CACHE_SLOTS * TAUNT_CACHE_BLOCK_BYTES);
	for (i = 0; i < TAUNT_CACHE_SLOTS; ++i) {
		tauntCache.slots[i].data = tauntCache.storage + i * TAUNT_CACHE_BLOCK_BYTES;
		tauntCache.slots[i].capacity = TAUNT_CACHE_BLOCK_BYTES;
	}
#ifdef _WIN32
	tauntWake = CreateSemaphoreW(NULL, 0, TAUNT_QUEUE_LIMIT + 1, NULL);
	if (tauntWake) {
		tauntWorker = (HANDLE)_beginthreadex(NULL, 0, TauntDecodeWorker, NULL, 0, NULL);
		if (tauntWorker) {
			tauntCache.running = qtrue;
		} else {
			CloseHandle(tauntWake);
		}
	}
#else
	if (sem_init(&tauntWake, 0, 0) == 0) {
		if (pthread_create(&tauntWorker, NULL, TauntDecodeWorker, NULL) == 0) {
			tauntCache.running = qtrue;
		} else {
			sem_destroy(&tauntWake);
		}
	}
#endif
	if (!tauntCache.running) {
		ri.Free(tauntCache.storage);
		tauntCache.storage = NULL;
	}
	return tauntCache.running;
}

void R_TauntCacheShutdown(void) {
	if (tauntCache.running) {
		TauntStore(&tauntCache.stop, 1);
		TauntSignalWorker();
#ifdef _WIN32
		WaitForSingleObject(tauntWorker, INFINITE);
		CloseHandle(tauntWorker);
		CloseHandle(tauntWake);
#else
		pthread_join(tauntWorker, NULL);
		sem_destroy(&tauntWake);
#endif
	}
	/* Renderer-owned allocations are released together by ri.FreeAll. */
	memset(&tauntCache, 0, sizeof(tauntCache));
}

/* Both lookups and eviction run on the renderer thread. Keep returned blocks
 * stable through the current frame for all surfaces, shadows and tags. */
const byte *R_TauntCacheBlock(const ovaIntegratedTaunt_t *atlas, unsigned stockFrame,
		unsigned gesture) {
	unsigned i, head, oldest = 0;
	const unsigned frame = (unsigned)tr.frameCount;
	tauntCacheSlot_t *victim = NULL;

	if (!atlas || !tauntCache.running || stockFrame >= atlas->stockFrames || gesture >= OVA_TAUNT_GESTURES)
		return NULL;
	/* Old recordings can request gesture 3. Version 2 atlases use the
	 * same Defensive block and cache key for that request. */
	if (gesture >= atlas->gestureCount) gesture = OVA_TAUNT_DEFENSIVE_GESTURE;
	for (i = 0; i < TAUNT_CACHE_SLOTS; ++i) {
		tauntCacheSlot_t *slot = &tauntCache.slots[i];
		if (slot->atlas == atlas && slot->stockFrame == stockFrame && slot->gesture == gesture) {
			slot->lastUse = frame;
			return TauntLoad(&slot->state) == TAUNT_READY ? slot->data : NULL;
		}
	}

	head = TauntLoad(&tauntCache.head);
	if (head - TauntLoad(&tauntCache.tail) >= TAUNT_QUEUE_LIMIT) return NULL;

	for (i = 0; i < TAUNT_CACHE_SLOTS; ++i) {
		tauntCacheSlot_t *slot = &tauntCache.slots[i];
		const unsigned state = TauntLoad(&slot->state);
		const unsigned age = frame - slot->lastUse;
		if (state == TAUNT_EMPTY) {
			victim = slot;
			break;
		}
		if (state != TAUNT_LOADING && age > oldest) {
			victim = slot;
			oldest = age;
		}
	}
	if (!victim) return NULL;

	/* Only the owning renderer thread grows a non-loading, evictable slot.
	 * Legacy atlases keep the shared 512 KiB slabs. */
	if ((gesture == 0 ? atlas->offensiveBytes : atlas->blockBytes) > victim->capacity) {
		victim->data = ri.Malloc(TAUNT_MAX_BLOCK_BYTES);
		victim->capacity = TAUNT_MAX_BLOCK_BYTES;
	}
	victim->atlas = atlas;
	victim->stockFrame = stockFrame;
	victim->gesture = gesture;
	victim->lastUse = frame;
	TauntStore(&victim->state, TAUNT_LOADING);
	tauntCache.queue[head % TAUNT_CACHE_SLOTS] = (unsigned)(victim - tauntCache.slots);
	TauntStore(&tauntCache.head, head + 1);
	TauntSignalWorker();
	return NULL;
}

/* Runs only when a matching MD3 loads. Keep all filesystem and renderer
 * allocator calls on the owning thread, and give the worker immutable bytes. */
static ovaIntegratedTaunt_t *R_RegisterIntegratedTaunt(const char *name,
		const md3Header_t *stock, int stockSize) {
	char path[MAX_QPATH + 20];
	void *file;
	int length, numSurfaces, i;
	uint32_t vertices[OVA_TAUNT_MAX_SURFACES];
	ovaIntegratedTaunt_t parsed, *atlas = NULL;
	const md3Surface_t *surface;
	const md3Tag_t *tag;
	ptrdiff_t stemLength;
	const char *base;

	if (Q_stricmpn(name, "models/players/", 15) &&
		Q_stricmpn(name, OVA_STOCK_LOD_ROOT "models/players/", sizeof(OVA_STOCK_LOD_ROOT "models/players/") - 1))
		return NULL;
	base = strrchr(name, '/');
	if (!base || (Q_stricmp(base, "/lower.md3") && Q_stricmp(base, "/lower_1.md3") &&
		Q_stricmp(base, "/lower_2.md3") && Q_stricmp(base, "/lower_hq.md3"))) return NULL;
	stemLength = strlen(name) - 4;
	if (stemLength <= 0 || (size_t)stemLength + sizeof(".ovat") > sizeof(path)) return NULL;
	Com_sprintf(path, sizeof(path), "%.*s.ovat", (int)stemLength, name);

	length = ri.FS_ReadFile(path, NULL);
	if (length <= 0 || (unsigned)length > OVA_TAUNT_FILE_MAX ||
		(unsigned)length > TAUNT_ATLAS_BUDGET - tauntCache.atlasBytes ||
		!R_MD3CompanionValid(stock, stockSize) || LittleLong(stock->numTags) != 1) return NULL;

	tag = (const md3Tag_t *)((const byte *)stock + LittleLong(stock->ofsTags));
	if (strcmp(tag->name, "tag_torso")) return NULL;
	numSurfaces = LittleLong(stock->numSurfaces);
	if (numSurfaces <= 0 || (unsigned)numSurfaces > ARRAY_LEN(vertices)) return NULL;
	surface = (const md3Surface_t *)((const byte *)stock + LittleLong(stock->ofsSurfaces));
	for (i = 0; i < numSurfaces; ++i) {
		vertices[i] = LittleLong(surface->numVerts);
		surface = (const md3Surface_t *)((const byte *)surface + LittleLong(surface->ofsEnd));
	}

	i = ri.FS_ReadRendererFile(path, &file, length);
	if (!file) return NULL;
	if (i == length && OVA_TauntFileOpen(&parsed, file, length, (const byte *)stock, stockSize,
		LittleLong(stock->numFrames), vertices, numSurfaces) &&
		parsed.blockBytes <= TAUNT_CACHE_BLOCK_BYTES && parsed.offensiveBytes <= TAUNT_MAX_BLOCK_BYTES && TauntCacheStart()) {
		atlas = ri.Malloc(sizeof(*atlas));
		*atlas = parsed;
		for (i = 0; i < ARRAY_LEN(nekoBlendMeshes); ++i) {
			const nekoBlendMesh_t *mesh = &nekoBlendMeshes[i];
			if ((unsigned)length == mesh->length && !Q_stricmp(name, mesh->name) &&
				OVA_TauntFingerprint(file, length) == mesh->fingerprint) {
				atlas->nekoBlend = mesh;
				ri.Printf(PRINT_DEVELOPER, "Registered Neko Defensive shoulder correction: %s\n", name);
				break;
			}
		}
        for (i = 0; i < ARRAY_LEN(angelyssContactMeshes); ++i) {
            const angelyssContactMesh_t *mesh = &angelyssContactMeshes[i];
            if ((unsigned)length == mesh->length && !Q_stricmp(name, mesh->name) &&
                OVA_TauntFingerprint(file, length) == mesh->fingerprint) {
                atlas->angelyssContact = mesh;
                ri.Printf(PRINT_DEVELOPER, "Registered Angelyss Defensive contact correction: %s\n", name);
                break;
            }
        }
		tauntCache.atlasBytes += length;
		ri.Printf(PRINT_DEVELOPER, "Integrated taunt registered: %s (%d bytes)\n", path, length);
	}
	if (!atlas) ri.Free(file);
	return atlas;
}
