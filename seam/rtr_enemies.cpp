// SPDX-License-Identifier: GPL-3.0-or-later
// Enemies in the same place for everyone in a room (rtr_enemy_rules.hpp says who moves them). For now the Forest only,
// with one player at each copy. The original's messages stay as they are: damage, status and death are its own.
//
// After each update of the game (override/main.cpp) every living enemy is looked at. The copy that leads it sends its
// place in a message of ours; the others go after that place, and get the player it is after from the leader
// (find_nearest_visible_player), so that their own game turns, walks and strikes the same way.
//
// The check (--rtr-enemy-check) needs two copies: both go to Forest 1 and to its first enemies, one some seconds after
// the other, the enemies' places are printed with the PC's clock, and rtr/tools/two_copies.py compares them.
#include "preburst_seam.h"
#include "rtr_enemy_rules.hpp"

#include "pso/camera/TCameraCtrl.h"
#include "pso/enemy/EnemyFactoryTables.h"
#include "pso/enemy/EnemyRtIndex.h"
#include "pso/enemy/TObjEnemy.h"
#include "pso/enemy/beast/TObjEneZako.h"
#include "pso/enemy/lappy/TObjEneLappy.h"
#include "pso/enemy/moja/TObjEneMoja.h"
#include "pso/enemy/wolf/TObjEneBm5Wolf.h"
#include "pso/map/CsnQuery.h"
#include "pso/map/FloorArea.h"
#include "pso/map/FloorMapSelection.h"
#include "pso/map/FloorPopulation.h"
#include "pso/map/FloorTransition.h"
#include "pso/map/MapSetData.h"
#include "pso/network/TLobby.h"
#include "pso/network/client_id.h"
#include "pso/network/protocol/subcmd_6x.h"
#include "pso/npc/NpcPartnerControl.h"
#include "pso/object/base/CollisionActorLookup.h"
#include "pso/object/base/EntityId.h"
#include "pso/player/PlayerCommands.h"
#include "pso/player/PlayerSlots.h"
#include "pso/player/TObjPlayer.h"
#include "pso/ui/keyboard/SystemBootInit.h"
#include "pso/weapon/TItemAttacker.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <tuple>
#include <vector>

extern AttackParams** moja_attack_params;

