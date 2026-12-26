# Developing Polyrift

## 1. Put the project on GitHub

GitHub stores the code, its history, and builds it for you. It does **not** run the game server
(see HOSTING.md for that).

There are two ways to get the files there. Both end with the same result.

### Route A: through the website (no tools to install)

1. **Create the repository.** Sign in to GitHub, then open one of these links. They open GitHub's
   "new repository" form with the name already filled in:

   - Public (anyone can see and download it):
     <https://github.com/new?name=polyrift&visibility=public&description=Multiplayer+tank+arena+with+a+C%2B%2B+server+and+a+browser+client>
   - Private (only you, until you change it in Settings):
     <https://github.com/new?name=polyrift&visibility=private&description=Multiplayer+tank+arena+with+a+C%2B%2B+server+and+a+browser+client>

   Leave "Add a README", ".gitignore" and "license" **off**, and click **Create repository**.
   People can only download the game from a **public** repository.
2. **Unzip `polyrift.zip`** on your computer and open the `polyrift` folder, so that you are looking
   at `README.md`, `src`, `public`, `docs` and `.github`. On a Mac press Cmd+Shift+. in Finder to
   show the names that start with a dot.
3. **Upload.** On the page GitHub shows after creating the repository, click the link
   **uploading an existing file**. Select **everything inside** the `polyrift` folder (Ctrl+A, or
   Cmd+A) and drag it onto that page. Drag the contents, not the `polyrift` folder itself and not
   the zip: `README.md` must end up at the top level of the repository. Wait until the files are
   listed (there are 52, `.github/workflows/build.yml` included), then click **Commit changes**.
4. **Check that `.github` arrived.** The file list should show a `.github` folder. Some browsers
   skip dot-folders when dragging. If it is missing: **Add file → Create new file**, type
   `.github/workflows/build.yml` as the name (typing the slashes creates the folders), paste in the
   contents of that file from your computer, and commit. Without it nothing is built automatically.

To change something later the same way: open a file on GitHub and click the pencil to edit it, or
use **Add file → Upload files** to replace files with newer copies.

### Route B: with git (better once you edit the code regularly)

