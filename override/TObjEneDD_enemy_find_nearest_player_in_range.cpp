// sonar-override: psov3 .text:0x800BB664 change
// Return to Ragol: a wolf or a mothmant that another player's copy leads goes after the player that copy says, and the
// choice of one led here is told to the others (seam/rtr_enemies.cpp). Otherwise the game's lines.
#include "preburst_seam.h"

u16 TObjEneDD::enemy_find_nearest_player_in_range(f32 range) {
    uint32_t told;
    u16 id;
    if (preburst_rtr_enemy_target(this->entity_id, &told)) {
        TObjPlayer *player = told < FIRST_ENEMY_ID ? get_player_by_client_id(told) : NULL;
        id = player != NULL && !(player->actorFlags & (ACTOR_FLAG_DEAD | ACTOR_FLAG_HIDDEN)) &&
                     player->get_floor() == get_current_floor()
                 ? player->entity_id
                 : NO_ENTITY_ID;
    } else {
        id = this->enemy_nearest_visible_player_sq(range * range);
    }
    preburst_rtr_enemy_picked(this->entity_id, id);
    return id;
}