namespace {

using rtr_enemies::Enemy;
using rtr_enemies::nobody;
using rtr_enemies::Place;
using rtr_enemies::Word;

// 6x9E, a camera's shutter: the game's handler is empty and the server passes it on. The mark tells ours apart. A
// number the game does not have (6xD0) made newserv end the connection.
constexpr u8 our_subcommand = 0x9E;
constexpr u16 our_mark = 0x5274;
constexpr int most_words = 16;

struct Message : game_subcommand {
    G_ClientIDHeader header;
    u8 floor;
    u8 count;
    u16 mark;
    u16 attacks; // how many the sender made, for the same dice
    u16 unused;
    Word words[most_words];
};
constexpr u16 our_ending_mark = 0x5275; // of the other message: how a shot ended
struct Ending : game_subcommand {
    G_ClientIDHeader header;
    u8 floor;
    u8 moved;
    u16 mark;
    u16 attack;
    u16 number;
    u16 enemy;
    u16 unused;
};
static_assert(sizeof(Ending) == 16);
constexpr size_t message_head = sizeof(Message) - sizeof(Word) * most_words;
static_assert(sizeof(Message) == message_head + sizeof(Word) * most_words && message_head == 12);
static_assert(sizeof(Message) / 4 <= 255);

// The game's headers make isfinite and fabs macros.
bool number(f32 value) { return value > -1.0e6f && value < 1.0e6f; }

struct Known {
    TObjEnemy* object;
    Enemy rules;
    bool seen;
    int picked = nobody;
    bool controlled = false; // TObjControl::run_task chooses for it
    s32 mode = -1;           // a wolf's in its last update
    bool fled = false;       // a Rappy that runs off
};
std::map<u16, Known> known;
bool off;
int updates;

constexpr s32 attacking = 0x200000; // actorFlags: TObjControl leaves it alone until its attack is over

// The dice. An attack's number is its player's, the same in every copy; each throw in it has a number too.
u16 attacks[CLIENT_SLOT_COUNT];
// A shot flies for a while, and an enemy that moved out of its way meanwhile is not hit. The shooter's copy says which
// it was; the others wait for its word, which takes as long as the shot itself did to be known there.
constexpr int longest_wait = 15; // updates; then a copy decides by itself, as in the original
struct Shot {
    u32 pair; // the player and the enemy
    u16 attack;
    u16 number; // among those of this attack at this enemy: 1 is the first, 0 a strike without one
    int waited; // updates
    int waits;  // the last of them
};
std::map<u32, u16> shots; // so many in the player's attack, by the pair
std::map<void*, Shot> flying;
const Shot* landing;                               // the one whose hit is being worked out
std::map<std::tuple<u32, u16, u16>, bool> endings; // what a shooter said: moved away. By the pair, attack and number
struct Throws {
    u16 made[PREBURST_RTR_ROLLS] = {};
};
std::map<std::tuple<u32, u16, u16>, Throws> throws; // the same key

// The attack that a hit of this player belongs to now.
Shot hit_by(u32 attacker) { return landing != nullptr ? *landing : Shot{0, attacks[attacker], 0, 0, 0}; }

u32 mixed(u32 value) {
    value = (value ^ value >> 16) * 0x7FEB352Du;
    value = (value ^ value >> 15) * 0x846CA68Bu;
    return value ^ value >> 16;
}

TObjEneMoja* hildebear(TObjEnemy* enemy) {
    return enemy->rt_index == RT_INDEX_HILDEBEAR || enemy->rt_index == RT_INDEX_HILDEBLUE
               ? static_cast<TObjEneMoja*>(enemy)
               : nullptr;
}

TObjEneLappy* rappy(TObjEnemy* enemy) {
    return enemy->rt_index == RT_INDEX_RAG_RAPPY || enemy->rt_index == RT_INDEX_AL_RAPPY
               ? static_cast<TObjEneLappy*>(enemy)
               : nullptr;
}

TObjEneBm5Wolf* wolf(TObjEnemy* enemy) {
    return enemy->rt_index == RT_INDEX_SAVAGE_WOLF || enemy->rt_index == RT_INDEX_BARBAROUS_WOLF
               ? static_cast<TObjEneBm5Wolf*>(enemy)
               : nullptr;
}

bool runs_off(TObjEnemy* enemy) { return rappy(enemy) != nullptr && (rappy(enemy)->lappy_flags & LAPPY_FLEEING) != 0; }

// A wolf that jumps into sight, or a Rappy that waits in the sky or falls from it.
bool arrives(TObjEnemy* enemy) {
    if (TObjEneLappy* const bird = rappy(enemy))
        return (bird->lappy_flags & LAPPY_FALLING) != 0;
    return wolf(enemy) != nullptr &&
           (enemy->mode == TObjEneBm5Wolf::MODE_ANCHOR || enemy->mode == TObjEneBm5Wolf::MODE_APPEARING);
}

// It flies through the air by a move of its own, too fast to be led along.
bool leaps(TObjEnemy* enemy) {
    return arrives(enemy) ||
           (hildebear(enemy) != nullptr && enemy->phase < TObjEneMoja::ATTACK_JUMP_PHASE_LAND &&
            (enemy->mode == TObjEneMoja::MODE_APPEARANCE_JUMP ||
             enemy->mode == TObjEneMoja::MODE_APPEARANCE_DROP_UNUSED || enemy->mode == TObjEneMoja::MODE_ATTACK_JUMP));
}

// The same choices after the same attack: the enemy's own dice start again from its number.
void same_dice(TObjEnemy* enemy, u8 strike) {
    enemy->rng.set_seed(static_cast<s32>(mixed(enemy->entity_id << 8 | strike) & 0x7FFFFFFF));
}

Known* known_of(const TObjAction* enemy) {
    const auto found = known.find(enemy->entity_id);
    return found != known.end() && found->second.object == enemy ? &found->second : nullptr;
}

bool in_room() {
    if (off || TLobby::protocol_instance == nullptr || is_area_change_pending() != 0)
        return false;
    const s32 area = get_current_floor_area();
    return area == AREA_FOREST1 || area == AREA_FOREST2;
}

unsigned players_here() {
    unsigned bits = 0;
    for (int i = 0; i < CLIENT_SLOT_COUNT; ++i) {
        TObjPlayer* const player = get_player_by_client_id(i);
        if (player != nullptr && player->get_floor() == get_current_floor())
            bits |= 1u << i;
    }
    return bits;
}

template <class Do>
void each_enemy(Do&& act) {
    for (s32 i = registered_player_count; i < registered_player_count + registered_enemy_count; ++i) {
        TObjColli* const one = entity_table[i];
        if (one == nullptr)
            continue;
        const u16 id = one->get_entity_id();
        if (id < FIRST_ENEMY_ID || id >= FIRST_OBJECT_ID)
            continue;
        TObjEnemy* const enemy = static_cast<TObjEnemy*>(one);
        if ((enemy->actorFlags & ACTOR_FLAG_DEAD) == 0)
            act(id, enemy);
    }
}

void send(const std::vector<Word>& words) {
    // Also without a word now and then, for the count of attacks.
    for (size_t from = 0; from < words.size() || (from == 0 && updates % 30 == 0); from += most_words) {
        const size_t count = std::min<size_t>(most_words, words.size() - from);
        Message message;
        std::memset(static_cast<void*>(&message), 0, sizeof(message));
        message.header.subcommand = our_subcommand;
        message.header.size = static_cast<u8>((message_head + count * sizeof(Word)) / 4);
        message.header.client_id = static_cast<u16>(local_client_id);
        message.floor = static_cast<u8>(get_current_floor());
        message.count = static_cast<u8>(count);
        message.mark = our_mark;
        message.attacks = attacks[local_client_id];
        std::copy_n(words.begin() + static_cast<long>(from), count, message.words);
        message.send();
    }
}

void follow(TObjEnemy* enemy, Enemy& rules) {
    // One that ran off is gone in the leader's copy when the words end: it runs on by itself.
    if (leaps(enemy) || (rules.word.flags & rtr_enemies::own_move) != 0 ||
        (runs_off(enemy) && rules.silent > rtr_enemies::most_ahead)) {
        rules.was_placed = false;
        return;
    }
    const Place to = rules.follow({enemy->position.x, enemy->position.y, enemy->position.z});
    enemy->position.x = to.x;
    enemy->position.y = to.y;
    enemy->position.z = to.z;
    enemy->rotation.y += static_cast<s16>(static_cast<u16>(rules.word.heading - enemy->rotation.y)) / 5;
    if (rules.silent != 1)
        return;
    enemy->targetId = rules.target == nobody ? NO_ENTITY_ID : static_cast<u16>(rules.target);
    if (TObjEneBm5Wolf* const one = wolf(enemy)) {
        if (one->mode == TObjEneBm5Wolf::MODE_ROAMING) { // in the others it goes by its target
            one->destination.x = rules.word.to_x;
            one->destination.z = rules.word.to_z;
        }
        return;
    }
    enemy->move_destination.x = rules.word.to_x;
    enemy->move_destination.z = rules.word.to_z;
}

// A Rappy that ran off in another copy does so here, also when it still lies here or was not hit at all.
void run_off(const Word& word) {
    TObjEnemy* enemy = nullptr;
    for (s32 i = registered_player_count; i < registered_player_count + registered_enemy_count; ++i) {
        if (entity_table[i] != nullptr && entity_table[i]->get_entity_id() == word.enemy)
            enemy = static_cast<TObjEnemy*>(entity_table[i]);
    }
    if (enemy == nullptr || rappy(enemy) == nullptr || runs_off(enemy))
        return;
    TObjEneLappy* const bird = rappy(enemy);
    const bool lay = (bird->actorFlags & ACTOR_FLAG_DEAD) != 0;
    bird->cancel_appearance();
    bird->actorFlags &= ~attacking;
    bird->start_fleeing();
    bird->referenceHp = bird->hp;
    bird->requested_action = lay ? 9 : 4; // the game's own, for one that gets up and one that was hit
    bird->flee_heading = static_cast<s16>(word.heading);
}

Word word_of(u16 id, TObjEnemy* enemy, const Enemy& rules) {
    Word word{id,
              rules.term,
              static_cast<u8>(rules.leader),
              static_cast<u8>(rules.target),
              static_cast<u16>(enemy->rotation.y),
              {enemy->position.x, enemy->position.y, enemy->position.z},
              enemy->move_destination.x,
              enemy->move_destination.z,
              rules.strikes,
              0,
              0,
              0};
    if (arrives(enemy))
        word.flags |= rtr_enemies::own_move;
    if (TObjEneMoja* const bear = hildebear(enemy)) {
        word.attack = static_cast<u8>(bear->attack);
        word.sequence = static_cast<s8>(bear->attackSequence);
    } else if (TObjEneBm5Wolf* const one = wolf(enemy)) {
        word.to_x = one->destination.x;
        word.to_z = one->destination.z;
        word.attack = static_cast<u8>(one->mode);
        word.sequence = one->mode == TObjEneBm5Wolf::MODE_CIRCLING ? static_cast<s8>(one->target_heading < 0 ? -1 : 1)
                        : one->mode == TObjEneBm5Wolf::MODE_ROAMING || one->mode == TObjEneBm5Wolf::MODE_REPOSITIONING
                            ? static_cast<s8>(one->substate)
                            : 0;
    } else if (runs_off(enemy)) {
        word.flags |= rtr_enemies::flees;
        if (rappy(enemy)->move_phase != TObjEneLappy::MOVE_PHASE_FLEE)
            word.heading = static_cast<u16>(rappy(enemy)->flee_heading);
    }
    return word;
}

long long clock_ms() {
    // The PC's own running time, the same for both copies. The wall clock may be set back in the middle of a run.
    const auto now = std::chrono::steady_clock::now().time_since_epoch();
    return std::chrono::duration_cast<std::chrono::milliseconds>(now).count();
}

// The check.
constexpr int settle = 300;     // updates after both players stand
constexpr int first_comes = 90; // after both are in the Forest
constexpr int comes_late = 150; // the second player, to each group
constexpr int one_group = 600;  // twenty seconds
constexpr int moves_every = 150;
constexpr int log_every = 5;
int check_for;
int check_floor = 1;
bool check_hits;
f32 check_away = 0.0f; // with a gun: how far away the enemies are that the players shoot at
bool check_flight;
int counted;
std::vector<Vec> places;

// The floor's groups of enemies that hold a kind no group before them had.
struct Group {
    s16 room;
    s16 wave;
};
std::vector<Group> groups() {
    const EnemySetRecord* const rows = get_active_floor_enemy_rows(check_floor);
    const s32 count = rows != nullptr ? get_object_type(check_floor) : 0;
    std::vector<Group> found;
    std::vector<s16> kinds;
    // A Hildebear's group comes first: its leap is the hardest to share.
    for (s32 i = 0; i < count && found.empty(); ++i) {
        if (rows[i].type == ENEMY_TYPE_HILDEBEAR && rows[i].placement.wave >= 0) {
            found.push_back({rows[i].placement.room, rows[i].placement.wave});
            kinds.push_back(ENEMY_TYPE_HILDEBEAR);
        }
    }
    for (s32 i = 0; i < count; ++i) {
        const s16 kind = rows[i].type;
        if (kind == -1 || rows[i].placement.wave < 0 || std::find(kinds.begin(), kinds.end(), kind) != kinds.end())
            continue;
        const Group group{rows[i].placement.room, rows[i].placement.wave};
        for (s32 k = 0; k < count; ++k) {
            if (rows[k].placement.room == group.room && rows[k].placement.wave == group.wave)
                kinds.push_back(rows[k].type);
        }
        found.push_back(group);
    }
    return found;
}

void strike_note(TObjEnemy* enemy, const Enemy& rules, const char* part) {
    if (check_for != 0)
        std::printf("rtr_strike: %lld %04X %d action %d %s %s\n", clock_ms(), enemy->entity_id, rules.strikes,
                    enemy->requested_action, part, enemy->get_name());
}

void go_to(const Group& group) {
    const EnemySetRecord* const rows = get_active_floor_enemy_rows(check_floor);
    const s32 count = get_object_type(check_floor);
    places.clear();
    for (s32 i = 0; i < count; ++i) {
        if (rows[i].type != -1 && rows[i].placement.room == group.room && rows[i].placement.wave == group.wave)
            places.push_back(rows[i].placement.position);
    }
    std::printf("rtr_enemy_check: room %d wave %d, %d enemies\n", group.room, group.wave,
                static_cast<int>(places.size()));
    unhide_enemies_at(check_floor, group.room, group.wave);
}

// Puts the player where the nearest enemy is right in front. Without the game's own teleport: that would end a swing.
// With a gun: so far away from it, where no wall is between them, and in a swing only turned to it.
void face_nearest(TObjPlayer* player) {
    TObjEnemy* nearest = nullptr;
    f32 best = 0.0f;
    each_enemy([&](u16, TObjEnemy* enemy) {
        const f32 x = enemy->position.x - player->position.x;
        const f32 z = enemy->position.z - player->position.z;
        const f32 away = x * x + z * z;
        if ((nearest != nullptr && away >= best) || enemy->hp <= 0 ||
            enemy->test_actor_flags(ACTOR_FLAG_DEAD | ACTOR_FLAG_UNTARGETABLE) ||
            std::strcmp(enemy->get_name(), "Monest") == 0) // a gun finds nothing to aim at on one
            return;
        best = away;
        nearest = enemy;
    });
    if (nearest == nullptr)
        return;
    const bool gun = check_away > 0.0f;
    if (gun)
        player->set_room(nearest->get_room()); // it aims at nothing in another
    if (gun && player->mode != PLAYER_ACTION_IDLE) {
        const f32 heading = atan2(nearest->position.x - player->position.x, nearest->position.z - player->position.z);
        player->rotation.y = player->target_heading = static_cast<s32>(heading * 32768.0f / 3.14159265f) & 0xFFFF;
        return;
    }
    const f32 away = gun ? check_away : 14.0f;
    for (int turn = 0; turn < (gun ? 16 : 1); ++turn) {
        const s16 yaw = static_cast<s16>(player->rotation.y + turn * 0x1000);
        const f32 heading = static_cast<f32>(yaw) * 3.14159265f / 32768.0f;
        Vec from = nearest->position;
        from.x -= away * sin(heading);
        from.z -= away * cos(heading);
        Vec low = from;
        Vec body = nearest->body_center;
        low.y = body.y;
        if (gun && csnVector(&low, &body, 0x8100 | 0x28A0) != nullptr)
            continue;
        player->position = from;
        if (gun)
            player->rotation.y = player->target_heading = static_cast<u16>(yaw);
        return;
    }
}

// A hit from more than 100 away makes a Rappy flee at once. Each copy measures that by itself: here only the host's
// says it is so far.
void hit_from_afar(TObjPlayer* player) {
    each_enemy([player](u16 id, TObjEnemy* enemy) {
        if (rappy(enemy) == nullptr)
            return;
        const Vec stood = player->position;
        player->position = enemy->position;
        player->position.x += 110.0f;
        enemy->attacker_id = static_cast<u16>(local_client_id);
        enemy->run_hit_reaction();
        player->position = stood;
        std::printf("rtr_flight: %04X mode %d\n", id, enemy->mode);
    });
}

void check() {
    TObjPlayer* const player =
        TLobby::protocol_instance != nullptr && get_current_floor_area() != AREA_LOBBY && is_area_change_pending() == 0
            ? get_player_by_client_id(local_client_id)
            : nullptr;
    if (player == nullptr || get_player_by_client_id(1 - local_client_id) == nullptr) {
        counted = -settle;
        return;
    }
    ++counted;
    if (get_current_floor() != check_floor) {
        if (counted == 0) {
            floor_transition_state.set_next_floor(check_floor, get_floor_map_terrain(check_floor));
            request_area_change();
            send_inter_level_warp_all(floor_transition_state.get_next_floor());
            send_6x21_inter_level_warp(player, floor_transition_state.get_next_floor());
        }
        return;
    }
    if (get_player_by_client_id(1 - local_client_id)->get_floor() != check_floor) {
        counted = 0;
        return;
    }
    if (counted <= 0)
        return;
    int since = counted - first_comes - (local_client_id == 0 ? 0 : comes_late);
    if (since < 0 || since > check_for)
        return;
    static const std::vector<Group> all = groups();
    if (since / one_group >= static_cast<int>(all.size()))
        return;
    if (since % one_group == 0)
        go_to(all[since / one_group]);
    since %= one_group;
    // Both stay alive and change their places by turns, so the enemies change whom they go after.
    if (since % moves_every == 0) {
        const Vec& at = places[(since / moves_every * 2 + local_client_id) % places.size()];
        send_6x24_teleport_player(static_cast<u16>(local_client_id), &at, 0);
        reset_cameras_to_actor(player, 0);
        update_player_field(static_cast<u16>(local_client_id), moves_every + 60);
    }
    if (check_hits) { // nothing may knock them over in the middle of a swing
        player->set_actor_flags(ACTOR_FLAG_INVULNERABLE);
        player->hp = player->hpmax;
        each_enemy([](u16, TObjEnemy* enemy) { enemy->evp = 250; }); // about half the swings miss
        static int was = -1;
        if (was != player->mode)
            std::printf("rtr_player: %d mode %d\n", since, was = player->mode);
    }
    if (check_flight && local_client_id == 0 && since == one_group / 2)
        hit_from_afar(player);
    if (check_hits && (check_away > 0.0f || since % log_every == 0))
        face_nearest(player); // the script presses A
    if (since % log_every != 0)
        return;
    const long long ms = clock_ms();
    each_enemy([ms](u16 id, TObjEnemy* enemy) {
        const auto found = known.find(id);
        std::printf("rtr_enemy: %lld %04X %.2f %.2f %.2f target %d leader %d %s\n", ms, id, enemy->position.x,
                    enemy->position.y, enemy->position.z,
                    enemy->targetId < 4
                        ? enemy->targetId
                        : (found == known.end() || found->second.picked == nobody ? -1 : found->second.picked),
                    found == known.end() ? -1 : found->second.rules.leader, enemy->get_name());
        std::printf("rtr_anim: %lld %04X %d %d\n", ms, id, enemy->requested_action, enemy->mode);
    });
    std::fflush(stdout);
}

} // namespace

