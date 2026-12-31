# Return to Ragol on pre:burst: the working notes

What was built, how it was checked and what is still missing, in the order it was made. Everything here is experimental.
The roadmap and the open jobs are in [return-to-ragol](https://github.com/tovoxious/return-to-ragol).

The new code is in this folder, in `seam/rtr_*`, in `override/`, and in `importer/rtr_*`. The decompilation in `decomp/` is
never edited. No game files are ever committed. Packages made from a disc live outside the repository, in a folder
`rtr-pc-run` next to it; the scripts expect that name.

## Pins

| What | Where | Commit |
|---|---|---|
| pre:burst, `staging` | this repository, branch `rtr` | up to `daaf372` (2026-12-30) |
| pso-decomp | `decomp/` | `f6105a0e168564716390be6d03b651ec9d7ebe92` |
| sonarlib, `staging` | [tovoxious/sonarlib](https://github.com/tovoxious/sonarlib), branch `rtr` | up to `8f9aa59b` (2026-12-30) |

The build takes the sonarlib in `SONARLIB_DIR`, else a checkout named `rtr-pc-sonarlib` next to this one, else it fetches
the branch `rtr` of the fork (our lines in `CMakeLists.txt`). team-osp's own sonarlib cannot build this branch: the
rounded models and the fur need the fork's five commits.

The measurements below were made on the base of 2026-12-26 (pre:burst `0ba8b3b`, sonarlib `5d32c6ba`). "Stage 1", "the
plan" and task numbers refer to our own plan for this port; the roadmap has its public version.

## Build (Windows)

MSYS2 at `C:\msys64` with the CLANG64 packages from the main README. Then, in PowerShell, from this repository:

```powershell
.\preburst build
.\preburst test
```

With MSYS2's libarchive installed, sonarlib links to it, and the game then starts only where its DLLs are found.
`-DCMAKE_DISABLE_FIND_PACKAGE_LibArchive=ON` leaves it out; texture packs are then unpacked by Windows' own `tar.exe`.

## Import a disc

```powershell
.\build\preburst-import.exe <disc.iso> ..\rtr-pc-run\<name>.pkg ..\rtr-pc-run\import-cache
```

## Run

`rtr\run.ps1 -Profile <name>` uses `..\rtr-pc-run\<name>.pkg` and keeps settings and saves in `..\rtr-pc-run\<name>`.
Everything after that goes to the game, for example `--backend sdlgpu` or `--set port.input.free_camera=true`.

## Test results on 2026-12-26, before any change of ours

- Without a disc: one failure, `preburst_format` (code layout of four pre:burst files, harmless).
- With the original disc's package linked as `preburst.pkg`: 27 passed, 55 skipped (most need a software Vulkan driver this PC does not have), 3 failed, of 85.
  - `preburst_floor_jungle`: a crash while the floor loads. Repeatable. Loading each floor directly shows Episode 2 floors
    5 to 9 all crash (Central Control Area to Seaside); all of Episode 1 and the other Episode 2 floors load.
    The official v0.1.0 crashes too (floors 5 and 7 tried), so the bug is pre:burst's.
  - `preburst_state_hashes`: a replay's internal state differs from the recording at tick 2. Repeatable, cause not known.
  - `preburst_website`: opening the web page from the game's menu ends the program. Run once, cause not known.

## Return to Ragol's data (1.3.3c8, 2026-12-26)

```powershell
python rtr\tools\make_source.py --original <PSO Plus.iso> --rtr <RtR-1.3.3c8-Wide.iso> --out ..\rtr-pc-run\rtr-source
.\build\preburst-import.exe ..\rtr-pc-run\rtr-source ..\rtr-pc-run\rtr.pkg ..\rtr-pc-run\import-cache
```

The importer takes all 19 changed files of the release (`importer/rtr_files.txt`) or none of them. The original program
file stays: the PC game is compiled from source, so only the release's data is here, none of its code changes yet.
RtR's item table is 67,168 bytes, more than the game's 65,536 byte buffer, so `override/load_item_pmt.cpp` doubles it.

Check that the running game reads the release's data (it writes the report 300 updates after Pioneer 2 stands; the run
ends at `--ticks`):

```powershell
.\build\preburst_port.exe --package ..\rtr-pc-run\rtr.pkg --headless --input-script tests\episode1_input.txt --start-floor 1:0 --rtr-report ..\rtr-pc-run\report.tsv --ticks 5200
python rtr\tools\compare_report.py ..\rtr-pc-run\report.tsv <gamedata.json> ..\rtr-pc-run\rtr-source
```

Result: 0 differences over every item name, every weapon's ATP, all 96 Episode 1 enemy slots in 4 difficulties, and
every Episode 1 enemy rare drop in 4 difficulties and 10 section IDs. The original disc's package gives 4,336. Not
compared: Episode 2 enemies and drops, box drops, common drops, quests. The original disc still imports byte for byte
the same as before these changes. Tests without a disc: 95 passed and the same one failure as before.

## The item packs (2026-12-26)

Rico's Blessing, Elly's Grace and Soul of Heathcliff work, with the console release's rules (`seam/rtr_packs.h`): 35, 40
and 45 items, once each, in order, only in the offline game for one player. The same story flags as on the console say
which were used, so a save means the same in both.

- `ctest --test-dir build -R preburst_rtr_packs`: the rules.
- `preburst_port.exe --package ..\rtr-pc-run\rtr.pkg --headless --input-script tests\episode1_input.txt --start-floor 1:0 --rtr-packs-check --ticks 5200`:
  a new character uses all three in and out of order and fills the pack to 35 and 45. Expected: `0 failures`.

Items past the 30th are saved where the console release saves them, so a save can go either way
(`seam/rtr_packs_save.h`; `ctest --test-dir build -R preburst_rtr_packs_save`). The shop, bank, mag and equip menus list
all of them.

`rtr\run.ps1 ... --rtr-packs-gift` is for playtests: a character with no pack used or held gets two Rico's Blessings, an
Elly's Grace, and Sabers up to 30 items. Only for test characters.

## Rounded models (2026-12-26)

`importer/rtr_models.txt` names the model files to round off, and how. Only an import that asks for it does so:

```powershell
.\build\preburst-import.exe --smooth-models ..\rtr-pc-run\rtr-source ..\rtr-pc-run\rtr-smooth.pkg ..\rtr-pc-run\import-cache
.\rtr\run.ps1 -Profile rtr -Package ..\rtr-pc-run\rtr-smooth.pkg
```

Now: the Booma's file, which also holds the Gobooma and the Gigobooma. The Ultimate ones are another file and are as they were.
The work is in sonarlib's Ninja kit (`sl_ninja_compile_chunk_smooth`, our branch `rtr`), so the package holds the
round models and the game only draws them. Triangles at a pointed corner (claws, toes, horns) stay exactly as they were.

- `rtr_smooth_check` compares the rounding, without the claw rule, with the picture test's points: 0.0009 apart at most.
  Its reference is made from the game's files by `rtr/tools/smooth_reference.py` and stays in `build/ref`.
- Booma: 370 triangles before, 5,920 after. The same Forest 1 fight, three runs each: 490, 491 and 482 frames a second
  before, 466, 486 and 488 after (headless, at three times the console's resolution, each frame's parts one after another).

#

## Fur (2026-12-26)

The Booma, the Gobooma and the Gigobooma have a short coat: 12 thin layers over the rounded skin, each one a cut-out of a
picture of hairs, so the tips stand out from the body. The importer makes the layers (sonarlib's `sl_ninja_smooth.fur`,
`coat.cpp` paints the hairs), so the game only draws them. Face, ears, claws, scales and hands are bare.

- `importer/rtr_shapes.txt` has a `fur` line and `hair` lines for each: how long the coat is at each corner. They are written
  by `rtr/tools/export_fur.py` from the picture test; `importer/rtr_models.txt` names the three models by their hashes.
- Speed, a Forest 1 fight with up to five Boomas, three runs each: about 0.3 ms more of the graphics card's time a frame, at
  three and at six times the console's resolution. The slowest frame is the same as without fur (2.6 ms).
- The package grows by 250 MB, as each of the forest's files holds its own copy of the layers.
- A new version of the model format: packages made before it draw no models and must be imported again.
- Played on 2026-12-26: the fur is noticeable and does not shimmer much.

## Head seams and shoulder pads (2026-12-26)

The Gobooma and the Gigobooma had a dark line up the crest of the head, from three causes, each with its own cure:

- The skin's corners at the crest lay on the black around the painted fur: `skin` lines in `importer/rtr_shapes.txt` slide them
  onto it.
- The Gigobooma's left and right halves were up to 0.009 apart, so they were not joined: sonarlib now joins corners nearer
  than 0.012 (it was 0.005). The hero's four models and the Booma and the Gobooma join as they did before.
- The top is as pointed as a claw, so it was kept sharp and the fur parted along it: a `blunt` line rounds it off. The claws,
  the horn and the teeth stay sharp.

The hero's orange shoulder pads were darker on their sides than the original's: a `light` line for each lights them as if
they leaned up a little, which puts them just under the original's brightness.

## The hero: a RAmarl with hair 2 (2026-12-26)

The body, head, hair and beret are rounded, with every RAmarl costume color and proportion. Other classes and hairstyles
are as they were. `importer/rtr_shapes.txt` holds what the plain rounding cannot know, written by
`rtr/tools/export_hero.py`: the gear edges that stay crisp, the flat gear piece, our own two sculpted hands, and the
corners put elsewhere.

- The hair's crown was a flat-topped box jutting out behind the beret, in the original too (found by tovox). It is now
  round and runs on into the long hair, and the beret's back is in a little, as rounding pushed it out past the head. The ear is out a little further, as the rounded hair would cover it.
- Three spots from tovox's playtest (2026-12-26). The light under the fringe, seen from her left, was two things. The
  hair's texture edge wrote depth where it hardly shows, which hid what lies behind it: a rounded model's edge is now cut
  clean. And the game draws hair from both sides, its inside lit as bright as its outside: the fringe now has a lining
  (`line` in `rtr_shapes.txt`) lit as facing the ground. The original has both faults too, and keeps them.
- The thumb's base was inside the grip, which cut it off: it now lies on the grip's side, with a pad from there into the
  cuff. The wrist's end, on both hands, is narrower and shorter, so that it stays in the cuff when the wrist bends.
- The same body is in three files (`plLbdy00.nj`, `plLnj.bml`, `plZsmpnj.afs`), and all are rounded alike.
- Proportions and face expressions move a rounded model by the sums its points were made with. The kit refused both for
  the head at first, which left the face undrawn; its tests now cover them.
- `rtr_smooth_check_plL*` compares each part with the picture test's points. Their reference comes from
  `rtr/tools/hero_reference.py`.
- Body: 807 triangles before, about 25,400 after, about 7,200 of them in each hand. Forest 1, two runs each: 1.27 to 1.29 ms of
  game work a frame before, 1.27 after. One frame while a floor loads takes 35 ms instead of 4: the blend to the
  character's proportions, made once.
- Known limits: one grip, so every weapon shows the handgun hand; the left arm does not reach for long guns; the side of
  the shoulder pads is darker than the original's, which was lit brighter than its shape. Being hit was not seen in the
  hidden runs.

## Two copies and the link (stage 1, Task 7, 2026-12-26)

Two people play together through a small program of ours, `rtr-link` (`rtr/link/`), while newserv on the host's PC does
the server's work:

```
friend's game -> rtr-link join == the internet, sealed ==> rtr-link host -> newserv <- host's game
```

Each game connection is one channel of numbered messages, sent again until they arrive and handed on in order. Packets
are sealed with AES-256-GCM, with a new key for each session, by Windows' own cryptography. Both sides find each other
in one
of two ways:

- **Lines.** Each program asks an address service (STUN) how this home looks from outside, and shows one line of text.
  The friends send each other that line and paste it. The line holds the internet address and half of the key, so it is
  for the friend only.
- **`--key <same words>` on both, and `--peer <host's address>` for the friend**: no service is asked. For Tailscale, the
  same home, and the tests. Anyone with the words can link, so choose ones that nobody can guess.

If nothing is heard for 15 seconds, the link counts as gone and closes the game's connections. Its own code and not
that of
Crests of Courage, which the plan named: that would have been a new download, and the parts we need were small.

```powershell
.\rtr\two.ps1                # server, link and two windows on one PC, with the friend on the far end of the link
.\rtr\two.ps1 -DelayMs 40    # the same with 40 ms added each way
```

The controller plays the window that was clicked last. Profiles, logs and the server's copied folder are in
`..\rtr-pc-run` (`two`, `two-host`, `two-friend`, `server`). The package is `link.pkg`, the original disc's.

Tests, each on 127.0.0.1 only:

- `python -m pytest rtr/link/tests/link_test.py -q`: a megabyte whole and in order, 5% loss with 60 ms each way, four
  connections at once, closing, a wrong key, strangers' packets, a dead host, a friend who starts again, pasted lines.
- `python rtr/tools/two_copies.py --newserv <exe> --out <new folder> [--link] [--delay-ms 40] [--loss 1] [--cut]
  [--forest] [--pickups 10]`: two hidden copies make characters, meet in a room and do what is asked. About 5 minutes.

### What was measured (2026-12-26)

Ten pickups each, both copies standing in Forest 1, hidden copies on one PC, original disc's data, milliseconds from
the touch to the item:

| Distance, there and back | Host | Friend |
|---|---|---|
| none | 33 | 33 |
| 80 ms | 34 | 100 |
| 200 ms | 34 | 234 |

- The host's wait is one step of the game (33 ms). The friend's is one round trip, rounded up to the next steps. The
  code says the same: the request goes to the game leader's copy, which answers. So the host must also be the leader,
  who is whoever made the room.
- With the server in the host's home there is no further detour. Instant pickups (the design's plan, stage 3) would hide
  the rest.
