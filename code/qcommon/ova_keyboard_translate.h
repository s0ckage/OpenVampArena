#ifndef OVA_KEYBOARD_TRANSLATE_H
#define OVA_KEYBOARD_TRANSLATE_H

#include "ova_keyboard_layout.h"

#define OVA_KEYBOARD_SYMBOL_POSITIONS "-=[]\\;',./"

/* Columns are A-Z, punctuation in OVA_KEYBOARD_SYMBOL_POSITIONS order,
 * ISO extra, JIS/ABNT2 Ro and JIS Yen. Zero keeps the physical fallback.
 * Number-row keys are invariant for weapon bindings. */
static const unsigned short layoutQwerty[] = {
    'a', 'b', 'c', 'd', 'e', 'f', 'g', 'h', 'i', 'j', 'k', 'l', 'm',
    'n', 'o', 'p', 'q', 'r', 's', 't', 'u', 'v', 'w', 'x', 'y', 'z',
    '-', '=', '[', ']', '\\', ';', '\'', ',', '.', '/', 0, 0, 0
};

static const unsigned short layoutQwertzde[] = {
    'a', 'b', 'c', 'd', 'e', 'f', 'g', 'h', 'i', 'j', 'k', 'l', 'm',
    'n', 'o', 'p', 'q', 'r', 's', 't', 'u', 'v', 'w', 'x', 'z', 'y',
    0, 0, 0, '+', '#', 0, 0, ',', '.', '-', '<', 0, 0
};

static const unsigned short layoutQwertzch[] = {
    'a', 'b', 'c', 'd', 'e', 'f', 'g', 'h', 'i', 'j', 'k', 'l', 'm',
    'n', 'o', 'p', 'q', 'r', 's', 't', 'u', 'v', 'w', 'x', 'z', 'y',
    '\'', '^', 0, 0, '$', 0, 0, ',', '.', '-', '<', 0, 0
};

static const unsigned short layoutAzertyfr[] = {
    'q', 'b', 'c', 'd', 'e', 'f', 'g', 'h', 'i', 'j', 'k', 'l', ',',
    'n', 'o', 'p', 'a', 'r', 's', 't', 'u', 'v', 'z', 'x', 'y', 'w',
    ')', '=', '^', '$', '*', 'm', 0, ';', ':', '!', '<', 0, 0
};

static const unsigned short layoutQwertyuk[] = {
    'a', 'b', 'c', 'd', 'e', 'f', 'g', 'h', 'i', 'j', 'k', 'l', 'm',
    'n', 'o', 'p', 'q', 'r', 's', 't', 'u', 'v', 'w', 'x', 'y', 'z',
    '-', '=', '[', ']', '#', ';', '\'', ',', '.', '/', '\\', 0, 0
};

static const unsigned short layoutAzertybe[] = {
    'q', 'b', 'c', 'd', 'e', 'f', 'g', 'h', 'i', 'j', 'k', 'l', ',',
    'n', 'o', 'p', 'a', 'r', 's', 't', 'u', 'v', 'z', 'x', 'y', 'w',
    ')', '-', 0, '$', 0, 'm', 0, ';', ':', '=', '<', 0, 0
};

static const unsigned short layoutQwertyse[] = {
    'a', 'b', 'c', 'd', 'e', 'f', 'g', 'h', 'i', 'j', 'k', 'l', 'm',
    'n', 'o', 'p', 'q', 'r', 's', 't', 'u', 'v', 'w', 'x', 'y', 'z',
    '+', 0, 0, 0, '\'', 0, 0, ',', '.', '-', '<', 0, 0
};

static const unsigned short layoutQwertyno[] = {
    'a', 'b', 'c', 'd', 'e', 'f', 'g', 'h', 'i', 'j', 'k', 'l', 'm',
    'n', 'o', 'p', 'q', 'r', 's', 't', 'u', 'v', 'w', 'x', 'y', 'z',
    '+', '\\', 0, 0, '\'', 0, 0, ',', '.', '-', '<', 0, 0
};

static const unsigned short layoutQwertyes[] = {
    'a', 'b', 'c', 'd', 'e', 'f', 'g', 'h', 'i', 'j', 'k', 'l', 'm',
    'n', 'o', 'p', 'q', 'r', 's', 't', 'u', 'v', 'w', 'x', 'y', 'z',
    '\'', 0, 0, '+', 0, 0, 0, ',', '.', '-', '<', 0, 0
};

static const unsigned short layoutQwertypt[] = {
    'a', 'b', 'c', 'd', 'e', 'f', 'g', 'h', 'i', 'j', 'k', 'l', 'm',
    'n', 'o', 'p', 'q', 'r', 's', 't', 'u', 'v', 'w', 'x', 'y', 'z',
    '\'', 0, '+', 0, 0, 0, 0, ',', '.', '-', '<', 0, 0
};

static const unsigned short layoutAbnt2Br[] = {
    'a', 'b', 'c', 'd', 'e', 'f', 'g', 'h', 'i', 'j', 'k', 'l', 'm',
    'n', 'o', 'p', 'q', 'r', 's', 't', 'u', 'v', 'w', 'x', 'y', 'z',
    '-', '=', 0, '[', ']', 0, 0, ',', '.', ';', '\\', '/', 0
};

static const unsigned short layoutQwertytr[] = {
    'a', 'b', 'c', 'd', 'e', 'f', 'g', 'h', 'i', 'j', 'k', 'l', 'm',
    'n', 'o', 'p', 'q', 'r', 's', 't', 'u', 'v', 'w', 'x', 'y', 'z',
    '*', '-', 0, 0, ',', 0, 0, 0, 0, '.', '<', 0, 0
};

