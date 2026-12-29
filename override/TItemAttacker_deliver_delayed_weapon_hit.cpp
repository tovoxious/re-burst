// sonar-override: psov3 .text:0x801031CC change
// Return to Ragol: whether an enemy got out of a shot's way is up to the shooter's copy (seam/rtr_enemies.cpp): each
// copy has it a little elsewhere, so one showed a miss and the other a hit. Otherwise the game's lines.
#include "preburst_seam.h"
#include "pso/system/memory.h"
#include "pso/weapon/TItemAttacker.h"
#include "pso/system/vector.h"
#include "types.h"
#include "pso/network/TLobby.h"
#include "pso/player/TObjPlayer.h"
#include "pso/item/TItem.h"
#include "pso/player/PlayerCommands.h"
#include "pso/object/base/ActorCollision.h"
#include "pso/system/task/TObject.h"
#include "pso/boss/darkfalz/TOBoss4Rock.h"
#include "pso/item/TItemTimer.h"
#include "pso/weapon/TItemWeapon.h"
#include "pso/render/render_util.h"
#include "pso/player/PlayerSlots.h"
#include "pso/object/base/CollisionActorLookup.h"
#include "pso/object/base/EntityId.h"

void TItemAttacker::deliver_delayed_weapon_hit() {
    TObjAction *target;
    Vec *target_body;
    TObjPlayer *player;
    TItem *item;
    if (done != 0) {
        return;
    }
    target = resolve_hittable_target(hit.target, hit.collider);
    if (target != NULL) {
        target_body = &target->bodies[hit.collider].center;
        const int end = preburst_rtr_shot_ends(this, !(horizontal_distance_squared(&target_pos, target_body) < 64.0f));
        if (end == PREBURST_RTR_SHOT_WAITS) {
            spawn_item_timer(this, deliver_attacker_timer_hit, 1);
            return;
        }
        preburst_rtr_shot_lands(this);
        if (end == PREBURST_RTR_SHOT_HITS) {
            player = get_player_by_client_id(hit.source);
            item = find_item_by_id(hit.weapon);
            if ((player != NULL) && (item != NULL)) {
                ((TItemWeapon *)item)->deliver_hit(player, target, hit.kind, hit.damage, hit.collider);
            }
        } else {
            preburst_rtr_hit_note(hit.target, hit.source, -2);
            if (horizontal_distance_squared(target_body, &origin) < horizontal_distance_squared(&target_pos, &origin)) {
                target->show_miss_for_collider(hit.collider);
            }
        }
        preburst_rtr_shot_lands(NULL);
    }
    done = 1;
}
