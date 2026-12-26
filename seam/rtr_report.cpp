// SPDX-License-Identifier: GPL-3.0-or-later
// A report of the game's data as the running game reads it (adapter/preburst_port.c, --rtr-report <file>), for
// rtr/tools/compare_report.py to compare with the disc's. Once Pioneer 2 of Episode I stands in the offline game, it
// writes a line "kind<TAB>id<TAB>field<TAB>value" for each item's name and each weapon's ATP, through the game's own
// lookups; each Episode I enemy slot's HP, ATP and EXP in the four difficulties; and each enemy's rare drop for the
// four difficulties and ten section IDs. The last two load the game's tables for each difficulty as a new game does,
// and load the running game's again after. Written once; nothing is read or loaded when no report was asked for.
#include "preburst_seam.h"

#include "pso/enemy/BattleParamTables.h"
#include "pso/enemy/BattleParameters.h"
#include "pso/enemy/EnemyRtIndex.h"
#include "pso/item/MaterialStats.h"
#include "pso/item/drop/TItemDrop.h"
#include "pso/item/item_pmt.h"
#include "pso/map/FloorArea.h"
#include "pso/map/FloorTransition.h"
#include "pso/network/client_id.h"
#include "pso/player/LocalClientId.h"
#include "pso/player/PlayerSlots.h"
#include "pso/player/TObjPlayer.h"
#include "pso/system/MainPhaseState.h"
#include "pso/ui/TLevelSelect.h"
#include "pso/ui/keyboard/SystemBootInit.h"

#include <cstdio>

namespace {

constexpr s32 offline_game_phase = 14;
constexpr int settle_updates = 300; // after Pioneer 2 first stands, so no load of its own is under way
constexpr s32 difficulties = 4;
constexpr s32 section_ids = 10;
constexpr s32 enemy_slots = 96;

const char* report_path;
int stood;

void name_line(std::FILE* out, const char* kind, unsigned code, int digits, const void* record) {
    const s32 id = *static_cast<const s32*>(record); // each ItemPMT record starts with its text's index
    std::fprintf(out, "%s\t%0*X\tname\t%s\n", kind, digits, code, get_text_collection(id));
}

// The last group of the weapons and of the tools holds the one record the lookups give for an unknown item.
void report_items(std::FILE* out) {
    for (int group = 0; group <= 170; ++group) {
        for (int i = 0; i < item_pmt_tbl->weapons[group].count; ++i) {
            // The lookup has no record for group 0, the bare hands, so that one is read from the table.
            const WeaponParams* weapon =
                group == 0 ? &item_pmt_tbl->weapons[0].records[i] : get_item_pmt_record(group, i);
            const unsigned code = static_cast<unsigned>(group << 8 | i);
            name_line(out, "weapon", code, 6, weapon);
            std::fprintf(out, "weapon\t%06X\tatp_min\t%d\n", code, weapon->atp_min);
            std::fprintf(out, "weapon\t%06X\tatp_max\t%d\n", code, weapon->atp_max);
        }
    }
    for (int group = 1; group <= 2; ++group) {
        for (int i = 0; i < item_pmt_tbl->armors[group - 1].count; ++i)
            name_line(out, "armor", 0x010000u | static_cast<unsigned>(group << 8 | i), 6,
                      get_armor_pmt_record(group, i));
    }
    for (int i = 0; i < item_pmt_tbl->units->count; ++i)
        name_line(out, "unit", 0x010300u | static_cast<unsigned>(i), 6, get_pmt_record_by_index(i));
    for (int i = 0; i < item_pmt_tbl->mags->count; ++i)
        name_line(out, "mag", 0x0200u | static_cast<unsigned>(i), 4, get_pmt_record(i));
    for (int group = 0; group <= 24; ++group) {
        for (int i = 0; i < item_pmt_tbl->tools[group].count; ++i)
            name_line(out, "tool", 0x030000u | static_cast<unsigned>(group << 8 | i), 6,
                      get_pmt_record_by_type_id(group, i));
    }
}

void report_enemies(std::FILE* out) {
    const s32 before = battle_parameter_difficulty;
    for (s32 difficulty = 0; difficulty < difficulties; ++difficulty) {
        battle_parameter_difficulty = difficulty;
        load_battle_param_entry();
        for (s32 slot = 0; slot < enemy_slots; ++slot) {
            const player_stats* enemy = get_battle_param_stats(difficulty, slot);
            std::fprintf(out, "enemy\t%d:%d\thp\t%d\n", difficulty, slot, static_cast<u16>(enemy->stats.hp));
            std::fprintf(out, "enemy\t%d:%d\tatp\t%d\n", difficulty, slot, static_cast<u16>(enemy->stats.atp));
            std::fprintf(out, "enemy\t%d:%d\texp\t%d\n", difficulty, slot, enemy->exp);
        }
    }
    battle_parameter_difficulty = before;
    load_battle_param_entry();
}

void report_drops(std::FILE* out) {
    const s32 difficulty_before = game_difficulty_selection;
    const s32 section_before = TItemDrop::section_id;
    for (s32 difficulty = 0; difficulty < difficulties; ++difficulty) {
        for (s32 section = 0; section < section_ids; ++section) {
            game_difficulty_selection = difficulty;
            TItemDrop::section_id = section;
            TItemDrop::load_drop_tables();
            for (s32 enemy = 1; enemy < RT_INDEX_COUNT; ++enemy) {
                const ItemDropRareEntry& entry = TItemDrop::rare_item_table_file->enemy_items[enemy];
                std::fprintf(out, "drop\t%d:%d:%d\titem\t%02X%02X%02X\n", difficulty, section, enemy, entry.type[0],
                             entry.type[1], entry.type[2]);
                std::fprintf(out, "drop\t%d:%d:%d\tchance\t%d\n", difficulty, section, enemy, entry.chance);
            }
        }
    }
    game_difficulty_selection = difficulty_before;
    TItemDrop::section_id = section_before;
    TItemDrop::load_drop_tables();
}

} // namespace

extern "C" void preburst_rtr_report_start(const char* path) { report_path = path; }

extern "C" void preburst_rtr_report_poll(void) {
    if (report_path == nullptr || main_phase_state.cur != offline_game_phase || get_current_floor() != 0 ||
        is_area_change_pending() != 0 || get_player_by_client_id(local_client_id) == NULL || ++stood < settle_updates)
        return;
    std::FILE* out = std::fopen(report_path, "wb");
    if (out == nullptr) {
        std::fprintf(stderr, "preburst_port: --rtr-report: cannot write %s\n", report_path);
    } else {
        report_items(out);
        report_enemies(out);
        report_drops(out);
        std::fputs("end\t0\tcomplete\t1\n", out);
        std::fclose(out);
        std::printf("preburst_rtr_report: written\n");
    }
    report_path = nullptr;
}
