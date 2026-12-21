#ifndef OVA_KEYBOARD_LAYOUT_H
#define OVA_KEYBOARD_LAYOUT_H

/* Shared by the engine input backends and the Controls QVM. */
#define OVA_KEYBOARD_LAYOUTS(X) \
    X(OVA_KBD_SYSTEM, "Auto (system)") \
    X(OVA_KBD_QWERTY, "QWERTY (US)") \
    X(OVA_KBD_QWERTZ_DE, "QWERTZ (DE)") \
    X(OVA_KBD_QWERTZ_CH, "QWERTZ (CH)") \
    X(OVA_KBD_AZERTY_FR, "AZERTY (FR)") \
    X(OVA_KBD_QWERTY_UK, "QWERTY (UK)") \
    X(OVA_KBD_AZERTY_BE, "AZERTY (BE)") \
    X(OVA_KBD_QWERTY_SE, "Nordic (SE)") \
    X(OVA_KBD_QWERTY_FI, "Nordic (FI)") \
    X(OVA_KBD_QWERTY_NO, "Nordic (NO)") \
    X(OVA_KBD_QWERTY_DK, "Nordic (DK)") \
    X(OVA_KBD_QWERTY_ES, "QWERTY (ES)") \
    X(OVA_KBD_QWERTY_IT, "QWERTY (IT)") \
    X(OVA_KBD_QWERTY_PT, "QWERTY (PT)") \
    X(OVA_KBD_ABNT2_BR, "ABNT2 (BR)") \
    X(OVA_KBD_QWERTY_PL, "QWERTY (PL)") \
    X(OVA_KBD_QWERTY_TR, "QWERTY (TR)") \
    X(OVA_KBD_JCUKEN_RU, "JCUKEN (RU)") \
    X(OVA_KBD_QWERTZ_CZ, "QWERTZ (CZ)") \
    X(OVA_KBD_JIS_JP, "JIS (JP)") \
    X(OVA_KBD_DVORAK, "Dvorak") \
    X(OVA_KBD_COLEMAK, "Colemak")

enum {
#define OVA_KBD_ENUM(id, label) id,
    OVA_KEYBOARD_LAYOUTS(OVA_KBD_ENUM)
#undef OVA_KBD_ENUM
    OVA_KBD_COUNT
};

/* Reserve identical IDs in both key enums. Existing key numbers are untouched.
 * These names identify the physical positions of non-ASCII/dead keys so that
 * two distinct national keys never share one fallback binding. */
#define OVA_LAYOUT_KEYS(X) \
    X(K_OEM_MINUS, "OEM_MINUS") \
    X(K_OEM_EQUALS, "OEM_EQUALS") \
    X(K_OEM_LEFTBRACKET, "OEM_LBRACKET") \
    X(K_OEM_RIGHTBRACKET, "OEM_RBRACKET") \
    X(K_OEM_BACKSLASH, "OEM_BACKSLASH") \
    X(K_OEM_SEMICOLON, "OEM_SEMICOLON") \
    X(K_OEM_APOSTROPHE, "OEM_APOSTROPHE") \
    X(K_OEM_COMMA, "OEM_COMMA") \
    X(K_OEM_PERIOD, "OEM_PERIOD") \
    X(K_OEM_SLASH, "OEM_SLASH") \
    X(K_ISO_EXTRA, "ISO_EXTRA") \
    X(K_INTL_RO, "INTL_RO") \
    X(K_INTL_YEN, "INTL_YEN") \
    X(K_CYR_A, "CYR_A") \
    X(K_CYR_B, "CYR_B") \
    X(K_CYR_V, "CYR_V") \
    X(K_CYR_G, "CYR_G") \
    X(K_CYR_D, "CYR_D") \
    X(K_CYR_E, "CYR_E") \
    X(K_CYR_ZH, "CYR_ZH") \
    X(K_CYR_Z, "CYR_Z") \
    X(K_CYR_I, "CYR_I") \
    X(K_CYR_SHORT_I, "CYR_SHORT_I") \
    X(K_CYR_K, "CYR_K") \
    X(K_CYR_L, "CYR_L") \
    X(K_CYR_M, "CYR_M") \
    X(K_CYR_N, "CYR_N") \
    X(K_CYR_O, "CYR_O") \
    X(K_CYR_P, "CYR_P") \
    X(K_CYR_R, "CYR_R") \
    X(K_CYR_S, "CYR_S") \
    X(K_CYR_T, "CYR_T") \
    X(K_CYR_U, "CYR_U") \
    X(K_CYR_F, "CYR_F") \
    X(K_CYR_KH, "CYR_KH") \
    X(K_CYR_TS, "CYR_TS") \
    X(K_CYR_CH, "CYR_CH") \
    X(K_CYR_SH, "CYR_SH") \
    X(K_CYR_SHCH, "CYR_SHCH") \
    X(K_CYR_HARD, "CYR_HARD") \
    X(K_CYR_Y, "CYR_Y") \
    X(K_CYR_SOFT, "CYR_SOFT") \
    X(K_CYR_EH, "CYR_EH") \
    X(K_CYR_YU, "CYR_YU") \
    X(K_CYR_YA, "CYR_YA") \
    X(K_CYR_YO, "CYR_YO")

enum {
    K_LAYOUT_FIRST = 399,
#define OVA_LAYOUT_KEY_ENUM(key, name) key,
    OVA_LAYOUT_KEYS(OVA_LAYOUT_KEY_ENUM)
#undef OVA_LAYOUT_KEY_ENUM
    K_LAYOUT_LIMIT
};

#endif