static const unsigned short layoutJcukenru[] = {
    K_CYR_F, K_CYR_I, K_CYR_S, K_CYR_V, K_CYR_U, K_CYR_A, K_CYR_P, K_CYR_R, K_CYR_SH, K_CYR_O, K_CYR_L, K_CYR_D, K_CYR_SOFT,
    K_CYR_T, K_CYR_SHCH, K_CYR_Z, K_CYR_SHORT_I, K_CYR_K, K_CYR_Y, K_CYR_E, K_CYR_G, K_CYR_M, K_CYR_TS, K_CYR_CH, K_CYR_N, K_CYR_YA,
    '-', '=', K_CYR_KH, K_CYR_HARD, '\\', K_CYR_ZH, K_CYR_EH, K_CYR_B, K_CYR_YU, '.', 0, 0, 0
};

static const unsigned short layoutQwertzcz[] = {
    'a', 'b', 'c', 'd', 'e', 'f', 'g', 'h', 'i', 'j', 'k', 'l', 'm',
    'n', 'o', 'p', 'q', 'r', 's', 't', 'u', 'v', 'w', 'x', 'z', 'y',
    '=', 0, 0, ')', 0, 0, 0, ',', '.', '-', '\\', 0, 0
};

static const unsigned short layoutJisjp[] = {
    'a', 'b', 'c', 'd', 'e', 'f', 'g', 'h', 'i', 'j', 'k', 'l', 'm',
    'n', 'o', 'p', 'q', 'r', 's', 't', 'u', 'v', 'w', 'x', 'y', 'z',
    '-', '^', '@', '[', ']', ';', ':', ',', '.', '/', 0, 0, 0
};

static const unsigned short layoutDvorak[] = {
    'a', 'x', 'j', 'e', '.', 'u', 'i', 'd', 'c', 'h', 't', 'n', 'm',
    'b', 'r', 'l', '\'', 'p', 'o', 'y', 'g', 'k', ',', 'q', 'f', ';',
    '[', ']', '/', '=', '\\', 's', '-', 'w', 'v', 'z', 0, 0, 0
};

static const unsigned short layoutColemak[] = {
    'a', 'b', 'c', 's', 'f', 't', 'd', 'h', 'u', 'n', 'e', 'i', 'm',
    'k', 'y', ';', 'q', 'p', 'r', 'g', 'l', 'v', 'w', 'x', 'j', 'z',
    '-', '=', '[', ']', '\\', 'o', '\'', ',', '.', '/', 0, 0, 0
};
static const unsigned short *const ovaKeyboardLayouts[OVA_KBD_COUNT] = {
    NULL,
    layoutQwerty,
    layoutQwertzde,
    layoutQwertzch,
    layoutAzertyfr,
    layoutQwertyuk,
    layoutAzertybe,
    layoutQwertyse,
    layoutQwertyse,
    layoutQwertyno,
    layoutQwertyse,
    layoutQwertyes,
    layoutQwertyes,
    layoutQwertypt,
    layoutAbnt2Br,
    layoutQwerty,
    layoutQwertytr,
    layoutJcukenru,
    layoutQwertzcz,
    layoutJisjp,
    layoutDvorak,
    layoutColemak,
};

#define OVA_KBD_EXTRA_POSITION (26 + sizeof(OVA_KEYBOARD_SYMBOL_POSITIONS) - 1)

static ID_INLINE int OVA_KeyboardPositionIndex(int key) {
    const char *symbols = OVA_KEYBOARD_SYMBOL_POSITIONS;
    const char *position;
    if (key >= 'a' && key <= 'z') return key - 'a';
    if (key >= K_ISO_EXTRA && key <= K_INTL_YEN) return OVA_KBD_EXTRA_POSITION + key - K_ISO_EXTRA;
    position = key > ' ' && key < 128 ? strchr(symbols, key) : NULL;
    return position ? 26 + (int)(position - symbols) : -1;
}

static ID_INLINE qboolean OVA_KeyboardLayoutKey(int key) {
    return (key >= '0' && key <= '9') || OVA_KeyboardPositionIndex(key) >= 0;
}

static ID_INLINE int OVA_KeyboardBinding(int layout, int physical, int native) {
    int index = OVA_KeyboardPositionIndex(physical);
    if (index < 0) return physical;
    if (layout == OVA_KBD_SYSTEM) {
        if (native >= 'A' && native <= 'Z') native += 'a' - 'A';
        if (native > ' ' && native <= '~') return native;
        if (native >= 0x410 && native <= 0x42f) native += 0x20;
        if (native >= 0x430 && native <= 0x44f) return K_CYR_A + native - 0x430;
        if (native == 0x401 || native == 0x451) return K_CYR_YO;
    } else if (layout > OVA_KBD_SYSTEM && layout < OVA_KBD_COUNT) {
        int mapped = ovaKeyboardLayouts[layout][index];
        if (mapped) return mapped;
    }
    if (index >= 26 && index < (int)OVA_KBD_EXTRA_POSITION)
        return K_OEM_MINUS + index - 26;
    return physical;
}

/* Own a key's translation from its first down to its up. A layout reset
 * clears the table and the client key state in the same event order. */
static ID_INLINE int OVA_KeyboardTransition(int *press, int mapped, qboolean down, qboolean repeat) {
    int key;
    if (down) {
        if (!repeat) *press = mapped;
        return *press;
    }
    key = *press;
    *press = 0;
    return key;
}

#endif
