// sonar-override: psov3 .text:0x80015DE8 change
// Return to Ragol: every copy throws the same dice for a player's attack on an enemy (seam/rtr_enemies.cpp), so all
// players see the same hits, misses and damage. Otherwise the game's lines.
#include "preburst_seam.h"

int TObjAction::calc_distance_accuracy_penalty(TObjAction *attacker, CollisionBody *body, const Vec *origin,
                                               float multiplier) {
    Vec delta;
    if (attacker && body && !(this->actorFlags & ACTOR_FLAG_INVULNERABLE)) {
        float chance =
            0.01f * __fmsubs(multiplier, (float)((TObjPlayer *)attacker)->get_ata(), 0.2f * (float)this->evp);
        VecCopy(&delta, &body->center);
        if (!attacker->has_target_attribute(0x20)) {
            if (origin) {
                subtract_vector(&delta, origin);
            } else {
                subtract_vector(&delta, &attacker->position);
            }
            const float squared = delta.x * delta.x + delta.z * delta.z;
            const float dist = newton_sqrtf(squared);
            float pen = (float)(dist * accuracy_distance_penalty_scale);
            pen *= 0.33333334f;
            chance -= pen;
        }
        float dice;
        if (!preburst_rtr_roll(this->entity_id, attacker->get_entity_id(), PREBURST_RTR_ROLL_HIT, &dice)) {
            dice = 0.0f < chance ? this->random_ratio() : 0.0f;
        }
        if (0.0f < chance && dice <= chance) {
            body->flags |= COLLISION_BODY_HIT;
            attach_mine_trap(attacker);
            this->hit_flags |= 2;
            return 1;
        }
        this->actorFlags |= ACTOR_FLAG_ATTACK_MISSED;
        VecCopy(&delta, &body->center);
        this->show_miss_popup(&delta);
        preburst_rtr_hit_note(this->entity_id, attacker->get_entity_id(), -1);
    }
    return 0;
}
