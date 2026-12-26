// sonar-override: psov3 .text:0x8011CE40 change
// Return to Ragol: its item table, with the pointers of a 64-bit host, takes 67,168 bytes, more than the console's
// 0x10000. The size is only the loader's own buffers. importer/walk.cpp's item_pmt_buffer is the same number.
void load_item_pmt() {
    RelocatedFile *p = new RelocatedFile(item_pmt_filename_descriptor, 0x20000);
    item_pmt = p;
    if (p != NULL) {
        item_pmt_tbl = (ItemPmt *)p->get_root();
    }
}