extern "C" void preburst_rtr_enemies_off(void) { off = true; }

extern "C" void preburst_rtr_enemy_check_start(int updates_long, int floor, int hits) {
    check_for = updates_long;
    check_floor = floor;
    check_hits = hits == 1 || hits >= 10;
    if (hits >= 10)
        check_away = static_cast<f32>(hits);
    check_flight = hits == 2;
}

namespace {
void hear_ending(const Ending& message) {
    const u32 shooter = message.header.client_id;
    if (!in_room() || message.floor != get_current_floor() || shooter >= CLIENT_SLOT_COUNT ||
        static_cast<s32>(shooter) == local_client_id)
        return;
    const u32 pair = shooter << 16 | message.enemy;
    endings[{pair, message.attack, message.number}] = message.moved != 0;
    // One that waits ends now, before a message that the enemy died of it.
    for (const auto& [shot, one] : flying)
        if (one.pair == pair && one.attack == message.attack && one.number == message.number && one.waited > 0 &&
            updates - one.waits <= 1) {
            static_cast<TItemAttacker*>(shot)->deliver_delayed_weapon_hit();
            return;
        }
}
} // namespace

extern "C" int preburst_rtr_enemy_receive(const void* data) {
    const Message& message = *static_cast<const Message*>(data);
    if (message.header.subcommand == our_subcommand && message.header.size * 4u == sizeof(Ending) &&
        message.mark == our_ending_mark) {
        hear_ending(*static_cast<const Ending*>(data));
        return 1;
    }
    if (message.header.subcommand != our_subcommand || message.header.size * 4u < message_head ||
        message.mark != our_mark)
        return 0;
    if (message.count > most_words || message.header.size * 4u != message_head + message.count * sizeof(Word) ||
        !in_room() || message.floor != get_current_floor())
        return 1;
    if (message.header.client_id < CLIENT_SLOT_COUNT && message.header.client_id != local_client_id)
        attacks[message.header.client_id] = message.attacks;
    for (int i = 0; i < message.count; ++i) {
        const Word& word = message.words[i];
        if ((word.flags & rtr_enemies::flees) != 0 && word.leader == message.header.client_id)
            run_off(word);
        const auto found = known.find(word.enemy);
        if (found == known.end() || word.leader >= CLIENT_SLOT_COUNT || !number(word.at.x) || !number(word.at.y) ||
            !number(word.at.z) || !number(word.to_x) || !number(word.to_z))
            continue;
        found->second.rules.hear(word, local_client_id);
    }
    return 1;
}

