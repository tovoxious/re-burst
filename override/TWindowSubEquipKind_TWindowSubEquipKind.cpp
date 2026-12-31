// sonar-override: psov3 .text:0x80278FE0 change
// Return to Ragol's item packs (seam/rtr_packs.h): 46 rows in place of 31, for 45 items and the weapon in use.
#include "rtr_packs.h"

TWindowSubEquipKind::TWindowSubEquipKind(const NJS_POINT2 *position, s32 client)
    : TWindowMenuIconLine(position, rtr_most_items + 1, client) {
    m_name = class_name;
    create_menu_scroll_bar();
    trade_state = 4;
    state_timer = 0;
}
