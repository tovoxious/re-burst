// SPDX-License-Identifier: GPL-3.0-or-later
// Plays the rules of who moves an enemy (seam/rtr_enemy_rules.hpp) with copies that talk over a slow line.
#include "../../seam/rtr_enemy_rules.hpp"

#include <algorithm>
#include <cstdio>
#include <deque>
#include <vector>

using namespace rtr_enemies;

namespace {
int failures;
void check(bool good, const char* what) {
    std::printf("%s: %s\n", good ? "ok" : "FAILED", what);
    failures += !good;
}

struct Letter {
    int due;
    int to;
    Word word;
};

struct Room {
    int delay;
    std::vector<Enemy> copies;
    std::vector<Place> at;
    std::vector<int> wants;
    std::vector<bool> on;
    std::deque<Letter> post;
    int tick = 0;
    int changes = 0;
    float pace = 0.8f; // the leader's walk
    float stray = 0;   // a follower's own game moves it the other way

    Room(int count, int slow) : delay(slow), copies(count), at(count), wants(count, nobody), on(count, true) {}

    unsigned here() const {
        unsigned bits = 0;
        for (size_t i = 0; i < on.size(); ++i)
            bits |= on[i] ? 1u << i : 0u;
        return bits;
    }
    // The leader walks along x, the others follow.
    void run(int updates) {
        for (int n = 0; n < updates; ++n, ++tick) {
            for (size_t i = 0; i < post.size();) {
                if (post[i].due > tick) {
                    ++i;
                    continue;
                }
                if (on[post[i].to])
                    copies[post[i].to].hear(post[i].word, post[i].to);
                post.erase(post.begin() + static_cast<long>(i));
            }
            for (int me = 0; me < static_cast<int>(copies.size()); ++me) {
                if (!on[me])
                    continue;
                Enemy& enemy = copies[me];
                const int was = enemy.leader;
                const bool led = enemy.leads(me);
                const bool says = enemy.update(me, here(), wants[me], tick);
                changes += enemy.leader != was;
                if (led)
                    at[me].x += pace;
                else if (enemy.follows(me) && enemy.heard) {
                    at[me].x -= stray;
                    at[me] = enemy.follow(at[me]);
                }
                if (!says)
                    continue;
                const Word word{1,
                                enemy.term,
                                static_cast<uint8_t>(enemy.leader),
                                static_cast<uint8_t>(enemy.target),
                                0,
                                at[me],
                                0,
                                0,
                                0,
                                0,
                                0,
                                0};
                for (int to = 0; to < static_cast<int>(copies.size()); ++to) {
                    if (to != me)
                        post.push_back({tick + delay, to, word});
                }
            }
        }
    }
    bool agree(int leader) const {
        for (size_t i = 0; i < copies.size(); ++i) {
            if (on[i] && copies[i].leader != leader)
                return false;
        }
        return true;
    }
    float apart() const {
        float low = 1e9f;
        float high = -1e9f;
        for (size_t i = 0; i < copies.size(); ++i) {
            if (on[i]) {
                low = std::min(low, at[i].x);
                high = std::max(high, at[i].x);
            }
        }
        return high - low;
    }
};
} // namespace

int main() {
    for (const int delay : {0, 2, 4, 30}) {
        std::printf("one way %d updates\n", delay);
        Room room(3, delay);
        room.run(200);
        check(room.agree(0), "the first player's copy leads a new enemy");
        check(room.apart() < 0.8f * static_cast<float>(delay) + 4.0f, "the others stay near it");
        room.wants = {1, 1, 1};
        room.run(100);
        check(room.agree(1), "the copy of the player it is after takes over");
        const int before = room.changes;
        room.run(300);
        check(room.changes == before, "and keeps it");
        room.on[1] = false;
        room.wants = {nobody, nobody, nobody};
        room.run(300);
        check(room.agree(0), "a leader who goes away is replaced");
        room.on[1] = true;
        room.copies[1] = Enemy{};
        room.at[1].x = room.at[0].x - 50.0f;
        room.run(200);
        check(room.agree(room.copies[0].leader), "one who comes late agrees");
        check(room.apart() < 0.8f * static_cast<float>(delay) + 4.0f, "and its enemy comes near");
    }
    {
        Room room(2, 2); // a mothmant: 7 in an update, and the other game flies it elsewhere
        room.pace = 7.0f;
        room.stray = 7.0f;
        room.run(200);
        check(room.apart() < 7.0f * 2 + 4.0f, "a fast one is followed too, whatever the other game does with it");
    }
    {
        Room room(2, 3);
        room.run(100);
        room.wants = {1, 0}; // each screen says the other one is nearer
        const int before = room.changes;
        room.run(300);
        check(room.changes - before <= 2 * 300 / keep_for + 2,
              "an undecided enemy changes hands at most once a second");
        room.wants = {0, 0};
        room.run(100);
        check(room.agree(0), "and settles");
    }
    {
        Enemy enemy;
        enemy.hear({1, 5, 1, 1, 0, {10, 0, 0}, 0, 0, 0, 0, 0, 0}, 0);
        enemy.hear({1, 4, 0, 0, 0, {90, 0, 0}, 0, 0, 0, 0, 0, 0}, 0);
        check(enemy.leader == 1 && enemy.word.at.x == 10.0f, "an old word changes nothing");
        check(!enemy.due, "an attack before the first word is over");
        enemy.hear({1, 5, 1, 1, 0, {10, 0, 0}, 0, 0, 1, 2, -1, 0}, 0);
        check(enemy.due && enemy.word.attack == 2, "a new number starts the leader's attack");
        enemy.due = false;
        enemy.hear({1, 5, 1, 1, 0, {10, 0, 0}, 0, 0, 1, 2, -1, 0}, 0);
        check(!enemy.due, "the same number does not start it again");
        enemy.hear({1, 5, 1, 1, 0, {10, 0, 0}, 0, 0, 2, 0, 0, 0}, 0);
        for (int i = 0; i <= strike_keeps; ++i)
            enemy.update(0, 3, nobody, 1);
        check(!enemy.due, "one that finds no free moment is dropped");
        Enemy leads;
        leads.leader = 0;
        leads.led = 100;
        leads.strike();
        check(leads.update(0, 3, 1, 1, true) && leads.leader == 0, "an attack is told at once and not handed over");
        check(leads.update(0, 3, 1, 1, false) && leads.leader == 1, "after it the enemy changes hands");
        Enemy runs;
        runs.hear({1, 5, 1, 1, 0, {10, 0, 0}, 0, 0, 1, 0, 0, 0}, 0);
        runs.take(0);
        check(runs.leads(0) && runs.term == 6, "the copy that saw it run off leads it");
        check(runs.update(0, 3, 1, 1, true) && runs.leads(0), "says so at once and keeps it");
        runs.hear({1, 5, 1, 1, 0, {10, 0, 0}, 0, 0, 1, 0, 0, 0}, 0);
        check(runs.leads(0), "whatever the one before still says");
        check(later(2, 0xFFFE), "the terms may run over");
    }
    return failures != 0;
}
