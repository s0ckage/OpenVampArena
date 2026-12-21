#include <assert.h>
#include <string.h>
#include "q_shared.h"
#include "ova_name_style.h"

void QDECL Com_Printf(const char *message, ...) {
    (void)message;
    abort();
}

void QDECL Com_Error(int level, const char *message, ...) {
    (void)level;
    (void)message;
    abort();
}

int main(void) {
    ovaTextCursor_t cursor;
    ovaTextGlyph_t glyph;
    char plain[32];
    const char *formatted = "^#abcdef^Y123456A^yFEDCBA\xc3\xa4 C^ZD";

    assert(OVA_TextValidate(formatted, 255, 40, 0));
    assert(OVA_TextVisible(formatted) == 5);
    OVA_TextBegin(&cursor, formatted, OVA_TEXT_STATIC);
    assert(OVA_TextNext(&cursor, &glyph) && glyph.scalar == 'A');
    assert(glyph.face == 0xabcdef && glyph.background == 0x123456);
    assert(OVA_TextNext(&cursor, &glyph) && glyph.scalar == 0xe4);
    assert(glyph.background == 0xfedcba);
    assert(OVA_TextNext(&cursor, &glyph) && glyph.scalar == ' ');
    assert(glyph.background == 0x123456);
    assert(OVA_TextNext(&cursor, &glyph) && glyph.scalar == 'C');
    assert(glyph.background == 0x123456);
    assert(OVA_TextNext(&cursor, &glyph) && glyph.scalar == 'D');
    assert(glyph.background == OVA_NO_INK);
    assert(!OVA_TextNext(&cursor, &glyph));

    OVA_TextBegin(&cursor, "^FOne^fTwo^N!", 512);
    assert(OVA_TextNext(&cursor, &glyph) && glyph.scalar == 'T');
    OVA_TextPlain(plain, sizeof(plain), "^FOne^fTwo^N!");
    assert(strcmp(plain, "OneTwo!") == 0);
    OVA_PlainPlayerName(plain, sizeof(plain), "^5[ ^F^1S\xc3\xb6" "cke^f^8S\xc3\xb6" "cke^N ]");
    assert(strcmp(plain, "[ S\xc3\xb6" "cke ]") == 0);
    OVA_PlainPlayerName(plain, sizeof(plain), "^F^f^#ABCDEFOnly second^N");
    assert(strcmp(plain, "Only second") == 0);
    strcpy(plain, "^f^2\xc3\xa4" "bc^N");
    OVA_PlainPlayerName(plain, sizeof(plain), plain);
    assert(strcmp(plain, "\xc3\xa4" "bc") == 0);
    OVA_PlainPlayerName(plain, 3, "^1A\xc3\xa4" "B");
    assert(strcmp(plain, "A") == 0);
    OVA_TextBegin(&cursor, "^x336699^BA^Y202020B^NC", OVA_TEXT_STATIC);
    assert(OVA_TextNext(&cursor, &glyph) && glyph.face == 0x336699 && glyph.pulse == 0);
    assert(OVA_TextNext(&cursor, &glyph) && glyph.background == 0x202020);
    assert(OVA_TextNext(&cursor, &glyph) && glyph.background == OVA_NO_INK);

    assert(!OVA_TextValidate("A^y12345", 255, 40, 0));
    assert(!OVA_TextValidate("A^Y1234x6", 255, 40, 0));
    assert(!OVA_TextValidate("A^#", 255, 40, 0));
    assert(!OVA_TextValidate("A^x123", 255, 40, 0));
    return 0;
}
