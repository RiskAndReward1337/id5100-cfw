/* Top-MENU slots (notes/MENU-NATIVE.md "Slots"): head 1.28+ points three
 * stock-blank label rows at text inside the display block, so MAIN names its
 * own MENU entries without another head change. MAIN writes the text while
 * the top MENU is built; nothing else needs it then (the APRS draw lists that
 * share the block tail are not shown on MENU). tools/controller/build_aprs_head.py
 * reads these values from this file. */
#ifndef ID5100_MENU_SLOTS_H
#define ID5100_MENU_SLOTS_H

#define MENU_SLOT_COUNT 3u
#define MENU_SLOT_ROW0 101u          /* label rows, one per slot */
#define MENU_SLOT_ROW1 104u
#define MENU_SLOT_ROW2 148u
#define MENU_SLOT_OFFSET 0x3f0u      /* display block offset of slot 0 */
#define MENU_SLOT_TEXT 12u           /* each string, NUL included */
#define MENU_SLOT_BYTES 24u          /* upper-case title text, then icon byte + mixed case */
#define MENU_SLOT_HEAD_BLOCK 0x20001850u /* the head's published copy of the block */

typedef char menu_slots_below_marker[MENU_SLOT_OFFSET + MENU_SLOT_COUNT * MENU_SLOT_BYTES <= 0x440u ? 1 : -1];
#endif
