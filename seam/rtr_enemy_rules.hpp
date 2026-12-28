// SPDX-License-Identifier: GPL-3.0-or-later
// Who moves an enemy in a room of several players, and how the others follow (rtr_enemies.cpp). Nothing of the game is
// needed here, so the rules have a test of their own (rtr/tools/enemy_rules_check.cpp).
//
// The original lets every copy move every enemy by itself, so an enemy stands somewhere else in each. Here one copy
// leads an enemy: that of the player it is after, who then sees it without delay. The others put theirs where the
// leader says. The leader hands an enemy over when it goes after another player. Each change of the leader counts the
// term up: the higher term is right, and in the same term the lower player. When a leader falls silent, because it
// left the floor or the room, the others take over in the order of their numbers.
#pragma once

#include <cmath>
#include <cstdint>

namespace rtr_enemies {

constexpr int nobody = 0xFF;
constexpr int send_every = 3;       // updates between two words of a leader, ten a second
constexpr int first_wait = 20;      // updates a new enemy waits for a leader's word before a copy takes it
constexpr int silent_wait = 75;     // updates without a word until the next copy takes over
constexpr int turn_wait = 30;       // between the copies in line, so that not all take over at once
constexpr int keep_for = 30;        // updates a new leader keeps an enemy before it may hand it over
constexpr int most_ahead = 6;       // updates a leader's walk is drawn on while its next word is under way
constexpr int strike_keeps = 12;    // updates an attack waits for a busy enemy; longer, and all after it come late
constexpr float jump_apart = 60.0f; // farther apart than this, an enemy is put there at once
constexpr float close_part = 0.2f;  // of the rest of the way, in one update
constexpr float close_most = 2.5f;  // and at most so far, on top of the leader's walk; a Booma walks 0.8
constexpr float fastest = 9.0f;     // in one update; a Mothmant darts 7. More is a jump, not a walk

struct Place {
    float x, y, z;
};

// What a leader says about one enemy.
struct Word {
    uint16_t enemy;
    uint16_t term;
    uint8_t leader;
    uint8_t target; // the player it is after, or nobody
    uint16_t heading;
    Place at;
    float to_x, to_z; // where it walks
    uint8_t strikes;  // counts its attacks; a new number starts one
    uint8_t attack;   // which one, for an enemy that chooses; a wolf's mode
    int8_t sequence;  // and where in its row of attacks it is; the part of a wolf's mode
    uint8_t flags;
};
constexpr uint8_t flees = 1;    // a Rappy that runs off, for everyone
constexpr uint8_t own_move = 2; // it jumps or falls: its place is not to be followed now
static_assert(sizeof(Word) == 32);

inline bool later(uint16_t a, uint16_t b) { return static_cast<int16_t>(a - b) > 0; }

struct Enemy {
    uint16_t term = 0;
    int leader = nobody;
    int target = nobody;
    int silent = 0;     // updates since the leader's word
    int led = 0;        // updates this copy has led it
    bool heard = false; // word holds something
    Word word{};
    Place step{};   // the leader's walk in one update
    Place placed{}; // where this copy put it last
    bool was_placed = false;
    uint8_t strikes = 0;  // the last attack made or heard of
    bool counted = false; // strikes has a start both know
    bool due = false;     // a follower's enemy still has to make that attack
    int due_for = 0;
    bool struck = false; // a leader's enemy just made one

    bool leads(int me) const { return leader == me; }
    bool follows(int me) const { return leader != nobody && leader != me; }

    void hear(const Word& said, int me) {
        const bool newer = leader == nobody || later(said.term, term);
        if (!newer && (said.term != term || said.leader > leader))
            return;
        // Two words of one leader give its walk; the first word of a new one gives none.
        step = {};
        if (heard && said.leader == leader && silent > 0 && silent <= 4 * send_every) {
            const float part = 1.0f / static_cast<float>(silent);
            const Place walk{(said.at.x - word.at.x) * part, 0.0f, (said.at.z - word.at.z) * part};
            if (std::hypot(walk.x, walk.z) < fastest)
                step = walk;
        }
        if (said.leader == me && leader != me)
            led = 0;
        if (leader == me || leader == nobody)
            was_placed = false;
        // The attacks before the first word are over.
        if (said.strikes != strikes && counted && said.leader != me) {
            due = true;
            due_for = 0;
        }
        strikes = said.strikes;
        counted = true;
        term = said.term;
        leader = said.leader;
        target = said.target;
        word = said;
        heard = true;
        silent = 0;
    }

    // One update. `here` has a bit for each player on this floor, `wants` is the player this copy's enemy is after.
    // True when the leader's word is due.
    bool update(int me, unsigned here, int wants, int tick, bool busy = false) {
        const auto stands = [here](int player) { return player < 4 && (here >> player & 1) != 0; };
        if (leader == me) {
            ++led;
            target = wants < 4 ? wants : nobody;
            const bool now = struck;
            struck = false;
            if (!busy && target != nobody && target != me && led >= keep_for && stands(target)) {
                leader = target;
                was_placed = false;
                ++term;
                silent = 0;
                heard = false;
                return true;
            }
            return now || tick % send_every == 0;
        }
        ++silent;
        if (due && ++due_for > strike_keeps)
            due = false;
        int before = 0; // the copies in line before this one; a silent leader is not in it
        for (int player = 0; player < me; ++player)
            before += stands(player) && player != leader;
        const bool gone = leader != nobody && !stands(leader);
        const int wait = leader == nobody || gone ? first_wait : silent_wait;
        if (silent < wait + before * turn_wait)
            return false;
        leader = me;
        ++term;
        led = 0;
        due = false;
        counted = true;
        heard = false;
        return true;
    }

    // Something happened to this copy's enemy that the others have to hear of: it leads from now on.
    void take(int me) {
        if (leader != me) {
            leader = me;
            ++term;
            led = 0;
            silent = 0;
            due = false;
            counted = true;
            heard = false;
            was_placed = false;
        }
        struck = true;
    }

    // The leader's enemy attacks: the word of it goes out in this update.
    void strike() {
        ++strikes;
        struck = true;
    }

    // Where a follower's enemy goes in this update: on from where it was put last, so that the steps its own game gave
    // it since do not count.
    Place follow(const Place& now) {
        const float ahead = static_cast<float>(silent < most_ahead ? silent : most_ahead);
        const Place goal{word.at.x + step.x * ahead, word.at.y, word.at.z + step.z * ahead};
        Place from = was_placed ? placed : now;
        was_placed = true;
        if (silent > 0 && silent <= most_ahead) {
            from.x += step.x;
            from.z += step.z;
        }
        const float x = goal.x - from.x;
        const float z = goal.z - from.z;
        const float far = std::hypot(x, z);
        if (far > jump_apart)
            return placed = goal;
        float part = close_part;
        if (far * part > close_most)
            part = close_most / far;
        return placed = {from.x + x * part, from.y + (goal.y - from.y) * close_part, from.z + z * part};
    }
};

} // namespace rtr_enemies