extern "C" int preburst_rtr_enemy_target(uint32_t entity, uint32_t* target) {
    if (!in_room())
        return 0;
    const auto found = known.find(static_cast<u16>(entity));
    if (found == known.end() || !found->second.rules.follows(local_client_id) || !found->second.rules.heard)
        return 0;
    *target = found->second.rules.target;
    return 1;
}

extern "C" void preburst_rtr_enemy_picked(uint32_t entity, uint32_t target) {
    const auto found = known.find(static_cast<u16>(entity));
    if (found != known.end())
        found->second.picked = target < CLIENT_SLOT_COUNT ? static_cast<int>(target) : nobody;
}

extern "C" int preburst_rtr_enemy_told(void* object) {
    TObjEnemy* const enemy = static_cast<TObjEnemy*>(static_cast<TObjAction*>(object));
    Known* const one = in_room() ? known_of(enemy) : nullptr;
    if (one == nullptr)
        return -1;
    one->controlled = true;
    Enemy& rules = one->rules;
    if (!rules.follows(local_client_id) || !rules.heard)
        return -1;
    if (!rules.due)
        return 0;
    TObjPlayer* const player = rules.target < CLIENT_SLOT_COUNT ? get_player_by_client_id(rules.target) : nullptr;
    if (player == nullptr || player->get_floor() != get_current_floor()) {
        rules.due = false;
        return 0;
    }
    enemy->targetId = static_cast<u16>(rules.target);
    enemy->target = player;
    enemy->rotation.y = static_cast<s16>(rules.word.heading);
    if (TObjEneMoja* const bear = hildebear(enemy)) {
        if (rules.word.attack >= TObjEneMoja::ATTACK_COUNT) {
            rules.due = false;
            return 0;
        }
        bear->attack = rules.word.attack;
        bear->attackSequence = rules.word.sequence;
        bear->attack_params = moja_attack_params[bear->attack + bear->variant * TObjEneMoja::ATTACK_COUNT];
    } else if ((enemy->rt_index == RT_INDEX_BOOMA || enemy->rt_index == RT_INDEX_GOBOOMA ||
                enemy->rt_index == RT_INDEX_GIGOBOOMA) &&
               (enemy->mode == TObjEneZako::MODE_IDLE || enemy->mode == TObjEneZako::MODE_TURN_TOWARD_TARGET)) {
        enemy->mode = TObjEneZako::MODE_APPROACH; // from these it would only turn and roar
    }
    same_dice(enemy, rules.strikes);
    enemy->run_attack_action();
    if ((enemy->actorFlags & attacking) == 0)
        return 0; // not free yet
    rules.due = false;
    strike_note(enemy, rules, "follows");
    return 1;
}

