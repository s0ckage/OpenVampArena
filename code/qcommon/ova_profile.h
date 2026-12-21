/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef OVA_PROFILE_H
#define OVA_PROFILE_H

#define OVA_PROFILE_CFG "ova-profile.cfg"

/* Native OVA builds previously used the same filename as OA and Q3. */
static int OVA_IsLegacyProfile(FILE *file) {
	char line[1024];
	unsigned markers = 0;

	while (fgets(line, sizeof(line), file)) {
		if (!strncmp(line, "seta ova_assetSetupDone ", 24)) markers |= 1u;
		if (!strncmp(line, "seta ova_namePromptDone ", 24)) markers |= 2u;
		if (!strncmp(line, "seta ova_assetMode ", 19)) markers |= 4u;
		if (!strncmp(line, "seta ova_graphicsProfileVersion ", 32)) markers |= 8u;
		if (markers & (markers - 1u)) break;
	}
	rewind(file);
	return (markers & (markers - 1u)) != 0;
}

#endif
