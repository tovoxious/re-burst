// sonar-override: psov3 .text:0x800162E0 change
// Return to Ragol: every copy throws the same dice for a player's attack on an enemy (seam/rtr_enemies.cpp), so all
// players see the same hits, misses and damage. Otherwise the game's lines.
#include "preburst_seam.h"

s32 TObjAction::roll_physical_accuracy(TObjAction *attacker, s32 collider, f32 accuracy) {
    f32 v;

    if (attacker == NULL) {
        return 0;
    }
    if (!this->test_actor_flags(ACTOR_FLAG_DEAD | ACTOR_FLAG_INVULNERABLE)) {
        v = 0.01f * __fmsubs(accuracy, (f32)((TObjPlayer *)attacker)->get_ata(), 0.2f * (f32)evp);
        f32 dice;
        if (!preburst_rtr_roll(this->entity_id, attacker->get_entity_id(), PREBURST_RTR_ROLL_HIT, &dice)) {
            dice = 0.0f < v ? this->random_ratio() : 0.0f;
        }
        if (0.0f < v && dice <= v) {
            bodies[collider].flags |= COLLISION_BODY_HIT;
            hit_flags |= 1;
            return 1;
        }
        actorFlags |= ACTOR_FLAG_ATTACK_MISSED;
        preburst_rtr_hit_note(this->entity_id, attacker->get_entity_id(), -1);
    }
    return 0;
}
