// sonar-override: psov3 .text:0x80103368 change
// Return to Ragol: a shot keeps the dice of the attack that fired it (seam/rtr_enemies.cpp): in the other copy the
// player's next attack may come before it ends. Otherwise the game's lines.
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

TItemAttacker::TItemAttacker(TObject *parent, const Vec *position, s32 frames, DelayedWeaponHit *attack_record)
    : TObject(parent) {
    TObjColli *entity;
    m_name = name;
    preburst_rtr_shot_made(this, attack_record->source, attack_record->target);
    this->hit.copy_from(attack_record);
    done = 0;
    VecCopy(&this->origin, position);
    entity = find_entity_by_id(this->hit.target);
    if (entity != NULL) {
        VecCopy(&target_pos, &entity->bodies[this->hit.collider].center);
    } else {
        done = 1;
    }
}