1. Create the repository as in step 1 of Route A.
2. In the project folder, run:

   ```
   git init -b main
   git add .
   git commit -m "Initial commit"
   git remote add origin https://github.com/YOUR-NAME/polyrift.git
   git push -u origin main
   ```

   "In the project folder" means a terminal opened inside the unzipped `polyrift` folder on your own
   computer (Windows: click the folder window's address bar, type `cmd`, press Enter), with Git
   installed from git-scm.com. GitHub Desktop does the same with buttons: add the folder as a local
   repository, commit, then *Publish repository*.

### After either route

Open the repository's **Actions** tab. The "Build" workflow compiles the server on Linux, macOS
and Windows and runs its self-test on each (on Linux it also checks the browser's packet reader
in Node). A green tick means that platform works. If one is red, open it to read the compiler
error or the line that says `FAILED`.

The build is free for public repositories; private ones get a monthly allowance of build minutes
that depends on your GitHub plan.

### Publishing a downloadable version

On the website: **Releases → Create a new release → Choose a tag**, type `v0.1.0`, pick
**Create new tag on publish**, and click **Publish release**. Or with git:

```
git tag v0.1.0
git push origin v0.1.0
```

Either way, a tag starting with `v` makes the same workflow build all three platforms and, a few
minutes later, attach the downloads to that **Release**:
`polyrift-windows-x64.zip`, `polyrift-macos-arm64.tar.gz` and `polyrift-linux-x64.tar.gz`,
each with the program, the `public` folder, `README.md` and `CHANGES.md` (which the start screen's
What's new reads) ready to run. The macOS build is for Apple Silicon;
on an Intel Mac, or if macOS refuses to open the unsigned download, build from source with `make`
(two minutes, and no warnings).

## 2. Seeing your changes in the game

| You changed… | To see it |
| --- | --- |
| Anything in `public/` (drawing, HUD, menu, controls) | Save the file and **refresh the browser**. The server reads these files fresh on every request, so no restart is needed. |
| Anything in `src/` (rules, tanks, bots, modes, networking) | **Stop** the server (Ctrl+C), **rebuild**, **start** it again. Open browser tabs reconnect by themselves within a couple of seconds. |
| The layout of the binary packets (`Room::writeSnapshot` in `proto.cpp` and `onUpdate` in `net.js`; `applySnapshot` in `tests.cpp` is the self-test's copy of the reader) | Change both sides together and add 1 to `PROTOCOL_VERSION` in `src/room.hpp` **and** `PROTO` in `public/net.js`. Browsers still holding the old client then reload themselves instead of misreading packets. `make test` checks the C++ copy; `make test-client` (Node 22 or newer) runs the real `net.js` against the server. |

Rebuild commands:

```
make                                   # Linux / macOS
cmake --build build --config Release   # Windows (or anywhere you used CMake)
```

Run the server **from the project folder** (`./polyrift` or `build\Release\polyrift.exe`) so it serves
the `public/` you are editing. CMake also copies `public/` next to the executable, every time you
build (also when only `public/` changed), so a server started from the build folder shows a change after the
next build, not after a refresh. `make` copies nothing.

Getting a change to other people is a separate step: your own machine shows it immediately; GitHub
has it after `git push`; players on a public server see it after you update that server
(HOSTING.md, "Updating the live game").

### A normal working session

```
git pull                         # get the latest version
# ...edit, rebuild, test in the browser...
git add .
git commit -m "Add Quad tank"
git push                         # GitHub rebuilds on all three platforms
```

For anything risky, work on a branch (`git switch -c new-mode`), push it, and open a pull request;
the build runs on the pull request before you merge.

### Updating the docs with AI

The code is written by hand; the Markdown docs and the user manual are written with AI assistance
(see `workflow_and_ai_declaration.md`). An AI chat does not remember earlier chats, so when the docs
need bringing up to date, attach the files that changed along with this document and the README for
orientation, and review what it writes before committing it.

## 3. Tools for testing

| Tool | What it is for |
| --- | --- |
| `./polyrift --start-level 45` | Everyone spawns at max level, so you can try any class immediately |
| The **Sandbox** slot (or `./polyrift --slots sandbox`) | Free levels, any class with T, and a panel that spawns polygons and bosses, sets your level and adds bots, with operator tools: teleport, remove, walls, vanish, size and any stat |
| The **Developer tools** (with `--dev-code`) | The same operator tools in any arena, plus Repair and No damage: test a class in a real Domination or Boss Rush game |
| `--admin-token` and a second browser | Try the `$` commands; `logs/operators.log` shows what was done |
| `./polyrift --sim ffa 180` | Bots only, no network, at full speed: three simulated hours take about half a minute. Prints each game's result as it happens, then the summary and a table of kills and deaths by class. Any mode name works; `--seed N` gives a different run, and `--bots`, `--bot-level`, `--free-level`, `--boss-minutes` and `--mutations` apply. Run several seeds before trusting a number. |
| `http://localhost:3000/#gallery` | Draws every tank class from `defs_tanks.cpp` and `defs_bosses.cpp` on one screen |
| `./polyrift --selftest 20000` (or `make test`) | Simulates every mode with bots and a random fake player, no network. First checks the rules on small scripted arenas (shared score, kill + assist, death summary, Smasher stats, Assembler blocks, regeneration and shield numbers, the trap limit, kept and starter drones, the bounty, the bots' builds and dodging, one check for every newer mode, the Polygon Kings and which bosses the waves of Boss Rush and Endless bring (`testBossWaves`), and rules that hold in any mode, such as `$close` and `$kick`, shared chat, disguised words, the Sandbox's tools between players, walls that push nothing off the map, a captured dominator's old traps and captures while the arena closes (`testHouseRules`)), then feeds the server malformed and random packets (`malformed input`), attacks a real server on a free local port with bad HTTP requests (heads past 16 KB, slow readers and a client that stops reading included) and WebSocket frames (messages in pieces included), checks which pages may connect and which count as its own (DNS rebinding), the addresses `--trust-proxy` and `--proxy-address` believe and IPv6 players by their /64, its limits per address (plain HTTP too) and wrong join tokens (`network`), tries every command-line option with bad values (`command line`), checks the developer code's guard (`developer code`: per address, one a second, longer lock-outs, and a page of another site not listened to), the whole-server leaderboard and the prediction bytes (`leaderboard and movement`), free score, hidden leaders and names two players share (`hardening`), and checks keeping the tank through a reload, a copy of the tab and a closed tab, the limit of tanks per address, and closing the tab in a fight (`keep the tank`), drone repel (`drone repel`), every version of every mode in the default slots (`versions`: names, mazes kept clear and mirrored, wormholes symmetric and on open ground), wormholes up close (`wormholes`), Assault (`assault`, including that no dominator can hit another from its seat, and that no bot stays wedged behind one: 384 tries), the status effects (`status effects`: every stacking rule, the two-effect limit, Shock's cooldown, resistances, kills by damage over time, the snapshot's status part, and a balance line), moderation and the new content (`staff and content`: the word filter, tokens, every `$` command and who may use it, the ban and role files, team chat, satellites and how evenly they are spread, the new polygons, the operator tools, an empty Sandbox going back to how it started, Odin, the Riftwarden, shiny Sentries, `--snapshot-rate`) and attempts to abuse them (`exploits`: random packets to the code box, chat and the tools, the tools' limits, staff ranks and ban lengths, report spam, satellites against spawn protection, maze walls and wormholes, a vanished tank in the snapshots, also while it is hit, and quiet polygons in all 46 versions). `endings` checks how a round ends when nobody reaches the goal (overtime, draws, a contested hill, the closing circle), `fair ends` what happens when two things fall in the same tick or the arena is closing, and `plain rules` rules that were never checked on their own (winning Domination and Battle Royale, a dropped flag's way home, an enemy base, a Healer and itself). The `snapshots` group also counts the quiet polygons the client kept while they were left out. It then prints entity counts, top scores, kills, assists, polygon and boss statistics, how often each status effect landed, dominator captures, milliseconds per tick and bandwidth per player. Use it after balance changes and to catch crashes. |
| `make test-client` | Optional: runs the real `public/net.js` in Node (22 or newer) against the server in seven modes and checks that it reads every snapshot exactly. Use it after any change to `writeSnapshot`, `onUpdate` or `PROTO`. GitHub runs it on Linux |
| `./polyrift --bots 0` | Empty arenas, useful when testing with a friend |
| Open several browser tabs | Each tab is a separate player (up to `--max-per-ip`, default 6) |

To hunt memory bugs on Linux or macOS, build once with the sanitizers and run the self-test (this
includes its packet fuzzing and network checks):

```
g++ -O1 -g -std=c++17 -fsanitize=address,undefined -pthread -o polyrift_check src/*.cpp
./polyrift_check --selftest 20000
```

## 4. Changing the game

**Add a tank class** in `src/defs_tanks.cpp`: describe its guns, then link it into the tree (the
`link` lines at the end of `buildTankDefs`). Computer-controlled classes go in `src/defs_bosses.cpp`;
the gun builder and the reusable gun templates both files use are in `src/defs_build.hpp`.

```cpp
add(make("Quad", 2, {GB(0, 1.9f, 0.8f), GB(90, 1.9f, 0.8f), GB(180, 1.9f, 0.8f), GB(270, 1.9f, 0.8f)}));
...
link("Flank Guard", {"Hexa Tank", "Tri-Angle", "Trap Guard", "Quad"});
```

`GB(angleDegrees, length, width)` makes a barrel; chain `.ox()` (sideways offset), `.asp()` (flare),
`.delay()`, `.reload()`, `.stats(speed, damage, health)`, `.spread()`, `.recoil()`,
`.type(G_TRAP / G_DRONE / G_BLOCK / G_SWARM / G_MINION / G_DECOR)`, `.orbit(radius, spin)` (satellites, below). The second argument of `make` is the tier
(1, 2, 3 = unlocks at level 15, 30, 45). The client receives the definitions when it connects and
draws the new class automatically; check it in `/#gallery`.

Special abilities are also data:

| You want | How |
| --- | --- |
| An auto-turret that aims and fires by itself | `t.turrets.push_back(autoTurret(angle, distance, size, arcDegrees))`, or `turret(...)` with your own guns. `autoOf("Auto-X", "X")` copies a class and puts a turret on top |
| A missile that fires its own guns | define the guns once with `addSub(...)`, then give a barrel `.sub(SUB_...)` (see Skimmer, Twister, Rocketeer) |
| A block with a turret on it | same, with `addSub(..., aim = true)` (see Engineer) |
| Bullets that weave | `.wave(amount)`; a negative amount starts on the other side (see Desmos, Helix) |
| Drones that hunt on their own | `.indep()` on a drone barrel (see Hybrid) |
| Drones that shoot | `.armed()` (see Overdrive); small tanks that shoot: `.type(G_MINION)` (see Factory) |
| Shapes that become drones when destroyed | `t.necro = 1 << F_SQUARE` and `t.maxDrones` (see Necromancer) |
| A shot that vanishes at a set distance | `.leash(distance)` (see the dominators) |
| A shot that shoves instead of hurting | `.knock(strength)` with a tiny damage value (see Base Protector) |
| Bullets that repair team-mates | `.heal()` on a barrel (see Healer and the Sanctuary's turret) |
| Invisibility while standing still | `t.invis = 0.03f` (see Stalker) |
| Zoom while alt-fire is held | `t.zoom = 600` (distance the view slides; see Hunter, Predator) |
| Cannot be damaged | `t.godmode = true` (see Anti-Tank Machine Gun; only sensible for hidden classes) |
| A polygon body | `t.shape = SH_SQUARE` (or `SH_TRI`, `SH_PENT`; bosses also use `SH_BODY6`, `SH_BODY7`, `SH_BODY8`) |
| A ring of turrets round the body | `t.shape = SH_FORT` draws a dark octagon under a round body, 1.48 radii out, that turns with the tank; mount the turrets on it with `turret(angle, 1.16f, ...)` in a loop (see Anti-Tank Machine Gun, which has sixteen and no barrel of its own) |
| Blocks that fuse when they touch | `.merge()` on a block barrel (see Assembler); the rule is in `Room::collidePair` |
| A block whose turret repairs team-mates | a sub built with `addSub(..., aim = true)` whose gun has `.heal()` (see Surgeon) |
| Satellites that circle the tank | `satellite(radius, spin)` from `defs_build.hpp` (or `.orbit(radius, spin)` on any barrel: `G_ORBIT`), with `t.maxDrones` as their number. The radius is in tank radii; fire doubles it and alt-fire takes it to 0.55; a negative spin turns the other way. The satellites are always spread evenly: a class with several launchers of the same radius fills one circle with them, one with two radii shares `maxDrones` between its two circles (Tempest). See the Whirlwind line at the end of the playable classes, and Odin and the Riftwarden; the movement is the `orbit` block at the top of `Room::thinkDrone`, and who sits where on a circle is `orbitPlaces`, `Room::orbitPlace` (a new one) and `Room::orbitDeal` (the ones kept through a class change), all in `combat.cpp` |
| Drones drawn as squares, pentagons or eggs | `.dshape(4)`, `.dshape(5)`, `.dshape(6)` on a drone barrel (see the mysticals) |
| A status effect on what a barrel fires | `.fx(ST_POISON, damage a second, seconds, stack cap)`; `ST_BURN` (damage a second), `ST_ICE` (share of speed, e.g. `0.15f`), `ST_SHOCK` (share added to reload), `ST_ACID` (share of extra damage taken), `ST_LEECH` (damage a second). See the Alchemist line at the end of the playable classes in `defs_tanks.cpp`; the rules are in `src/status.cpp` |
| Elemental extras | `.fxFlag(FX_CHAIN)` a Shock jumps to one more enemy (Tesla); `FX_SPREAD` a Burn jumps when its victim dies (Wildfire); `FX_COMBO` Burn + Frost hits set off a Thermal Shock (Catalyst); `FX_AURA` a trap that poisons everything near it instead (Miasma); `.fxCd(seconds)` Shock's cooldown on a target |
| A projectile that bursts when it dies | a sub built with `addSub(...)`, then `SUBS[index].onDeath = true` (see Meteor's sparks) |
| An auto-turret that ignores the cursor, or goes for an unslowed enemy | `tu.indep = true`, `tu.unslowed = true` on the `TurretDef` (see Rime) |
| How a boss resists status effects | `t.npc = NC_BIG` (celestials, terrestrials, eternals) or `NC_ELITE` (the default for other bosses); `t.minor = true` for a small boss that dies quietly (Sentries) |
| A boss that keeps crashers round it | `t.crashers = 6` (see Blight Matriarch, Legionary Crasher) |
| A boss that closes right in while it fights in its own style | `t.charge = true` (see Legionary Crasher; `AI_RAMMER` does it by itself) |
| A boss drawn as a gem, jewel, cube, tesseract or present | `t.look = FOODS[F_GEM].look` (see the Polygon Kings); `drawTank` in `render.js` draws it with `drawLook` |
| Its own set of stats | `smasherStats(t)`: sets `t.statCap`, `t.statMask` and `t.engine` (Reload becomes Engine Acceleration) |

`./polyrift --selftest 1500` checks that every class can be reached from Basic and prints a line
for each mistyped name in a `link(...)`.

**Developer tank and operator tools**: start the server with `--dev-code` and a code of 8 characters or more (there is
no default: without the option nobody can become a developer), click the small **server owner** link under Play on the start screen, type that code into the **Developer code** box that opens, click **Unlock**, and press Play. Press **T** and click any class,
including the hidden computer-controlled ones. This is the quickest way to try a class you are
working on. The check is `case 5` in `Room::onMessage`, and the guessing protection (five wrong codes lock out
the address they came from, `DEV_TRIES` and the constants beside it) is at the top of `session.cpp`;
never put the real code of a public server in the repository. A developer also has the operator tools
in every arena (Sandbox commands 10 to 17, `Room::toolCommand` in `sandbox.cpp`; the panel is
`drawSandbox` in `hud.js`, whose buttons send `sendSand`). The checks on what a tool may touch are at the
top of each `case` there.

**Moderation**: `src/moderation.cpp`. The top half is the `mod::` functions every arena shares (tokens,
bans and the ban file, the word filter and its list `g_words`, report limits, the logs); the bottom half
is the Room's side: `Room::chatLine` (messages 9 and 12, where chat is rate-limited, filtered and kept for
reports), `Room::staffCommand` (every `$` command, with the role each needs in `need(...)`), and
`Room::buildGlobalBoard`. A staff token is checked in `case 5` of `Room::onMessage` beside the developer
code, so it shares the guessing guard. To add a command, add a branch to `staffCommand`, call `need()`
with its role and `logged()` for the staff log, and add it to the `$help` text. A command that takes a
player and then something else splits its text with `Room::splitWho` (names with spaces, names in quotes,
and a question back when two players could be meant). `$kick` and `$ban` set `Client::removed` and call
`Room::forgetHeld`, so nothing is kept for the player; whatever puts a tank somewhere else (`$team`, the teleport tool, a wormhole) calls
`Room::bringDrones`, so its drones come along; `$close SECONDS` has a clock of its own
(`staffCloseAt_`), because `closeAt_` means that the game is decided and stops it. The word filter looks
twice: `mod::filter` for the plain words (`startsWord` lets a letter held down count once), then `unmask` for
words in disguise (look-alike letters are the table in `latin`). `FINE_WORDS` are ordinary words that start like
a listed one; a word that only ends in one needs a place of its own in `g_words`. The browser's own filter
(`CENSOR_WORDS`, `CENSOR_FINE` and `CENSOR_RES` in `settings.js`) is a copy of these lists: change both. An
address typed by hand (the ban file, `$unban`) goes through `typedAddress`, so any spelling of an IPv6 address
matches the /64 a visitor is known by. The ban file belongs to its owner: `banLine` reads one line of it, and
`saveBans` changes only the lines of the bans that were made or lifted, writes the new text to a file beside it
(`bans.txt.new`) and puts that in its place. The accented letters in `latin` are why `CMakeLists.txt` gives Visual
C++ `/utf-8`: without it that table is misread. Chat's allowance for each address is `CHAT_SHARE`, `CHAT_SHARE_TICKS` and
`CHAT_OWN_TICKS` in `room.hpp`. Which characters count as blank or hidden in names and chat is decided by
`textHidden`, `textBlank` and `textModifier` in `util.hpp`. Bans are checked by
`net::Server::refuse`, which `main.cpp` points at `mod::banned`; kicks go through `Room::kickClient` and
`Room::kickAddr`, which `main.cpp` sets to close the connections.

**Boss Rush**: all of it is in `rush.cpp`. `Room::rushLogic` starts the waves and holds the win and lose
conditions; `Room::spawnWave` hands each wave to one of three functions:

- `Room::rushWave` (Boss Rush): different bosses every game. The stretches of waves in which a special boss
  comes are `RUSH_SPECIALS`, the chance of a second one `RUSH_SECOND_SPECIAL`, the kinds and the wave each
  may come from `specialKinds`, and the share of their health they arrive with `specialHealth`.
- `Room::endlessWave` (Endless, waves 1 to 20): the big bosses on fixed waves, in one `switch`.
- `Room::randomWave` (Endless, wave 21 and on): every boss is one roll over all of `BOSS_KINDS`. How many
  come and how much health they have are its first few lines.

The lesser bosses of the first two come from `lesserBosses` (which joins from which wave) and the kings whose
tier may come (`KING_WAVES`), and arrive through `waveEscorts`; the uninvited guests (Nemesis, Riftwarden,
Bob) are `waveGuests`. Every boss goes through `waveBoss`, which finds it a place in a corner clear of the
others. The size of the team is `teamMembers()`, which in Boss Rush counts a player only while
`Room::helping` says so (`HELP_WINDOW` in `room.hpp`); `manageBots` uses the same rule.
`RUSH_WAVES` in `room.hpp` is the number of waves. Size, health, speed and reward of every boss are in the
`BOSS_KINDS` table in `room_internal.hpp` (the first `BOSS_REGULAR` entries, a number at the top of
`rush.cpp`, are the ones that visit every arena);
sanctuaries are set up in `Room::setupSanctuaries`. Every boss of a wave arrives inside one of four
corner bases, which belong to `TEAM_BOSS`: `Room::setupTeams` makes them and `waveBoss` deals the
wave round them. A base burns intruders and removes their shots (`Room::integrate`), as a team's
base does. `Room::setupProtectors` stands an Anti-Tank Machine Gun in the middle of each and stores
how far its turrets reach in `Base::reach`; the client shades that ground (`frame` in `render.js`)
and the bots keep 250 units clear of it (`Room::botThink`). To move the guns' reach, change the
turret range or `fov` of the class in `defs_bosses.cpp` (a developer who drives the class gets the same
reach); the size of a corner is the `s` in `setupTeams`, which 4 Teams shares.

**Score, kills and assists**: `Room::hurt` records who damaged a tank or polygon and how much
(`Entity::hits`, through `Room::creditHit`, which damage over time in `status.cpp` calls too, so a kill by
Poison or Burn counts like any other), `Room::damageShares` turns that into each player's part, and the payouts are in
`Room::reap` (polygons) and `Room::onTankDeath` (tanks and bosses). Do not look up whoever did the damage with
`Room::get`: `Room::fighter` also finds a player who has taken a dominator's seat since, and `Room::foe` (for rewards) a tank
that was destroyed in the same tick too.

**Polygons**: shapes are the `FOODS` table, sizes the `TIERS` table and mutations the `MUTATIONS`
table in `defs.cpp`. The first five shapes (`F_PLAIN` of them) are the ones that grow into each other;
the eight after them (heptagon to present) are rolled now and then in `Room::spawnFood` and never grow.
A `FoodDef`'s last number, `look`, tells the client to draw it as a gem, jewel, cube, tesseract or
present instead of a flat polygon (`drawLook`, called from `drawPolygon` in `render.js`). **Every polygon
needs its Polygon King**: a new shape also needs a `king(...)` line in `defs_bosses.cpp` and five rows
("Name King 1" to "Name King 5") at the end of `BOSS_KINDS`, in the order of `FoodType`, because
`endlessWave` picks one king for every shape by its number; without them the server reads past the end of a
list and crashes, and so does the self-test. The shapes'
3D names for the Polyhedral mutation are the `solids` list in `foodName`. What spawns and how often is
`Room::spawnFood` (polygon groups at its end); growing is `Room::evolveFood`; crashers think in
`Room::crasherThink` (`ai.cpp`). The client draws them in `drawPolygon` (`render.js`). A polygon's kind
travels in bits 0-2 and 6-7 of its shape byte, so there is room for 32.

**Bosses, protectors, closers**: their classes are the `hidden` entries in `defs_bosses.cpp`.
Their size, health and timing are in the `BOSS_KINDS` table (`room_internal.hpp`), `Room::spawnBoss`
(`rush.cpp`), `Room::setupProtectors` (`map.cpp`) and `Room::closeArena` (`room.cpp`); how they think is in `ai.cpp`. To add a boss, add a hidden class
and a line to `BOSS_KINDS` (among the first `BOSS_REGULAR` lines if it should visit every arena, and
bump that number). A row in `BOSS_KINDS` is enough for the Sandbox's list and for Endless after wave 20,
where every row is as likely as the next. For Boss Rush, add its name to `lesserBosses`, or to one of the
lists that `specialKinds` draws from. Shiny Sentries are `Room::shinySentry` (`rush.cpp`).

The **Polygon Kings** are made by the `king` helper at the end of `defs_bosses.cpp`: one line for a polygon
gives all five tiers their body, weapons and style (the comment above it says what each tier adds), and
their size, health, speed and reward are the last rows of `BOSS_KINDS`, whose last number is the tier. The
**Legionary Crasher** is built just before the Sentries, in layers of turrets (`layer`). A triangle boss is
hit on the tips of its corners too: `TRI_TIP`, `triangleBoss` and `triangleReach` at the top of
`combat.cpp`, used in `buildGrid` and `collidePair`. A boss that floats over maze walls takes the straight
way in `Room::marchStep` (`ai.cpp`).

**Tune numbers**: base stats are constants at the top of `src/combat.cpp` (a tank's size, `BASE_SIZE`,
at the top of `src/spawning.cpp`); what each skill point does
is in `Room::refresh` (body, health, shield) and `Room::fireGun` (bullets); map sizes, bot counts and
food amounts are in the `Room` constructor; polygons are the `FOODS` table in `defs.cpp`.

**Change bot behaviour**: `src/ai.cpp`. Bots only set the same three inputs a player has
(move direction, aim point, fire), so they cannot cheat by accident. `Room::botPlan` runs when a bot
spawns: it sets the bot's difficulty, picks the level-45 class it will work towards and the skill
build that suits it. The builds are the `BOT_BUILDS` table: one row per playstyle (`BotStyle` in
`defs.hpp`), ten numbers that add up to 42. Which playstyle a class has is worked out from its guns
by `classify()` in `defs_tanks.cpp`, together with two more hints for the bots: `thrust` (firing
pushes the tank forwards, so it turns round to flee) and `wave` (its bullets weave, so it aims off;
`Room::waveAimFix`). A bot gives up on a polygon it gets nowhere with after `FARM_PATIENCE` and leaves
polygons alone for `FARM_REST` (above `Room::botThink`). `Room::botDodge` is the sidestep, `Room::pickGoal` is where a bot goes when it
has nobody to shoot (each mode's objective is a few lines there), and the `must` block in
`Room::botThink` is for places it has to go whatever else is happening (home with the flag, back
inside the Battle Royale circle).

**Add a mode**: add a value to `enum Mode`, a case in `Room::configure` (map size, teams, maze),
anything it places on the map in `Room::populate`, its rules in a function called from
`Room::modeLogic`, its name in `parseMode` (`cli.cpp`) and the self-test list in `selfTest` (`tests.cpp`), and a
`MODE_INFO` line in `public/input.js`. The newer modes are worked examples: each has a few lines of state in
`room.hpp` ("state of the newer modes"), is reset in `configure`, and has one function in
`src/modes.cpp` (`tagLogic`, `brLogic`, `motherLogic`, `kothLogic`, `siegeLogic`, `ctfLogic`). Assault, the
most recent, has a file of its own (`src/assault.cpp`: its map, `setupAssault`, `assaultLogic`). A mode
with a winner calls `win(text, sub, colour)`, which shows the banner and closes the arena. A rule that captures or wins something should do nothing once the arena is closing (`closing()`), as `siegeCapture` and
`assaultCapture` do; and a turret that changes sides should take what it fired with it. Two things can be decided in the same tick (both flags
captured, both Motherships destroyed): look at both before calling `win`, and give a level score a `DRAW`, as `ctfLogic` and `onTankDeath` do. What the
players need to see goes into the `lb` message in `Room::sendBoards` and is drawn by `drawHud`.
The start-screen list builds itself from the server's slots, so no button is needed. To
play it, put its name in a slot: `--slots ffa/maze,2tdm/4tdm,yourmode`, or change `DEFAULT_SLOTS`
in `cli.cpp`.

**Versions of a mode** (Maze, Portal): a slot holds `Variant`s (`room.hpp`): a `Mode` and two flags.
`Room::configure` gives a maze version the maze map and the name "Maze ..." / key "maze...", and a portal
version the name "Portal ..." / key "portal...", and sets `Room::maze` and `Room::portal`; `Room::mode` is
always the rules, so a rule that checks the mode works in every version. A new mode gets its versions
for free if what it sets up on the map is listed in `Room::objectiveSpots` (`map.cpp`): the maze keeps
those spots clear and connected, and wormholes keep away from them. `parseVariant` (`cli.cpp`) reads
the names: `maze` and/or `portal` in front of a mode's name. A portal version is a 29-cell map in four
parts (`Room::portalWalls`, or `generateMaze`, which then mirrors one part into the others); a mode that
puts something in the middle of the map has to say where it goes instead (`motherSpot`, `flagHome`,
`hillSpot`, `zoneCentre` in `map.cpp` and `modes.cpp`). Bots cross between parts with `Room::routeStep`.
Assault's maps are drawn by hand at the top of `src/assault.cpp`, one character a cell, like Siege's.
Keep the single wall cells beside the upper dominator of each neighbouring pair: without them a player
sitting in a Destroyer or Bastion Dominator (1,120 units) can destroy the next one from the seat. The
self-test (`testAssault`) checks every pair on both maps, so a map that opens a line of fire fails it.
Wormholes are in `src/portal.cpp`, their
numbers are the `WH_` constants in `room.hpp`, the clients get them in the `wh` list of the `lb`
message (sent at once whenever one opens, opens fully, starts closing or goes) and draw them in
`drawHoles` (`render.js`). The init message carries `base`, `maze` and `portal`, from which
`modeInfo` (`input.js`) describes any version.

**Maze layouts**: the `styles` table in `Room::generateMaze` (`map.cpp`). Each line is one layout:
how many thin wall pieces and how long, how many solid blocks and how big. Add a line to add a
layout. Layouts that would cut off a base or a dominator are thrown away and re-rolled.

**Siege maps**: Siege does not use the maze generator. Its map is drawn by hand in `SIEGE_LAYOUTS` at
the top of `map.cpp`, one character for a cell (the comment there lists them: walls, the numbered
gaps of the gates, the Citadel, the two bases and the cells each team respawns in).
`Room::generateSiegeMap` reads a layout into the wall grid, numbers the zones of the route by
flooding out from the attackers' base, and remembers where the dominators stand; `setupSiege`
(`modes.cpp`) puts a dominator in every gap. Nothing else knows the map's shape: the rules, the
spawns and the bots only ask which zone a point is in (`Room::siegeZoneAt`) and whether a gate
still stands, so a ring layout or a straight lane is one more entry in the table. A layout must be
27 × 27 cells, the grid `Room::configure` gives Siege. The self-test checks the map its games are
played on: one gap in each wall, a plaza in front of every gate, nothing walled off. Siege's
numbers are the `SIEGE_` constants in `room.hpp` (the clock, overtime, gate size, regeneration, the
bots' habits) and at the top of `modes.cpp` (the health of the gates and the Citadel).

**The dominator key, the Sandbox host, idle players**: the key's numbers are the `SEAT_` constants in `room.hpp` (range, cooldown, how long a driver keeps a seat a team-mate wants) and `MOTHER_LEASH`; the rules are `Room::toggleDominator` and `Room::releaseDominator` (`session.cpp`) and `Room::motherLeash` (`modes.cpp`). Who may do what in a shared Sandbox is at the top of `Room::sandboxCommand` (`sandbox.cpp`); the host is chosen in `Room::sandHost`, and `Room::sandSay` limits announcements (`SAND_SAY`). The host's two switches for everybody rest `SAND_SWITCH` seconds, and `SAND_POLYGONS` is shared out like the bosses and bots. A slot that goes on from the Sandbox to another mode leaves the bots and their skill behind (`resetArena`). `Room::keptApart` keeps two players from touching or shooting each other while one of them has no damage, vanish or a bigger tank switched on (asked in `collidePair` and `applyFx`). The list of every boss is `drawBossList` in `hud.js`, open while `sand.list` is true. A tool that waits for its point gets it from `useTool` in `net.js` (a click or a tap). A Sandbox that has been changed (`sandUsed_`) goes back to how it started once nobody has played there for `SAND_EMPTY` seconds (`Room::sandLeft`); until then `Room::awake` keeps it ticking with nobody connected. Tag remembers who left on which team in `Room::tagRemember` and `Room::tagRecall` (`modes.cpp`, `TAG_REMEMBER`). Idle players are handled by `Room::idleLogic` and `Room::dropIdle` at the end of `session.cpp`; what counts as doing something is decided at the top of `Room::onMessage` (on the death screen only Play does).

**Battle Royale's countdown**: `brStartTick_` is when the battle begins, and `brWaiting_` is set when that moment came with fewer than two tanks: the last ten seconds then begin again once there are two (`Room::brLogic`).

**Slots**: a `Room` is created with a list of modes and calls `configure` with a random one every
time `resetArena` starts a new game. A mode that never ends on its own (`Room::openEnded`) only
re-rolls when the `--arena-minutes` timer closes it.

**Free score, the bounty, regeneration, the trap limit**: `TankData::freeScore` (`room.hpp`) is the part
of a tank's score that cost nothing. Anything that gives score without play must go through
`Room::addFreeScore` (`spawning.cpp`, used by the level-up key in `combat.cpp` and the bots in `ai.cpp`),
or set `freeScore` as `Room::setLevel` and `Room::spawnTank` do; anything that carries score from one
life to the next must carry its free share with it (`Room::keptFree`, `Client::keepFree`,
`Client::domFree`). Kills (`Room::onTankDeath`) and the bounty (`Room::bountyLogic`) pay from
`Room::earnedScore`. The bounty's numbers are the `BOUNTY_` constants at the
top of `src/modes.cpp`; `LEAD_SHOW_ALPHA` in `room.hpp` is how visible the leader must be for the `lead`
list to give its place; health and shield regeneration are the `REGEN_` and `SHIELD_` constants at the
top of `src/combat.cpp`; the trap limit is `TRAP_CAP` in `defs_tanks.cpp` (any class can have one: set
`t.maxTraps`). Starter drones are `t.starter`.

**Status effects**: the numbers every class shares (the beat `FX_TICK`, the two-effect limit, Frost's,
Acid's and Leech's caps, Shock's cooldowns, Thermal Shock) are the `FX_` constants in `src/room.hpp`; each
elemental class's strengths are the `PSN`, `BRN`, `ICE_T`, `SHK`, `ACD` and `LCH` numbers at the start of the
elemental line in `defs_tanks.cpp`; how much each kind of target resists is the table above
`Room::fxResist` in `src/status.cpp`. The `status effects` group of the self-test prints a balance line
(a Viper dart against a glass cannon, one Burn, two slows) to check a change against.

**Change how things look**: `public/render.js` (`drawTank`, `drawEntity`, `frame`; colours in the
`COLORS` array at the top) and `public/hud.js` (`drawHud`), menu styling in `public/style.css`. The colour
themes are the `THEMES` table near the top of `render.js`: each sets the floor, grid, the ground off the
map, dark parts, outline ink, guns and walls, and may replace some `COLORS` by number; `applyTheme` puts
one in force. The Settings panel is `public/settings.js`: add a setting to `DEFAULT_SETTINGS` and a row to
`SETTING_ROWS`, then read `settings.yourKey` where it is drawn. Settings never reach the server, so they
may change how things look, never what happens.

**Movement prediction and smoothing**: `predictOwn` near the end of `render.js` moves your own tank from
your keys with the server's numbers (`Room::thinkTank`: the class's speed, sent as `sp` in each class of the
init message, its level and the movement stat; since protocol 13 also two bytes of the snapshot, `me.cover`
for the part of its speed the tank covers under Frost and `me.push` for how hard it accelerates, less for a
flag carrier) and leans back towards the server's position. If you change how tanks move in `combat.cpp`,
change it there too (and what `Room::writeSnapshot` sends for it), or the guess will be pulled back every frame.

**Bandwidth and CPU knobs**: `--snapshot-rate` sets `Room::snapEvery`, `--quiet-polygons` `Room::quietEvery`
(read in `Room::sendUpdates` and `Room::writeSnapshot`, `proto.cpp`; `QUIET_AFTER` in `room.hpp` is how
long a polygon must be left alone), and `--no-sleep` `Room::entitySleep` (`Room::asleep` in `combat.cpp`).
`--threads` is the `TickPool` in `main.cpp`.

**The server picker, What's new, the leaderboard's views**: the picker reads `public/servers.json`
(`loadServers`, `useServer` and `pingServers` in `input.js`); What's new shows the `#` and `##` headings of
the `CHANGES.md` that `main.cpp` finds beside `public/` and `net.cpp` serves as `/changes.md`, so keep this
file's entries in that shape. The leaderboard's views are `LB_VIEWS` at the top of `hud.js`, fed by the
`lb`, `lp`, `bl` and `glb` lists of the `lb` message.

## 5. How the pieces talk

- Browser → server: tiny binary messages. First byte is the type: `0` spawn + name, `1` input
  (key flags, aim offset; flag 64 is the level-up key, 128 is override; an optional second flag byte, bit 0 =
  reverse tank), `2` spend skill, `3` choose class, `4` keep-alive (`keepAlive` in `net.js`: a timer, and every snapshot that arrives, because browsers slow the timers of a hidden tab), `5` developer code or staff token, `6` control / leave a
  dominator or the Mothership, `7` self-destruct, `8` latency probe (answered with `pong`), `9` chat line (UTF-8 text; cleaned by `sanitizeChat`, rate-limited, filtered, sent on to the arena as JSON `chat`; a line starting with `$` is a command instead, `Room::staffCommand`), `10` Sandbox command (a command byte, two argument bytes and a point; 10 to 17 are the operator tools; refused outside the Sandbox unless the player is a developer; see `Room::sandboxCommand`), `11` the tab's token (exactly 16 bytes, once per connection, sent as soon as it opens; see "keep the tank" in `session.cpp`), `12` team chat (as 9, to the sender's team only). See `Room::onMessage`.
- Server → browser: JSON text for rare events (`init`, `lb`, `msg`, `chat`, `banner`, `dead`, `full`, `closed`, `nospawn`, `dev`, `pong`;
  keep the tank: `resume` (your tank waited: back into play; `grow` is its size in percent, for the size tool), `away` (what became of it, and the score kept), `taken` (another tab has your token now);
  Assault: `ground` (a door has opened: the map's ground again); `walls` (the wall tool changed the map), `kicked` (why a
  moderator removed you; the connection closes next), `role` (a staff token was accepted); a `dev` answer has
`ok`, and when the code was not looked at `foreign` (another site's page), `off` (no code on this server) or
`wait` (seconds of a lock-out or of the one-a-second pause)) and one binary
  snapshot per tick, or one in two or three with `--snapshot-rate` (one in three ticks for a client that is still on the start screen). An object the client already has is sent in short form: where it is,
  not what it is. Since protocol 11 a record can end with the object's status effects (tag bit 0x10: a byte of effects, and with Leech the tank holding the tether), sent only when they change. Since protocol 12 a polygon that sits still is tagged quiet (tag bit 0x08) and may be left out of the next few snapshots: the client keeps it, still turning, and every snapshot ends with a list of the quiet objects that are gone (a count, then the ids as differences). Since protocol 13 the snapshot's own part ends with two bytes for movement prediction, each out of 255: the part of its speed the tank covers (Frost) and how hard it accelerates (a flag carrier). The init message also carries `snap`, `quiet`, `nest`, each polygon kind's `d` (how it is drawn) and each class's `sp` (speed, for prediction). Since protocol 14 it holds every different list of guns once, in `lists`, and a class (its `guns`, and the last entry of each of its turrets) names a list by its number (`GunLists` in `proto.cpp`; `onJson` in `net.js` puts the lists back); a class drawn like a polygon has `lk`. The layout is written out above `Room::writeSnapshot` in `src/proto.cpp`. The once-a-second `lb` message also carries what each mode shows: `lead` (the bounty: x, y, id, bounty, colour, name; -1, -1 while the leader is hidden; the leaderboard's crown goes on the row with that id, because the leader is the tank that earned the most, not always the top score, and two tanks may share a name),
  `tag`, `br` (with `mirror` in a portal version: four circles), `ms`, `koth`, `siege`, `ctf`, `rush`, `assault`, `wh` (the wormholes of a portal version), `hill` (Portal King of the Hill: where the hill stands now and when it moves) and, in the Sandbox, `sand` (is this player the host; are the natural polygons on); and for the leaderboard's views `lp` (players only), `bl` (bosses and their health) and `glb` (the whole server). Each row of `lb` and `lp` is the name, score, colour, class, 1 for a bot, and the tank's id.
- Plain HTTP: `/status` (JSON for monitors and server lists) and `/changes.md` (the `#` and `##` lines of the latest `changesEntries` updates of the changelog, for What's new; `Server::changesDigest` makes it again only when the file changes), both readable by any page. `HEAD` gets the same answer as `GET` without its body. Each address has a byte allowance for plain HTTP (`httpBurstBytes`, `httpBytesPerSec`, `httpMinCost` in `net.hpp`, `Server::takeHttpBytes`), and a request head may be `maxHead` (16 KB) long. After a plain HTTP answer the connection lingers (`Conn::lingerUntil`, `lingerMs`): `Server::flush` shuts only the write side, and `handleRead` drops what the client still sends. Closing at once would reset a connection with unread input, and Windows then loses the answer. A WebSocket that is kicked or closed ends the same way, so the player reads why; the game is rid of them at once (`onClose` is called when the closing begins). An answer may take as long as `httpMaxMs` (two minutes) while the client keeps taking parts of it (`Conn::sentAt`, `httpTimeoutMs`).
- Addresses: `Server::fromProxy` decides whose `X-Forwarded-For` is believed (this machine, and `proxyNets` from `--proxy-address`, read by `net::parseNet`); `net::normalizeAddress` turns what it says into the address a player is known by (IPv4 without a port, IPv6 cut to its /64).
- Which pages may open a WebSocket: `Server::originAllowed` in `net.cpp` (the page's `Origin` against `Host`,
  `X-Forwarded-Host`, `--allow-origin` and `public/servers.json`). A page whose site matches `Host` is this
  server's own only if `Server::knownHost` trusts the name (an address in numbers, `localhost`, or a name in
  `allowedOrigins`). A page let in without being known as this server's own is marked `net::Conn::foreignPage`, and `Client::codesOk` is false for it: `Room::onMessage`
  does not look at its developer codes and staff tokens.
- The server never trusts the browser: every message is bounds-checked, movement and shooting are
  simulated server-side, and a class or skill can only be picked if the server agrees it is available.

## 6. Things that are easy to get wrong

- **Don't put game rules in `public/`.** Anything the browser decides, a cheater can change.
- **Keep `proto.cpp` and `onUpdate` in step**, and bump the protocol version when you change them. Anything you add to a snapshot record that can change
  while the object is on screen belongs either in the short form or in `sig` (the number that decides when the full form is sent again); `--selftest` fails if it is in neither. For a polygon it must also stop it being quiet, or the client keeps the old value while the polygon is left out: anything in `sig`, its position and its health already do.
- **Arenas may tick on threads of their own** (`--threads`). Code that runs inside `Room::tick` must not write anything shared between arenas: no `static` that is filled the first time it is used (fill it in its initialiser, as `foodName` and `droneArm` do), no other arena through `allRooms()`. Work across arenas goes between ticks, as `main.cpp` does with `Room::globalBoard`; messages and commands (`onMessage`) already run there.
- **Commit small and often**, so a bad change is easy to undo (`git revert`).
- **Never commit secrets** (server passwords, API keys). The repository has none today; keep it so.
- **The name.** "Polyrift" was made up for this project and has not been checked against existing
  games or trademarks. Search before you launch publicly, and rename if needed (the title lives in
  `public/index.html` and a few log lines).