- Host's PC gone in the middle of a game: 15 seconds later the friend's game shows its own "line disconnected" message.
  START leads to the title. It does not close by itself for two minutes.
- Not measured yet: two homes, and the address service, which was only played by a stand-in on this PC (Task 8).

### tovox's playtest (2026-12-27, no added delay)

Both windows met in one room and fought in Forest 1. The host took one item, in 33 ms, the friend none. Found: enemies
stand in different places in the two windows. Cause, from the code: `TObjEneZako` (Booma family) picks its target and its
steps in each copy, from that copy's own clock and random numbers. No message carries an ordinary enemy's place;
`EnemyStateRecord` holds damage and status only. The link sent nothing twice and pre:burst does not override this code, so
the original game does the same. Fixed the same day, next section.

## Enemies in the same place (2026-12-27, a test, Forest only)

tovox asked for this before the next playtest. It works when more than one player is online on the same Forest floor;
alone, offline and elsewhere the game is untouched. HP, status and death still travel in the game's own messages, and a
hit still counts by the victim's own screen.

- `seam/rtr_enemy_rules.hpp`: for each enemy one copy leads, that of the player it is after, so that player sees it
  without delay. The others put theirs where the leader says and drop the steps their own game gave it. The lead goes
  to the next player when the enemy changes its target (at most once a second), and is taken over when the leader leaves
  the floor or is silent for 2.5 seconds. Test without the game: `rtr_enemy_rules_check` (up to 1 second one way).
