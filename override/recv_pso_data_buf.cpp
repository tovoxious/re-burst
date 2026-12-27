// sonar-override: psov3 .text:0x801E405C change
// Return to Ragol: our own message about enemies' places (seam/rtr_enemies.cpp) goes there and not to the handler of the
// number it uses, which is empty. Otherwise the game's lines.
#include "preburst_seam.h"

void recv_pso_data_buf(u8 *cursor, size_t size) {
    char message[128];
    s32 remaining = size;
    game_command_header *command;

    while (remaining > 0) {
        command = (game_command_header *)cursor;
        bswap_client_id_header((G_ClientIDHeader *)command);
        if (command->size != 0) {
            u32 command_size = command->size * 4;
            cursor += command_size;
            remaining -= command_size;
            bswap_client_id_header((G_ClientIDHeader *)command);
        } else {
            bswap_client_id_header((G_ClientIDHeader *)command);
            extended_game_command_header *extended = (extended_game_command_header *)cursor;
            bswap_extended_subcommand_header(extended);
            cursor += extended->size;
            remaining -= extended->size;
            bswap_extended_subcommand_header(extended);
        }

        if (command->size != 0) {
            if (preburst_rtr_enemy_receive(command)) {
                continue;
            }
            preburst_rtr_attack_seen(command);
        }

        for (s32 i = 0; pso_command_dispatch_table[i].command != 0; i++) {
            if ((u8)command->command == pso_command_dispatch_table[i].command) {
                sprintf(message, "RcvPsoDataBuf %d %d", (u8)command->command, (u8)command->size);
                debug_print(message);
                if (pso_command_dispatch_table[i].area_mask & subcommand_area_masks[get_current_floor_area()]) {
                    pso_command_dispatch_table[i].handle(command);
                }
                break;
            }
        }
    }
}
