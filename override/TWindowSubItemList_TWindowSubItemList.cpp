// sonar-override: psov3 .text:0x8027AEDC change
// Return to Ragol's item packs (seam/rtr_packs.h): 51 rows in place of 36, for 45 items, the five battle items and the
// meseta.
#include "rtr_packs.h"

TWindowSubItemList::TWindowSubItemList(const NJS_POINT2 *position, s32 client)
    : TWindowMenuIconLine(position, rtr_most_items + 6, client) {
    m_name = class_name;
    ensure_status_display(TWindowSubStatusDisp::get_message_10(TEXT_MENU_ITEM_LIST_TITLE));
    create_menu_scroll_bar();
    reset_selected();
    item_count = 0;
}