extern "C" void preburst_rtr_enemy_begins(void* object) {
    TObjEnemy* const enemy = static_cast<TObjEnemy*>(static_cast<TObjAction*>(object));
    const Known* const one = in_room() ? known_of(enemy) : nullptr;
    if (one != nullptr && one->rules.leads(local_client_id))
        same_dice(enemy, static_cast<u8>(one->rules.strikes + 1));
}

extern "C" void preburst_rtr_enemy_struck(void* object) {
    TObjEnemy* const enemy = static_cast<TObjEnemy*>(static_cast<TObjAction*>(object));
    Known* const one = in_room() ? known_of(enemy) : nullptr;
    if (one == nullptr || !one->rules.leads(local_client_id) || (enemy->actorFlags & attacking) == 0)
        return;
    one->rules.strike();
    strike_note(enemy, one->rules, "leads");
}

extern "C" int preburst_rtr_enemy_mode_told(void* object) {
    using Wolf = TObjEneBm5Wolf;
    TObjEnemy* const enemy = static_cast<TObjEnemy*>(static_cast<TObjAction*>(object));
    Wolf* const one = wolf(enemy);
    Known* const about = one != nullptr && in_room() ? known_of(enemy) : nullptr;
    if (about == nullptr || !about->rules.follows(local_client_id) || !about->rules.heard)
        return 0;
    switch (one->mode) {
    case Wolf::MODE_ANCHOR: // these come from what happens to it, and that every copy sees
    case Wolf::MODE_APPEARING:
    case Wolf::MODE_PACK_REACTION:
    case Wolf::MODE_HURT:
    case Wolf::MODE_DYING:
    case Wolf::MODE_DESPAWN: return 0;
    default: break;
    }
    Enemy& rules = about->rules;
    TObjPlayer* const player = rules.target < CLIENT_SLOT_COUNT ? get_player_by_client_id(rules.target) : nullptr;
    if (player != nullptr && player->get_floor() == get_current_floor())
        one->enemy_set_target_id(player->entity_id);
    else
        one->enemy_clear_target();
    if (rules.due && one->mode != Wolf::MODE_LUNGE) {
        rules.due = false;
        one->rotation.y = static_cast<s16>(rules.word.heading);
        one->transition_enemy_state(Wolf::MODE_LUNGE);
        same_dice(enemy, rules.strikes);
        strike_note(enemy, rules, "follows");
        return 1;
    }
    const s32 mode = rules.word.attack;
    switch (mode) {
    case Wolf::MODE_SLEEPING:
    case Wolf::MODE_ALERTED:
    case Wolf::MODE_STANDING:
    case Wolf::MODE_HOWLING:
    case Wolf::MODE_ROAMING:
    case Wolf::MODE_CHASING:
    case Wolf::MODE_FLANKING:
    case Wolf::MODE_CIRCLING:
    case Wolf::MODE_RETURNING:
    case Wolf::MODE_REPOSITIONING:
        if (one->mode != mode)
            one->transition_enemy_state(mode);
        break;
    default: return 1; // it goes on with what it does
    }
    const int part = rules.word.sequence;
    if (mode == Wolf::MODE_ROAMING) {
        if (part == Wolf::ROAMING_SUBSTATE_REST) {
            one->substate = Wolf::ROAMING_SUBSTATE_REST;
            one->state_timer = 60;
            one->requested_action = 0;
        } else { // its steps as fast as it goes
            const f32 pace = static_cast<f32>(std::hypot(rules.step.x, rules.step.z));
            one->substate = Wolf::ROAMING_SUBSTATE_WALK;
            one->state_timer = 0;
            one->requested_action = 1;
            one->current_speed = std::clamp(one->current_speed + (pace - one->current_speed) * 0.2f, 0.11f, 1.0f);
            one->desired_speed = one->current_speed;
        }
    } else if (mode == Wolf::MODE_CIRCLING) {
        if (one->random_phase != Wolf::CIRCLING_RANDOM_PHASE_START)
            one->target_heading = part < 0 ? -1 : 1;
    } else if (mode == Wolf::MODE_REPOSITIONING) {
        constexpr s16 hop = 18; // its move, and still the one asked for when it is over
        if (part != Wolf::REPOSITIONING_SUBSTATE_HOP) {
            if (one->requested_action != hop)
                one->substate = Wolf::REPOSITIONING_SUBSTATE_DONE;
        } else if (one->requested_action != hop) {
            one->substate = Wolf::REPOSITIONING_SUBSTATE_HOP;
            one->requested_action = hop;
            one->target_heading = static_cast<s16>(rules.word.heading);
            const f32 heading = static_cast<f32>(one->target_heading) * 3.14159265f / 32768.0f;
            one->destination_direction.x = sin(heading);
            one->destination_direction.y = 0.0f;
            one->destination_direction.z = cos(heading);
        }
    }
    return 1;
}