- `seam/rtr_enemies.cpp`: the message, ten a second: place, heading, target, where it walks and
  its attacks, 32 bytes an enemy. It
  uses number 6x9E, a camera shutter whose handler in the game is empty, with a mark of ours. A number the game does not
  have (6xD0) made newserv end the connection.
- `override/find_nearest_visible_player.cpp` (Boomas, Rappies, Hildebears) and
  `override/TObjEneDD_enemy_find_nearest_player_in_range.cpp` (wolves, Mothmants): a follower's enemy goes after the
  leader's choice. `override/recv_pso_data_buf.cpp` takes the message out before the game's table.
- `--rtr-enemies-off` leaves the original behavior. `two_copies.py --enemies 110` compares every kind in Forest 1.

Measured with two hidden copies, the second reaching each group 5 seconds late. Distance between the same enemy in both
copies at the same moment, in the game's units (a Booma walks about 0.5 an update). Middle / 95 of 100 under:

| | original | no delay | 40 ms each way, 1% lost | 100 ms each way |
|---|---|---|---|---|
| all | 25.2 / 97.2 | 1.0 / 3.8 | 1.1 / 11.6 | 2.5 / 7.0 |
| Booma | 13.8 / 34.7 | 0.9 / 5.6 | 1.4 / 10.0 | 2.4 / 6.6 |
| Savage Wolf | 47.9 / 83.9 | 0.7 / 3.6 | 0.6 / 3.6 | 3.0 / 7.7 |
| Mothmant | 37.2 / 72.8 | 2.0 / 3.9 | 5.3 / 38.1 | 4.0 / 7.4 |

