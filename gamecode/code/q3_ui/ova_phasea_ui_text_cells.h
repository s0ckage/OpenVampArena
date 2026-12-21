/* OpenVampArena Phase A, GPL-2.0-or-later. UI only.
 * Decode existing UTF8 glyphs without changing atlas pixels or metrics.
 * Invalid/single-byte legacy text retains its original byte cell. */
#ifndef OVA_PHASEA_UI_TEXT_CELLS_H
#define OVA_PHASEA_UI_TEXT_CELLS_H
#include "../qcommon/ova_name_style.h"
int OVA_UINextTextCode(const unsigned char **cursor);
int OVA_UIVisibleCells(const char *text);
/* Q3LCC/q3asm retains named header functions across translation units.
 * Emit one implementation in ui_atoms; other UI sources use declarations. */
#ifdef OVA_UI_TEXT_CELLS_IMPLEMENTATION
int OVA_UINextTextCode(const unsigned char **cursor) {
    const char *p=(const char*)*cursor;int result=OVA_TextScalar(&p);*cursor=(const unsigned char*)p;return result;
}
int OVA_UIVisibleCells(const char *text) {return OVA_TextVisible(text);}
#endif /* implementation */
#endif
