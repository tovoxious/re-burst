// sonar-override: psov3 .text:0x800BBA98 change
// Return to Ragol: a wolf that another player's copy leads does what that copy says instead of choosing by itself
// (seam/rtr_enemies.cpp). Otherwise the game's lines.
#include "preburst_seam.h"

void TObjEneDD::update_action_state() {
    if (preburst_rtr_enemy_mode_told(this) != 1 && !has_action_state_changed()) {
        dispatch_action(mode, ENEMY_STATE_DECIDE);
    }
    dispatch_action(mode, ENEMY_STATE_UPDATE);
    save_mode();
    preburst_rtr_enemy_mode_done(this);
}
