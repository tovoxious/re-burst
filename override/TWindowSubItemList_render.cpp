// sonar-override: psov3 .text:0x8027ADBC change
// Return to Ragol's item packs (seam/rtr_packs.h): the counter shows the character's own capacity.
#include "rtr_packs.h"

void TWindowSubItemList::render() {
    WindowDrawContext *context = get_draw_context();
    draw_window_frame(context);
    draw_visible_window_entries(this, &entry_list, context);
    draw_selected_list_entry(context);
    draw_blinking_selection(context);
    draw_item_list_capacity(context, item_count, rtr_pack_capacity());
    if (status_display != NULL) {
        status_display->render(context);
    }
    if (scroll_bar != NULL) {
        draw_window_scrollbar(scroll_bar, context, scroll_offset);
    }
}
