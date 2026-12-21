/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef OVA_COMM_STORE_H
#define OVA_COMM_STORE_H

#define OVA_COMM_MUTES 64
#define OVA_COMM_BYTES (12 + OVA_COMM_MUTES * 65 + 64)
#define OVA_COMM_OP_RECEIVE 1
#define OVA_COMM_OP_MUTE_ALL 2
#define OVA_COMM_OP_MUTE_PLAYER 3

#ifdef OVA_COMM_STORE_CODEC
typedef struct {
	int receive, muteAll, count;
	char muted[OVA_COMM_MUTES][65];
} ovaCommSettings_t;

static qboolean OVA_CommKeyValid(const char *key) {
	int i;
	for (i = 0; i < 64; ++i) {
		const char c = key[i];
		if (!(c >= '0' && c <= '9') && !(c >= 'a' && c <= 'f')) return qfalse;
	}
	return !key[64];
}

/* The caller verifies the existing SHA-256 seal before decoding a bank. */
static int OVA_CommDecode(const byte *wire, ovaCommSettings_t *settings) {
	int i, j, serial;
	if (wire[0] != 'O' || wire[1] != 'V' || wire[2] != 'A' || wire[3] != 'C' ||
	    (wire[4] & 128) || wire[8] > 1 || wire[9] > 1 || wire[10] > OVA_COMM_MUTES || wire[11]) return -1;
	serial = ((int)wire[4] << 24) | ((int)wire[5] << 16) | ((int)wire[6] << 8) | wire[7];
	if (serial < 1) return -1;
	memset(settings, 0, sizeof(*settings));
	settings->receive = wire[8];
	settings->muteAll = wire[9];
	settings->count = wire[10];
	for (i = 0; i < settings->count; ++i) {
		memcpy(settings->muted[i], wire + 12 + i * 65, 65);
		if (!OVA_CommKeyValid(settings->muted[i])) return -1;
		for (j = 0; j < i; ++j)
			if (!strcmp(settings->muted[i], settings->muted[j])) return -1;
	}
	for (i = 12 + settings->count * 65; i < OVA_COMM_BYTES - 64; ++i)
		if (wire[i]) return -1;
	return serial;
}

static qboolean OVA_CommApply(ovaCommSettings_t *settings, int operation, int value, const char *target) {
	int i;
	if (operation == OVA_COMM_OP_RECEIVE) {
		settings->receive = value;
		return qtrue;
	}
	if (operation == OVA_COMM_OP_MUTE_ALL) {
		settings->muteAll = value;
		settings->count = 0;
		return qtrue;
	}
	for (i = 0; i < settings->count; ++i)
		if (!strcmp(settings->muted[i], target)) break;
	if (value == settings->muteAll) {
		if (i < settings->count) {
			--settings->count;
			if (i < settings->count)
				memmove(settings->muted[i], settings->muted[i + 1], (settings->count - i) * 65);
		}
	} else if (i == settings->count) {
		if (i == OVA_COMM_MUTES) return qfalse;
		memcpy(settings->muted[settings->count++], target, 65);
	}
	return qtrue;
}
#endif
#endif
