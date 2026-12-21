#ifndef OVA_RX097_CHARACTER_PROFILE_H
#define OVA_RX097_CHARACTER_PROFILE_H

enum { OVA_OA_PLAYER_COUNT = 17, OVA_QL_PLAYER_COUNT = 26 };
extern const char *const ovaOAPlayers[OVA_OA_PLAYER_COUNT];
extern const char *const ovaPlayerRoster[OVA_QL_PLAYER_COUNT];

qboolean OVA097_QLProfile(const char *mode);
qboolean OVA_CharacterPart(const char *name);
qboolean OVA_ExplicitQLCharacter(const char *model);
const char *OVA_CharacterStem(const char *model);
const char *OVA_CharacterRoot(const char *model);
const char *OVA_CharacterOAFallback(const char *model);
void OVA_ResolveCharacterPart(char *model, char *skin, qboolean ql);
void OVA097_ResolveCharacterProfile(char *body, char *skin, char *head, char *headSkin, qboolean ql);

#endif
