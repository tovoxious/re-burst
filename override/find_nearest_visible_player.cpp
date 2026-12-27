// sonar-override: psov3 .text:0x800115C4 change
// Return to Ragol: an enemy that another player's copy leads goes after the player that copy says
// (seam/rtr_enemies.cpp). Otherwise the game's lines.
#include "preburst_seam.h"

u16 find_nearest_visible_player(TObjAction *searcher, Vec *direction, f32 range) {
    f32 best = range * range;
    u16 result = NO_ENTITY_ID;
    Vec diff = nearest_player_zero_vec;
    f32 dist;
    TObjPlayer *player;
    s32 i;
    uint32_t told;
    if (searcher->entity_id >= FIRST_ENEMY_ID && searcher->entity_id < FIRST_OBJECT_ID &&
        preburst_rtr_enemy_target(searcher->entity_id, &told)) {
        player = told < FIRST_ENEMY_ID ? get_player_by_client_id(told) : NULL;
        if (player == NULL || (player->actorFlags & (ACTOR_FLAG_DEAD | ACTOR_FLAG_HIDDEN)) ||
            player->get_floor() != get_current_floor()) {
            return NO_ENTITY_ID;
        }
        if (direction != NULL) {
            VecCopy(direction, &player->body_center);
            subtract_vector(direction, &searcher->body_center);
        }
        return player->entity_id;
    }
    for (i = 0; i < registered_player_count; i++) {
        player = TObjPlayer::get_player_data(i);
        if (player != NULL && player->entity_id < FIRST_ENEMY_ID &&
            !(player->actorFlags & (ACTOR_FLAG_DEAD | ACTOR_FLAG_HIDDEN))) {
            if (player->get_floor() == get_current_floor()) {
                VecCopy(&diff, &player->body_center);
                subtract_vector(&diff, &searcher->body_center);
                dist = (diff.x * diff.x) + (diff.z * diff.z);
                if (dist < best && check_path_obstructed(searcher, &player->body_center) == 0) {
                    best = dist;
                    result = player->entity_id;
                    if (direction != NULL) {
                        VecCopy(direction, &diff);
                    }
                }
            }
        }
    }
    return result;
}
