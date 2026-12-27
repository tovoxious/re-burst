// sonar-override: psov3 .text:0x80014108 change
// Return to Ragol: every copy throws the same dice for a player's attack on an enemy (seam/rtr_enemies.cpp), so all
// players see the same hits, misses and damage. Otherwise the game's lines.
#include "preburst_seam.h"

f32 TObjAction::receive_physical_attack(TObjAction *attacker, f32 scale) {
    Vec hit;
    s32 immune;
    s32 i;
    s32 j;
    f32 scl0;
    f32 dmg;
    f32 elem;
    f32 total;
    f32 d;
    f32 crit;
    f32 lck;
    f32 boss;

    if (attacker == NULL || attacker->get_entity_id() == NO_ENTITY_ID || this->test_actor_flags(ACTOR_FLAG_DEAD)) {
        return 0.0f;
    }
    if (this->test_actor_flags(ACTOR_FLAG_INVULNERABLE) && !this->test_actor_flags(ACTOR_FLAG_HIDDEN)) {
        this->try_apply_damage(&body_center, 0);
        return 0.0f;
    }
    attach_mine_trap(attacker);
    if (this->is_remotely_controlled()) {
        immune = 1;
    } else if (attacker->is_remotely_controlled()) {
        if (this->is_locally_controlled() && ((TObjPlayer *)attacker)->pk_state.is_enabled()) {
            immune = 0;
        } else {
            immune = 1;
        }
    } else {
        immune = 0;
    }
    if (!preburst_rtr_roll(this->entity_id, attacker->get_entity_id(), PREBURST_RTR_ROLL_DAMAGE, &scl0)) {
        scl0 = this->random_ratio();
    }
    dmg = 0.2f * __fmadds(attacker->atp_range, scl0, attacker->atp);
    elem = 0.2f * attacker->get_actor_attack_params_atp_min();
    for (j = 0; j < ARRAY_COUNT(attacker->attack_attributes); j++) {
        switch (this->target_attribute_mask) {
        case TARGET_ATTRIBUTE_NATIVE:
            if (attacker->attack_attributes[j].area == WEAPON_ATTRIBUTE_NATIVE) {
                elem *= FUSED_MUL_ADD(0.01f, attacker->attack_attributes[j].percent, 1.0f);
            }
            break;
        case TARGET_ATTRIBUTE_A_BEAST:
            if (attacker->attack_attributes[j].area == WEAPON_ATTRIBUTE_A_BEAST) {
                elem *= FUSED_MUL_ADD(0.01f, attacker->attack_attributes[j].percent, 1.0f);
            }
            break;
        case TARGET_ATTRIBUTE_MACHINE:
            if (attacker->attack_attributes[j].area == WEAPON_ATTRIBUTE_MACHINE) {
                elem *= FUSED_MUL_ADD(0.01f, attacker->attack_attributes[j].percent, 1.0f);
            }
            break;
        case TARGET_ATTRIBUTE_DARK:
            if (attacker->attack_attributes[j].area == WEAPON_ATTRIBUTE_DARK) {
                elem *= FUSED_MUL_ADD(0.01f, attacker->attack_attributes[j].percent, 1.0f);
            }
            break;
        }
    }
    dmg += elem;
    FUSED_ADD_TO(dmg, attacker->element_attack[ELEMENT_FIRE], (0.01f * (f32)(100 - element_resist[ELEMENT_FIRE])));
    FUSED_ADD_TO(dmg, attacker->element_attack[ELEMENT_THUNDER],
                 (0.01f * (f32)(100 - element_resist[ELEMENT_THUNDER])));
    FUSED_ADD_TO(dmg, attacker->element_attack[ELEMENT_ICE], (0.01f * (f32)(100 - element_resist[ELEMENT_ICE])));
    FUSED_ADD_TO(dmg, attacker->element_attack[ELEMENT_DARK], (0.01f * (f32)(100 - element_resist[ELEMENT_DARK])));
    FUSED_ADD_TO(dmg, attacker->element_attack[ELEMENT_LIGHT], (0.01f * (f32)(100 - element_resist[ELEMENT_LIGHT])));
    total = 0.0f;
    for (i = 0; i < this->body_count; i++) {
        if (bodies[i].flags & COLLISION_BODY_HIT) {
            bodies[i].flags &= ~COLLISION_BODY_HIT;
            VecCopy(&hit, &bodies[i].center);
            d = FUSED_SUB_MUL(dmg, 0.2f, this->dfp) - bodies[i].defense;
            if (d < 0.0f) {
                d = 0.0f;
                this->try_apply_damage(&hit, (s32)d);
            } else {
                d *= scale;
                if (!this->test_actor_flags(ACTOR_FLAG_HIDDEN)) {
                    if (!preburst_rtr_roll(this->entity_id, attacker->get_entity_id(), PREBURST_RTR_ROLL_CRITICAL,
                                           &boss)) {
                        boss = this->random_ratio();
                    }
                    if (attacker->get_entity_id() < FIRST_ENEMY_ID) {
                        crit = boss;
                        crit *= 500.0f;
                    } else {
                        crit = boss;
                        crit *= 200.0f;
                    }
                    lck = attacker->lck;
                    if (100.0f < lck) {
                        lck = 100.0f;
                    }
                    if (crit <= lck) {
                        TEffClitical::create(&hit);
                        play_sound_effect(0x4001A31F, &hit, 0, 0);
                        d *= 1.5f;
                    } else {
                        TEffHit::create(&hit);
                    }
                    this->trigger_switch_attack(&hit);
                    this->try_apply_damage(&hit, (s32)d);
                }
                total += d;
            }
        }
    }
    if (total <= 0.0f) {
        this->actorFlags |= ACTOR_FLAG_ATTACK_MISSED;
        return 0.0f;
    }
    set_actor_flags(ACTOR_FLAG_HIT);
    preburst_rtr_hit_note(this->entity_id, attacker->get_entity_id(), (int)total);
    this->check_heavy_damage_flag(total);
    if (immune == 0) {
        subtract_actor_hp(this, total);
        if (this->hp <= 0) {
            this->actorFlags |= ACTOR_FLAG_DEAD;
        }
    }
    if (immune == 0) {
        this->sync_enemy_state(0);
    }
    if (this->is_locally_controlled()) {
        gain_photon_blast_charge(static_cast<TObjPlayer *>(this)->calc_photon_blast_charge((s32)(20.0f * total)));
    }
    record_local_damage_if_enabled(this, attacker, (s32)total);
    empty_post_damage_hook(this, attacker);
    return total;
}