extern "C" void preburst_rtr_enemy_mode_done(void* object) {
    TObjEnemy* const enemy = static_cast<TObjEnemy*>(static_cast<TObjAction*>(object));
    Known* const about = wolf(enemy) != nullptr && in_room() ? known_of(enemy) : nullptr;
    if (about == nullptr)
        return;
    const s32 before = about->mode;
    about->mode = enemy->mode;
    if (enemy->mode != TObjEneBm5Wolf::MODE_LUNGE || before == enemy->mode || !about->rules.leads(local_client_id))
        return;
    about->rules.strike();
    same_dice(enemy, about->rules.strikes);
    strike_note(enemy, about->rules, "leads");
}

extern "C" void preburst_rtr_attack_seen(const void* data) {
    const G_ClientIDHeader& header = *static_cast<const G_ClientIDHeader*>(data);
    if (header.subcommand >= 0x43 && header.subcommand <= 0x45 && header.client_id < CLIENT_SLOT_COUNT) {
        const u16 now = ++attacks[header.client_id];
        std::erase_if(shots, [&](const auto& entry) { return entry.first >> 16 == header.client_id; });
        // No shot flies for as long as 16 attacks take.
        const auto old = [&](const auto& entry) {
            return std::get<0>(entry.first) >> 16 == header.client_id &&
                   static_cast<u16>(now - std::get<1>(entry.first)) > 16;
        };
        std::erase_if(throws, old);
        std::erase_if(endings, old);
        if (check_for != 0)
            std::printf("rtr_swing: %u %u\n", header.client_id, attacks[header.client_id]);
    }
}