The runs did not all meet the same groups for the same time, so small differences between columns mean nothing. Single
moments are farther apart (up to 50), mostly when an enemy changes hands or a Mothmant darts after a lost message.

Also run with it: ten pickups in Forest 1 at 40 ms each way (100 ms each), and a cut line (the friend gets the game's
message, the host plays on). The cut came before both stood among the same enemies, so taking over from a lost leader is
proven by the rules' test only.

### Attacks and hits (added the same day, after tovox's second playtest)

tovox saw a Hildebear slide where it should leap, breathe fire in one window only, and hits that missed in one window and
landed in the other. In the original game every copy decides an enemy's attacks, and throws a hit's dice, by itself.

- The leader counts its enemy's attacks and names the one it chose; the word goes out at once. A follower's enemy starts
  none by itself (`override/TObjControl_run_task.cpp`) but makes the leader's, with the same dice for what is left to
  chance in it. It waits up to 0.4 seconds for a free moment, then drops it: waiting longer made every later one late.
  While a Hildebear is in the air its own leap moves it, not the leader's word.
- A player's attack on an enemy throws dice from the number of that player's attack, the same in every copy
  (`override/TObjAction_roll_physical_accuracy.cpp`, `..._calc_distance_accuracy_penalty.cpp`,
  `..._receive_physical_attack.cpp`). Techniques have no dice in their damage.
