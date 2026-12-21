#include <assert.h>
#include "q_shared.h"
#include "ova_keyboard_translate.h"

int main(void) {
    const char *positions = "1234567890qwertyuiopasdfghjklzxcvbnm-=[]\\;',./";
    int layout, i, j;
    int pressed = 0;
    assert(OVA_KeyboardBinding(OVA_KBD_SYSTEM, 'y', 'Z') == 'z');
    assert(OVA_KeyboardBinding(OVA_KBD_SYSTEM, '1', '&') == '1');
    assert(OVA_KeyboardBinding(OVA_KBD_SYSTEM, '/', '-') == '-');
    assert(OVA_KeyboardBinding(OVA_KBD_SYSTEM, '-', 0xdf) == K_OEM_MINUS);
    assert(OVA_KeyboardBinding(OVA_KBD_SYSTEM, '[', 0xfc) == K_OEM_LEFTBRACKET);
    assert(OVA_KeyboardBinding(OVA_KBD_SYSTEM, K_ISO_EXTRA, '<') == '<');
    assert(OVA_KeyboardBinding(OVA_KBD_QWERTY, 'q', 'a') == 'q');
    assert(OVA_KeyboardBinding(OVA_KBD_QWERTY, K_ISO_EXTRA, '\\') == K_ISO_EXTRA);
    assert(OVA_KeyboardBinding(OVA_KBD_QWERTZ_DE, 'y', 'y') == 'z');
    assert(OVA_KeyboardBinding(OVA_KBD_QWERTZ_DE, 'z', 'z') == 'y');
    assert(OVA_KeyboardBinding(OVA_KBD_QWERTZ_DE, '\\', '\\') == '#');
    assert(OVA_KeyboardBinding(OVA_KBD_QWERTZ_CH, '\\', '\\') == '$');
    assert(OVA_KeyboardBinding(OVA_KBD_AZERTY_FR, 'a', 'a') == 'q');
    assert(OVA_KeyboardBinding(OVA_KBD_AZERTY_FR, 'w', 'w') == 'z');
    assert(OVA_KeyboardBinding(OVA_KBD_AZERTY_FR, ';', ';') == 'm');
    assert(OVA_KeyboardBinding(OVA_KBD_AZERTY_FR, '\'', '\'') == K_OEM_APOSTROPHE);

    assert(OVA_KeyboardBinding(OVA_KBD_QWERTY_UK, '\\', 0) == '#');
    assert(OVA_KeyboardBinding(OVA_KBD_AZERTY_BE, 'a', 0) == 'q');
    assert(ovaKeyboardLayouts[OVA_KBD_QWERTY_SE] == ovaKeyboardLayouts[OVA_KBD_QWERTY_FI]);
    assert(OVA_KeyboardBinding(OVA_KBD_QWERTY_ES, ';', 0) == K_OEM_SEMICOLON);
    assert(OVA_KeyboardBinding(OVA_KBD_ABNT2_BR, K_INTL_RO, 0) == '/');
    assert(OVA_KeyboardBinding(OVA_KBD_JIS_JP, K_INTL_YEN, 0) == K_INTL_YEN);
    assert(OVA_KeyboardBinding(OVA_KBD_JCUKEN_RU, 'w', 0) == K_CYR_TS);
    assert(OVA_KeyboardBinding(OVA_KBD_SYSTEM, 'w', 0x426) == K_CYR_TS);
    assert(OVA_KeyboardBinding(OVA_KBD_QWERTZ_CZ, 'y', 0) == 'z');
    assert(OVA_KeyboardBinding(OVA_KBD_DVORAK, 'w', 0) == ',');
    assert(OVA_KeyboardBinding(OVA_KBD_COLEMAK, 'k', 0) == 'e');
    for (layout = OVA_KBD_QWERTY; layout < OVA_KBD_COUNT; ++layout) {
        for (i = 0; positions[i]; ++i) {
            const int mapped = OVA_KeyboardBinding(layout, positions[i], 0);
            assert(mapped != OVA_KeyboardBinding(layout, K_ISO_EXTRA, 0));
            for (j = i + 1; positions[j]; ++j)
                assert(mapped != OVA_KeyboardBinding(layout, positions[j], 0));
        }
    }
    assert(OVA_KeyboardTransition(&pressed, 'w', qtrue, qfalse) == 'w');
    assert(OVA_KeyboardTransition(&pressed, 'z', qtrue, qtrue) == 'w');
    assert(OVA_KeyboardTransition(&pressed, 'z', qfalse, qfalse) == 'w');
    assert(OVA_KeyboardTransition(&pressed, 'z', qtrue, qtrue) == 0);
    assert(OVA_KeyboardTransition(&pressed, 'z', qfalse, qfalse) == 0);
    return 0;
}