extern "C" void preburst_rtr_shot_made(void* shot, uint32_t attacker, uint32_t enemy) {
    flying.erase(shot);
    if (attacker >= CLIENT_SLOT_COUNT || enemy < FIRST_ENEMY_ID || enemy >= FIRST_OBJECT_ID || known.empty() ||
        !in_room())
        return;
    const u32 pair = attacker << 16 | enemy;
    flying[shot] = {pair, attacks[attacker], ++shots[pair], 0, 0};
    if (check_away > 0.0f && local_client_id == 1 && attacks[attacker] % 2 == 0) // here, and not in the other copy
        if (const auto found = known.find(static_cast<u16>(enemy)); found != known.end())
            found->second.object->position.x += 12.0f;
}

extern "C" int preburst_rtr_shot_ends(void* shot, int moved) {
    const auto found = flying.find(shot);
    if (found == flying.end() || !in_room())
        return moved;
    Shot& one = found->second;
    const u32 attacker = one.pair >> 16;
    if (static_cast<s32>(attacker) == local_client_id) {
        Ending message;
        std::memset(static_cast<void*>(&message), 0, sizeof(message));
        message.header.subcommand = our_subcommand;
        message.header.size = sizeof(message) / 4;
        message.header.client_id = static_cast<u16>(local_client_id);
        message.floor = static_cast<u8>(get_current_floor());
        message.moved = moved != 0;
        message.mark = our_ending_mark;
        message.attack = one.attack;
        message.number = one.number;
        message.enemy = static_cast<u16>(one.pair);
        message.send();
        return moved;
    }
    const auto told = endings.find({one.pair, one.attack, one.number});
    if (told != endings.end())
        return told->second;
    if (++one.waited > longest_wait)
        return moved;
    one.waits = updates;
    return PREBURST_RTR_SHOT_WAITS;
}