- `two_copies.py --enemies 60 --hits` lets both players strike and compares attacks and hits; `--floor 2` has Hildebears.

Measured on 2026-12-27 with two hidden copies in Forest 2, both players standing among the enemies and striking:

| | original | no delay | 40 ms each way, 1% lost | 100 ms each way |
|---|---|---|---|---|
| Hildebear, distance, middle / 95 of 100 under | 70.0 / 203.1 | - | 1.9 / 11.9 | 2.5 / 11.6 |
| Hildebear, attacks made in both | not counted | 14 of 14 | 29 of 29 | 12 of 13 |
| other enemies, attacks made in both | not counted | 68 of 69 | 38 of 39 | 62 of 66 |
| a player's hits and misses, the same in both | see below | none landed | 23 of 23 (9 misses) | 10 of 10 (3 misses) |

A follower's enemy attacks about 60, 100 and 160 ms after the leader's. The enemies' evasion was raised for the last row,
so that swings miss; with their own evasion some 60 more hits were all the same. No hit landed in the run of the
original (the script's players only reach Boomas well), so what it looked like there is known from tovox's own clip: 8 and
10, 17 and 19, MISS and 10. Hits seen by one copy only came before the later player had those enemies.

tovox's playtest before this, 40 ms each way: the host picked up 41 items in 33 ms each, the friend 47 in 100 ms each.

### Wolves' moves and a Rappy that runs off (2026-12-28, after tovox's third playtest)

tovox called the Hildebear "near perfect to the human eye". Two things were wrong in the clips.

- **Wolves slid.** Savage and Barbarous Wolves choose their moves in code of their own (`TObjEneDD::update_action_state`),
  with their own throws, and only their places were shared: one that rested here was pulled along while it walked there.
  Now the leader's word names the wolf's mode and the part of it (rest or walk, which side it circles on, the hop), and a
  follower's wolf does that instead of choosing (`override/TObjEneDD_update_action_state.cpp`). A lunge counts as an
  attack, as for the others. Being hurt, dying, appearing and the pack's reaction to a death stay with each copy.
- **A Rappy was there in one window only.** A hit from more than 100 units away makes a Rappy run off at once
  (`TObjEneLappy::run_hit_reaction`), and each copy measures that by itself, from places that are not quite the same. It
  ran off in one and stayed in the other. This is the likely cause of tovox's clip, not a proven one: the clip begins
  after it. Its host has no Rappy on the map while the friend's copy still has one. Now a Rappy that runs off in one copy
  does so in all, also after it was knocked down, the same way.
- Found on the way: a Rappy that sees a player before its first idle moment lands without its fall, and at a later idle
  moment the game lifts it into the sky. In a room of several players that lift is left out. A Rappy that falls and a
  wolf that jumps into sight are not led until they have landed.
- Also the original's: a Rappy that strikes on its way home then follows the player in its standing pose. It walks now.

`two_copies.py --enemies 80` now also compares what each enemy does, whether it is there in both, and how often a wolf
goes somewhere in a move on the spot. `--flight` lets only the host's copy say that the Rappies run off. In Forest 1,
before and after:

| | before: no delay | 40 ms, 1% lost | 100 ms | after: no delay | 40 ms, 1% lost | 100 ms |
|---|---|---|---|---|---|---|
| Savage Wolf, the same move in both | 79% | 71% | 67% | 99% | 98% | 98% |
| the friend's wolves, sliding while they go somewhere | 183 of 1418 | 250 of 1329 | 180 of 1006 | 0 of 1006 | 0 of 1048 | 0 of 1334 |
| Savage Wolf, lunges made in both | not counted | not counted | not counted | 17 of 17 | 17 of 17 | 9 of 9 |

With `--flight` two Rappies stayed 13 and 14 seconds in the friend's copy only; now none does.
In the original a wolf hardly slides (0 of 539), so the sliding came from sharing the places alone.

The Hildebear and hit runs again with this (`--hits --enemies 60 --floor 2`):

| | no delay | 40 ms, 1% lost | 100 ms |
|---|---|---|---|
| Hildebear, distance, middle / 95 of 100 under | 0.7 / 9.0 | 1.5 / 13.3 | 2.1 / 19.3 |
| Hildebear, attacks made in both | 9 of 9 | 12 of 12 | 34 of 36 |
| Savage Wolf, lunges made in both | 29 of 29 | 9 of 9 | 10 of 10 |
| other enemies, attacks made in both | 59 of 61 | 43 of 49 | 33 of 37 |
| a player's hits and misses, the same in both | none landed | none landed | 24 of 24 (9 misses) |

In the middle of these three runs Windows set the PC's clock back by 7.5 seconds; the logs were compared with that jump
taken out. The check uses the PC's running time since then.

### A shot the enemy got away from (2026-12-28, after tovox's fourth playtest)

In that clip the wolves' moves and the Rappies that ran off matched in both windows. One handgun shot at a wolf was a MISS
in the host's window and 7 in the friend's. A shot's target is fixed when it is fired; if the enemy is more than 8 units
from there when the shot arrives, the game counts it as a miss without throwing dice, and each copy judged that by its own
picture. The damage itself always followed the shooter's copy, so only the number on the screen was wrong.

Now the shooter's copy says how each shot ended and the others wait for that, at most half a second
(`override/TItemAttacker_deliver_delayed_weapon_hit.cpp`, `preburst_rtr_shot_ends`). `two_copies.py --enemies 60
--shots 45` gives both players handguns, 45 units from an enemy, and in the friend's copy only, the enemy jumps aside at
every second attack:

| | before, 40 ms | no delay | 40 ms | 100 ms |
|---|---|---|---|---|
| shots with the same end in both | 50 of 62 | 57 of 60 | 68 of 68 | 67 of 67 |

All 12 before were "got away" in one copy and something else in the other. The 3 without delay are of the check's making:
it raises the enemies' evasion in each copy at its own moment, and these were the run's first shots. Shots that only one
copy had are not in the table. Most are from before the later player had those enemies; the rest were not looked into (the
check puts the players elsewhere without telling the other copy). Bullets that are not of this kind, as from traps and
some rare weapons, still decide for themselves.

Not covered: the attacks of Mothmants (their places are shared), whether an enemy's attack hits a player (by the victim's
own screen, as before), three and four players in the real game (the rules alone were tested with three), other areas and
bosses. An enemy that one copy does not have at all is not brought back there.

