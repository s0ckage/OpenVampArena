/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef OVA_RANK_STORE_H
#define OVA_RANK_STORE_H

enum {
    OVA_RANK_STORE_AUDIT = 1,
    OVA_RANK_STORE_BANK,
    OVA_RANK_STORE_COMMIT
};

enum {
    OVA_ARCHIVE_EVENT,
    OVA_ARCHIVE_COMPLETE,
    OVA_ARCHIVE_ABORT,
    OVA_ARCHIVE_RANKED_COMPLETE
};
#define OVA_RANK_STORE_AUDIT_BYTES 2048
#define OVA_RANK_STORE_BANK_BYTES 204
#define OVA_RANK_STORE_MARKER_BYTES 72
#define OVA_RANK_STORE_LEGACY_BYTES 168
#define OVA_RANK_BANK_FIELDS 18
#define OVA_RANK_INDEX_LIMIT 3600
#define OVA_RANK_INDEX_ROW_BYTES 133 /* BE milli-rating, 64-byte key, 65-byte name */
#define OVA_RANK_INDEX_CHUNK 24
#define OVA_RANK_STORE_ID_LIMIT 2147483646

#define OVA_AWARD_STORE_MAGIC 20261015u
#define OVA_AWARD_STORE_NAME_BYTES 68

#ifdef OVA_RANK_BANK_CODEC
static int OVA_RankWireWord(const byte *wire) {
    unsigned value = ((unsigned)wire[0] << 24) | ((unsigned)wire[1] << 16) |
        ((unsigned)wire[2] << 8) | wire[3];
    return value <= 0x7fffffffu ? (int)value : -1;
}

static qboolean OVA_RankBankFields(const byte *wire, int values[OVA_RANK_BANK_FIELDS]) {
    int i;
    for (i = 0; i < OVA_RANK_BANK_FIELDS; ++i) {
        values[i] = OVA_RankWireWord(wire + i * 4);
        if (values[i] < 0) return qfalse;
    }
    return values[0] == 11927 && values[1] >= 1 && values[2] >= 100000 && values[2] <= 3000000 &&
        values[3] >= 80000 && values[3] <= 500000 && values[4] <= 1000000000 && values[5] <= 1000000000 &&
        values[6] <= values[5] && values[7] <= values[5] && values[6] + values[7] <= values[5] &&
        values[8] <= 2140000000 && values[11] >= 1000 && values[11] <= 50000;
}
#endif
#endif
