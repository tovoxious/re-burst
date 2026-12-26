// sonar-override: psov3 .text:0x8027AD5C change
// Return to Ragol's item packs (seam/rtr_packs.h): 51 rows in place of 36, for 45 items, the five battle items and the
// meseta.
#include "rtr_packs.h"

TWindowSubItemList *create_sub_item_list_window(const NJS_POINT2 *anchor, const NJS_POINT2 *position, s32 client) {
    set_menu_icon_line_params(position, rtr_most_items + 6);
    return new TWindowSubItemList(anchor, client);
}
