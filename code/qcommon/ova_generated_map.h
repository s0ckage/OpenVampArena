/* Generated map names are owned by the temporary server-map cache. */
#ifndef OVA_GENERATED_MAP_H
#define OVA_GENERATED_MAP_H

#define OVA_GENERATED_MAP_PREFIX "ova_gen_"
#define OVA_GENERATED_MAP_ID_LENGTH 14
#define OVA_GENERATED_MAP_NAME_LENGTH (sizeof(OVA_GENERATED_MAP_PREFIX) - 1 + OVA_GENERATED_MAP_ID_LENGTH)

static ID_INLINE qboolean OVA_GeneratedMapId(const char *id) {
	int i, revision;
	if (strlen(id) != OVA_GENERATED_MAP_ID_LENGTH || id[0] < '0' || id[0] > '9' ||
	    id[1] < '0' || id[1] > '9' || id[2] != '1' || id[3] < '1' || id[3] > '3')
		return qfalse;
	/* Race recipes in tools/ova/mapgen/src/map_id.py. */
	revision = (id[0] - '0') * 10 + id[1] - '0';
	switch (revision) {
	case 17: case 18: case 19: case 21: case 27: case 29:
	case 31: case 32: case 33: case 41: case 42: case 44: case 46:
	case 60: case 71: case 72: case 73: case 74: case 75: break;
	case 35: case 36: if (id[3] != '3') return qfalse; break;
	default: return qfalse;
	}
	for (i = 4; i < OVA_GENERATED_MAP_ID_LENGTH; ++i)
		if (id[i] < '0' || id[i] > '9')
			return qfalse;
	return strcmp(id + 4, "0000000000") > 0 && strcmp(id + 4, "2147483646") <= 0;
}

static ID_INLINE qboolean OVA_GeneratedMapName(const char *name) {
	return !Q_strncmp(name, OVA_GENERATED_MAP_PREFIX, sizeof(OVA_GENERATED_MAP_PREFIX) - 1) &&
		OVA_GeneratedMapId(name + sizeof(OVA_GENERATED_MAP_PREFIX) - 1);
}

static ID_INLINE qboolean OVA_GeneratedMapPak(const char *path, char *mapname) {
	const char *name = strrchr(path, '/');
	const char *tail;
	int i;
	name = name ? name + 1 : path;
	if (Q_strncmp(name,"map_",4)) return qfalse;
	name += 4;
	if (strlen(name) < OVA_GENERATED_MAP_NAME_LENGTH + 4) return qfalse;
	memcpy(mapname,name,OVA_GENERATED_MAP_NAME_LENGTH);
	mapname[OVA_GENERATED_MAP_NAME_LENGTH] = '\0';
	if (!OVA_GeneratedMapName(mapname)) return qfalse;
	tail = name + OVA_GENERATED_MAP_NAME_LENGTH;
	if (!strcmp(tail,".pk3")) return qtrue;
	if (strlen(tail) != 13 || tail[0] != '.' || strcmp(tail + 9,".pk3")) return qfalse;
	for (i=1;i<=8;i++)
		if (!strchr("0123456789abcdef",tail[i])) return qfalse;
	return qtrue;
}

#endif
