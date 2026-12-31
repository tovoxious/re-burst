// sonar-override: psov3 .text:0x8010E59C change
// S-Rank names as in Return to Ragol 1.3.2c8 and later: a named S-Rank, one whose row has a name of its own, shows only
// that name. The others show the letters typed for them in front, and no space where nothing was typed.
void TItemData::format_item_name(char *buf) {
    const char *slot;
    const char *name;
    s32 *pmt;
    UnitPmtEntry *unit;
    s8 tmp[10];
    s8 sign[3];
    s16 lim;
    s16 v;
    u8 t;
    if (buf == NULL) {
        return;
    }
    if (data1.data_u8[0] == ITEM_TYPE_MESETA) {
        sprintf(buf, "%d%s", data2.meseta, TWindowSubStatusDisp::get_meseta_unit());
        return;
    }
    pmt = (s32 *)lookup_item_pmt_record(data1.data_u8);
    if (pmt != NULL) {
        name = get_text_collection(*pmt);
    } else {
        name = get_text_collection(0x1F4);
    }
    if (is_wrapped()) {
        sprintf(buf, "%s", get_text_collection(0x77));
        return;
    }
    t = data1.data_u8[0];
    if (t == ITEM_TYPE_WEAPON) {
        if (is_custom_name_srank()) {
            memset(tmp, 0, sizeof(tmp));
            decode_packed_name_chars(tmp);
            // The texts of the plain types' names; without a row the letters show too.
            const bool plain = pmt == NULL || (*pmt >= 357 && *pmt <= 381) || (*pmt >= 455 && *pmt <= 459);
            const char *letters = plain ? reinterpret_cast<const char *>(&tmp[1]) : "";
            if (plain && tmp[0] - 'A' == 1) {
                name = "";
            }
            const char *space = *letters != 0 && *name != 0 ? " " : "";
            if (data1.data_u8[3] != 0) {
                sprintf(buf, "%s%s%s +%d", letters, space, name, data1.data_u8[3]);
            } else {
                sprintf(buf, "%s%s%s", letters, space, name);
            }
            return;
        }
        slot = get_item_by_slot_flag(data1.data_u8[4]);
        if (is_rare_item()) {
            if (check_item_flags() == 1) {
                if (data1.data_u8[3] != 0) {
                    sprintf(buf, "%s +%d", name, data1.data_u8[3]);
                } else {
                    sprintf(buf, "%s", name);
                }
            } else {
                sprintf(buf, "%s", get_text_collection(0x17E));
            }
            return;
        }
        if (*slot != 0) {
            if (data1.data_u8[3] != 0) {
                sprintf(buf, "%s %s +%d", slot, name, data1.data_u8[3]);
            } else {
                sprintf(buf, "%s %s", slot, name);
            }
        } else if (data1.data_u8[3] != 0) {
            sprintf(buf, "%s +%d", name, data1.data_u8[3]);
        } else {
            sprintf(buf, "%s", name);
        }
    } else if (t == ITEM_TYPE_TOOL && data1.data_u8[1] == TOOL_GROUP_TECHNIQUE_DISK) {
        u8 f = data1.data_u8[4];
        if (f < TECHNIQUE_COUNT) {
            switch (f) {
            case TECHNIQUE_RYUKER:
            case TECHNIQUE_REVERSER:
                if (current_language == LANGUAGE_JAPANESE) {
                    sprintf(buf, "%s%s", get_technique_name(f), name);
                } else {
                    sprintf(buf, "%s%s", name, get_technique_name(f));
                }
                break;
            default:
                if (current_language == LANGUAGE_JAPANESE) {
                    sprintf(buf, "%sLV%d%s", get_technique_name(f), data1.data_u8[2] + 1, name);
                } else {
                    sprintf(buf, "%s%s Lv.%d", name, get_technique_name(f), data1.data_u8[2] + 1);
                }
                break;
            }
        } else {
            sprintf(buf, name);
        }
    } else if (t == ITEM_TYPE_ARMOR && data1.data_u8[1] == ARMOR_GROUP_UNIT) {
        memset(sign, 0, sizeof(sign));
        unit = static_cast<UnitPmtEntry *>(lookup_item_pmt_record(data1.data_u8));
        if (unit != NULL) {
            lim = unit->modifier_amount;
            v = get_unit_modifier(this);
            if (v < -lim) {
                sign[0] = '-';
                sign[1] = '-';
            } else if (v < 0) {
                sign[0] = '-';
            } else if (v == 0) {
                sign[0] = 0;
            } else if (v <= lim) {
                sign[0] = '+';
            } else if (lim < v) {
                sign[0] = '+';
                sign[1] = '+';
            }
        }
        sprintf(buf, "%s%s", name, sign);
    } else {
        sprintf(buf, name);
    }
}
