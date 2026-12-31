// sonar-override: psov3 .text:0x80278E48 change
// Return to Ragol's item packs (seam/rtr_packs.h): 46 rows in place of 31, for 45 items and the weapon in use.
#include "rtr_packs.h"

TWindowSubEquipKind *create_equip_kind_window(const NJS_POINT2 *position, const NJS_POINT2 *size, s32 client) {
    set_menu_icon_line_params(size, rtr_most_items + 1);
    return new TWindowSubEquipKind(position, client);
}
