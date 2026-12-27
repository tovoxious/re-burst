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
#include "pso/enemy/moja/TObjEneMoja.h"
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

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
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
};
std::map<u16, Known> known;
bool off;
int updates;

constexpr s32 attacking = 0x200000; // actorFlags: TObjControl leaves it alone until its attack is over

// The dice. An attack's number is its player's, the same in every copy; each throw in it has a number too.
u16 attacks[CLIENT_SLOT_COUNT];
struct Throws {
    u16 attack = 0;
    u16 made[PREBURST_RTR_ROLLS] = {};
};
std::map<u32, Throws> throws;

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

// It flies through the air by a move of its own, too fast to be led along.
bool leaps(TObjEnemy* enemy) {
    return hildebear(enemy) != nullptr && enemy->phase < TObjEneMoja::ATTACK_JUMP_PHASE_LAND &&
           (enemy->mode == TObjEneMoja::MODE_APPEARANCE_JUMP ||
            enemy->mode == TObjEneMoja::MODE_APPEARANCE_DROP_UNUSED || enemy->mode == TObjEneMoja::MODE_ATTACK_JUMP);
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
    if (leaps(enemy)) {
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
    enemy->move_destination.x = rules.word.to_x;
    enemy->move_destination.z = rules.word.to_z;
}

long long clock_ms() {
    const auto now = std::chrono::system_clock::now().time_since_epoch();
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
void face_nearest(TObjPlayer* player) {
    TObjEnemy* nearest = nullptr;
    f32 best = 0.0f;
    each_enemy([&](u16, TObjEnemy* enemy) {
        const f32 x = enemy->position.x - player->position.x;
        const f32 z = enemy->position.z - player->position.z;
        if (nearest != nullptr && x * x + z * z >= best)
            return;
        best = x * x + z * z;
        nearest = enemy;
    });
    if (nearest == nullptr)
        return;
    const f32 heading = static_cast<f32>(static_cast<s16>(player->rotation.y)) * 3.14159265f / 32768.0f;
    player->position.x = nearest->position.x - 14.0f * sin(heading);
    player->position.y = nearest->position.y;
    player->position.z = nearest->position.z - 14.0f * cos(heading);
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
    if (since % log_every != 0)
        return;
    if (check_hits)
        face_nearest(player); // the script presses A
    const long long ms = clock_ms();
    each_enemy([ms](u16 id, TObjEnemy* enemy) {
        const auto found = known.find(id);
        std::printf("rtr_enemy: %lld %04X %.2f %.2f %.2f target %d leader %d %s\n", ms, id, enemy->position.x,
                    enemy->position.y, enemy->position.z,
                    enemy->targetId < 4
                        ? enemy->targetId
                        : (found == known.end() || found->second.picked == nobody ? -1 : found->second.picked),
                    found == known.end() ? -1 : found->second.rules.leader, enemy->get_name());
    });
    std::fflush(stdout);
}

} // namespace

extern "C" void preburst_rtr_enemies_off(void) { off = true; }

extern "C" void preburst_rtr_enemy_check_start(int updates_long, int floor, int hits) {
    check_for = updates_long;
    check_floor = floor;
    check_hits = hits != 0;
}

extern "C" int preburst_rtr_enemy_receive(const void* data) {
    const Message& message = *static_cast<const Message*>(data);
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

extern "C" void preburst_rtr_attack_seen(const void* data) {
    const G_ClientIDHeader& header = *static_cast<const G_ClientIDHeader*>(data);
    if (header.subcommand >= 0x43 && header.subcommand <= 0x45 && header.client_id < CLIENT_SLOT_COUNT) {
        ++attacks[header.client_id];
        if (check_for != 0)
            std::printf("rtr_swing: %u %u\n", header.client_id, attacks[header.client_id]);
    }
}

extern "C" int preburst_rtr_roll(uint32_t enemy, uint32_t attacker, int kind, float* value) {
    if (attacker >= CLIENT_SLOT_COUNT || enemy < FIRST_ENEMY_ID || enemy >= FIRST_OBJECT_ID || known.empty() ||
        !in_room())
        return 0;
    Throws& at = throws[attacker << 16 | enemy];
    if (at.attack != attacks[attacker])
        at = {attacks[attacker]};
    const u32 number = mixed(mixed(attacker << 16 | enemy) ^ at.attack) + static_cast<u32>(kind << 8 | at.made[kind]++);
    *value = static_cast<float>(mixed(number) >> 8) / 16777216.0f;
    return 1;
}

extern "C" void preburst_rtr_hit_note(uint32_t enemy, uint32_t attacker, int result) {
    if (check_for != 0 && attacker < CLIENT_SLOT_COUNT && enemy >= FIRST_ENEMY_ID && enemy < FIRST_OBJECT_ID)
        std::printf("rtr_hit: %u %u %04X %d\n", attacker, attacks[attacker], enemy, result);
}

extern "C" void preburst_rtr_enemies_poll(void) {
    if (check_for != 0)
        check();
    const unsigned here = in_room() ? players_here() : 0;
    if ((here & (here - 1)) == 0) { // nobody to agree with
        known.clear();
        throws.clear();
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
        const bool busy = one.controlled && (enemy->actorFlags & attacking) != 0;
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
            words.push_back({id,
                             one.rules.term,
                             static_cast<u8>(one.rules.leader),
                             static_cast<u8>(one.rules.target),
                             static_cast<u16>(enemy->rotation.y),
                             {enemy->position.x, enemy->position.y, enemy->position.z},
                             enemy->move_destination.x,
                             enemy->move_destination.z,
                             one.rules.strikes,
                             static_cast<u8>(hildebear(enemy) != nullptr ? hildebear(enemy)->attack : 0),
                             static_cast<s8>(hildebear(enemy) != nullptr ? hildebear(enemy)->attackSequence : 0),
                             0});
    });
    std::erase_if(known, [](const auto& entry) { return !entry.second.seen; });
    send(words);
}