extern "C" void preburst_rtr_shot_lands(void* shot) {
    const auto found = flying.find(shot);
    landing = found != flying.end() ? &found->second : nullptr;
}

extern "C" int preburst_rtr_roll(uint32_t enemy, uint32_t attacker, int kind, float* value) {
    if (attacker >= CLIENT_SLOT_COUNT || enemy < FIRST_ENEMY_ID || enemy >= FIRST_OBJECT_ID || known.empty() ||
        !in_room())
        return 0;
    const u32 pair = attacker << 16 | enemy;
    const Shot by = hit_by(attacker);
    Throws& at = throws[{pair, by.attack, by.number}];
    const u32 number = mixed(mixed(pair) ^ static_cast<u32>(by.number << 16 | by.attack)) +
                       static_cast<u32>(kind << 8 | at.made[kind]++);
    *value = static_cast<float>(mixed(number) >> 8) / 16777216.0f;
    return 1;
}

extern "C" void preburst_rtr_hit_note(uint32_t enemy, uint32_t attacker, int result) {
    if (check_for != 0 && attacker < CLIENT_SLOT_COUNT && enemy >= FIRST_ENEMY_ID && enemy < FIRST_OBJECT_ID)
        std::printf("rtr_hit: %u %u %04X %d latest %u\n", attacker, hit_by(attacker).attack, enemy, result,
                    attacks[attacker]);
}

extern "C" void preburst_rtr_enemies_poll(void) {
    if (check_for != 0)
        check();
    const unsigned here = in_room() ? players_here() : 0;
    if ((here & (here - 1)) == 0) { // nobody to agree with
        known.clear();
        throws.clear();
        flying.clear();
        endings.clear();
        shots.clear();
        return;
    }
    ++updates;
    std::vector<Word> words;
    for (auto& entry : known)
        entry.second.seen = false;
    each_enemy([&](u16 id, TObjEnemy* enemy) {
        Known& one = known.try_emplace(id, Known{enemy, {}, true}).first->second;
        if (one.object != enemy)
            one = {enemy, {}, true};
        one.seen = true;
        const int wants = enemy->targetId < CLIENT_SLOT_COUNT ? enemy->targetId : one.picked;
        if (TObjEneLappy* const bird = rappy(enemy)) {
            // One that saw a player before its first idle moment has landed without its fall, and the game would lift
            // it into the sky at a later one, where nobody sees it.
            if ((bird->lappy_flags & LAPPY_FALLING) == 0)
                bird->lappy_flags &= ~LAPPY_DROP_IN;
            // One that struck on its way home goes on after the player without its walk (run_move_action knows no
            // action for IDLE_RETURN_HOME).
            if (bird->mode == TObjEneLappy::MODE_MOVING && bird->requested_action == 1 &&
                bird->move_phase <= TObjEneLappy::MOVE_PHASE_CLOSE_CHASE)
                bird->requested_action = 3;
        }
        const bool fled = runs_off(enemy);
        if (fled && !one.fled && !(one.rules.heard && (one.rules.word.flags & rtr_enemies::flees) != 0))
            one.rules.take(local_client_id);
        one.fled = fled;
        const bool busy = (one.controlled && (enemy->actorFlags & attacking) != 0) || fled ||
                          (wolf(enemy) != nullptr && enemy->mode == TObjEneBm5Wolf::MODE_LUNGE);
        const bool says = one.rules.update(local_client_id, here, wants, updates, busy);
        if (one.rules.follows(local_client_id) && one.rules.heard) {
            // After a punch that hit, a Hildebear roars by a throw of its own; the leader's next attack ends that here.
            TObjEneMoja* const bear = one.rules.due ? hildebear(enemy) : nullptr;
            if (bear != nullptr && bear->mode == TObjEneMoja::MODE_PUNCH_ATTACK &&
                bear->phase == TObjEneMoja::PUNCH_ATTACK_PHASE_REST) {
                bear->roar = 0;
                bear->timer = 0;
                bear->actorFlags &= ~attacking;
            }
            follow(enemy, one.rules);
        }
        if (says)
            words.push_back(word_of(id, enemy, one.rules));
    });
    std::erase_if(known, [](const auto& entry) { return !entry.second.seen; });
    send(words);
}