## Two homes

- Both scripts look for [newserv](https://github.com/fuzziqersoftware/newserv)'s Windows program in
  `..\rtr-pc-run\newserv`, or take it with `-Newserv`.
- `rtr\host.ps1` is the host's side: the server, the link in its own window, one game. It asks two public address services
  (Cloudflare's and Google's STUN) how this home looks from outside; `-Key 'some words'` asks nobody, for Tailscale.
- `rtr\tools\pack_friend.ps1 -Out <new zip>` makes the friend's folder: the programs without debug data and without this
  PC's user name, `FRIEND.md`, two files to double-click, the licenses, and the source of both repositories and of the
  libraries (the GPL asks for it). It stops when something is not committed or a game file is in the zip. It uploads
  nothing. The friend imports their own original disc; the host has to play the original disc's data too (`link.pkg`).

## Fixed pre:burst bugs

- The bank's meseta was blank (found by tovox, 2026-12-26). `TWindowDeposit::set_meseta` wrote the balance at the console's
  offset 0x20, where a 64-bit PC keeps the number's color. Fixed in `override/TWindowDeposit_set_meseta.cpp`; the last
  check of `--rtr-packs-check` covers it. The converter does not name such a write when the pointer has no type; a
  search of the converted source found no other. The branch `fix-bank-meseta` holds this fix alone.

## GameCube and Dolphin saves

pre:burst reads and writes them since its commit `b53f7af` (2026-12-30), and turns older PC saves into the GameCube format
the first time the game starts. Tried here on copies of two test cards from before: both were converted. **Not tried yet:**
a real card with a Return to Ragol character. Until then use copies only, and never answer yes when the game offers to
delete a save it calls damaged.
