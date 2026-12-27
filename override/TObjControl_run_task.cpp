// sonar-override: psov3 .text:0x800F5EE0 change
// Return to Ragol: an enemy that another player's copy leads attacks when that copy says, with the same attack
// (seam/rtr_enemies.cpp). Otherwise the game's lines.
#include "preburst_seam.h"

void TObjControl::run_task() {
    s16 mode;
    TObjAction *enemy;
    ControllerInputContext *input;
    int told;

    enemy = (TObjAction *)m_down;
    if (enemy == NULL) {
        queue_destruction();
        return;
    }
    if (!check_demo_mode()) {
        if (enemy->is_actor_dead()) {
            enemy->resume_update();
            enemy->run_death_reaction();
            return;
        }
        enemy->update_attack_stat_status();
        enemy->update_defense_stat_status();
        if (enemy->update_evp_status() == 0) {
            enemy->update_flag30_timer();
            if ((enemy->update_action_hold_status() != 0) || (enemy->update_shock_clock() != 0) ||
                (enemy->update_movement_status() != 0)) {
                submit_cursor_candidate(enemy, -1);
                minimap_render_dot(&enemy->position, RADAR_ENEMY_COLOR, 1, 0);
                enemy->refresh_target();
                enemy->pause_update();
                return;
            }
            enemy->resume_update();
        }
        if (enemy->was_hit()) {
            enemy->run_hit_reaction();
            return;
        }
        if (enemy->should_run_miss_reaction() != 0) {
            enemy->run_miss_reaction();
            return;
        }
        if (!(enemy->actorFlags & 0x600000)) {
            if (enemy->controller_input != NULL) {
                m_decision_mode = DECISION_MODE_CONTROLLER_INPUT;
            } else {
                m_decision_mode = DECISION_MODE_AI;
            }
            mode = m_decision_mode;
            switch (mode) {
            case DECISION_MODE_CONTROLLER_INPUT:
                input = enemy->controller_input;
                if (input->pressed_buttons & BUTTON_A) {
                    enemy->run_attack_action();
                    return;
                }
                if (input->stick_magnitude > 0.1f) {
                    enemy->run_move_action();
                    return;
                }
                enemy->run_idle_action();
                break;
            case DECISION_MODE_UNUSED:
            case DECISION_MODE_AI:
                enemy->refresh_target();
                told = preburst_rtr_enemy_told(enemy);
                if (told == 1) {
                    return;
                }
                if (enemy->has_no_target()) {
                    enemy->run_idle_action();
                    return;
                }
                if (enemy->test_flag_1000()) {
                    enemy->run_move_action();
                    return;
                }
                if (told != 0 && enemy->is_target_in_attack_range() != 0) {
                    preburst_rtr_enemy_begins(enemy);
                    enemy->run_attack_action();
                    preburst_rtr_enemy_struck(enemy);
                    return;
                }
                enemy->run_move_action();
                break;
            }
        }
    }
}
