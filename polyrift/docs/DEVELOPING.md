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
   listed (there are 45, `.github/workflows/build.yml` included), then click **Commit changes**.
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
each with the program and the `public` folder ready to run. The macOS build is for Apple Silicon;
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
the `public/` you are editing. The build also copies `public/` next to the executable, but that copy
is only refreshed when you rebuild.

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
| The **Sandbox** slot (or `./polyrift --slots sandbox`) | Free levels, any class with T, and a panel that spawns polygons and bosses, sets your level and adds bots |
| `./polyrift --sim ffa 180` | Bots only, no network, at full speed: three simulated hours take a few seconds. Prints each game's result as it happens, then the summary and a table of kills and deaths by class. Any mode name works; `--seed N` gives a different run, and `--bots`, `--bot-level`, `--free-level`, `--boss-minutes` and `--mutations` apply. Run several seeds before trusting a number. |
| `http://localhost:3000/#gallery` | Draws every tank class from `defs_tanks.cpp` and `defs_bosses.cpp` on one screen |
| `./polyrift --selftest 20000` (or `make test`) | Simulates every mode with bots and a random fake player, no network. First checks the rules on small scripted arenas (shared score, kill + assist, death summary, Smasher stats, Assembler blocks, regeneration and shield numbers, the trap limit, kept and starter drones, the bounty, the bots' builds and dodging, and one check for every newer mode), then feeds the server malformed and random packets (`malformed input`), attacks a real server on a free local port with bad HTTP requests and WebSocket frames and checks its limits per address (`network`), tries every command-line option with bad values (`command line`), and checks keeping the tank through a reload, a copy of the tab and a closed tab, and the limit of tanks per address (`keep the tank`), drone repel (`drone repel`), every version of every mode in the default slots (`versions`: names, mazes kept clear and mirrored, wormholes symmetric and on open ground), wormholes up close (`wormholes`) Assault (`assault`, including that no dominator can hit another from its seat) and the status effects (`status effects`: every stacking rule, the two-effect limit, Shock's cooldown, resistances, kills by damage over time, the snapshot's status part, and a balance line). It then prints entity counts, top scores, kills, assists, polygon and boss statistics, how often each status effect landed, dominator captures, milliseconds per tick and bandwidth per player. Use it after balance changes and to catch crashes. |
| `make test-client` | Optional: runs the real `public/net.js` in Node (22 or newer) against the server in five modes and checks that it reads every snapshot exactly. Use it after any change to `writeSnapshot`, `onUpdate` or `PROTO`. GitHub runs it on Linux |
| `./polyrift --bots 0` | Empty arenas, useful when testing with a friend |
| Open several browser tabs | Each tab is a separate player (up to `--max-per-ip`, default 6) |

To hunt memory bugs on Linux or macOS, build once with the sanitizers and run the self-test (this
includes its packet fuzzing and network checks):

```
g++ -O1 -g -std=c++17 -fsanitize=address,undefined -o polyrift_check src/*.cpp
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
`.type(G_TRAP / G_DRONE / G_BLOCK / G_SWARM / G_MINION / G_DECOR)`. The second argument of `make` is the tier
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
| Drones drawn as squares, pentagons or eggs | `.dshape(4)`, `.dshape(5)`, `.dshape(6)` on a drone barrel (see the mysticals) |
| A status effect on what a barrel fires | `.fx(ST_POISON, damage a second, seconds, stack cap)`; `ST_BURN` (damage a second), `ST_ICE` (share of speed, e.g. `0.15f`), `ST_SHOCK` (share added to reload), `ST_ACID` (share of extra damage taken), `ST_LEECH` (damage a second). See the Alchemist line at the end of the playable classes in `defs_tanks.cpp`; the rules are in `src/status.cpp` |
| Elemental extras | `.fxFlag(FX_CHAIN)` a Shock jumps to one more enemy (Tesla); `FX_SPREAD` a Burn jumps when its victim dies (Wildfire); `FX_COMBO` Burn + Frost hits set off a Thermal Shock (Catalyst); `FX_AURA` a trap that poisons everything near it instead (Miasma); `.fxCd(seconds)` Shock's cooldown on a target |
| A projectile that bursts when it dies | a sub built with `addSub(...)`, then `SUBS[index].onDeath = true` (see Meteor's sparks) |
| An auto-turret that ignores the cursor, or goes for an unslowed enemy | `tu.indep = true`, `tu.unslowed = true` on the `TurretDef` (see Rime) |
| How a boss resists status effects | `t.npc = NC_BIG` (celestials, terrestrials, eternals) or `NC_ELITE` (the default for other bosses); `t.minor = true` for a small boss that dies quietly (Sentries) |
| A boss that keeps crashers round it | `t.crashers = 6` (see Blight Matriarch) |
| Its own set of stats | `smasherStats(t)`: sets `t.statCap`, `t.statMask` and `t.engine` (Reload becomes Engine Acceleration) |

`./polyrift --selftest 1500` checks that every class can be reached from Basic and prints a line
for each mistyped name in a `link(...)`.

**Developer tank**: start the server with `--dev-code` and a code of 8 characters or more (there is
no default: without the option nobody can become a developer), click the small **server owner** link under Play on the start screen, type that code into the **Developer code** box that opens, click **Unlock**, and press Play. Press **T** and click any class,
including the hidden computer-controlled ones. This is the quickest way to try a class you are
working on. The check is `case 5` in `Room::onMessage`, and the guessing protection (five wrong codes lock out
the address they came from, `DEV_TRIES` and the constants beside it) is at the top of `session.cpp`;
never put the real code of a public server in the repository.

**Boss Rush**: the waves are in `Room::rushLogic` and `Room::spawnWave` (`rush.cpp`): how many
bosses per wave, which waves get which big boss, how health grows, and the win and lose conditions.
`RUSH_WAVES` in `room.hpp` is the number of waves. Size, health, speed and reward of every boss are in the
`BOSS_KINDS` table in `room_internal.hpp` (the first `BOSS_REGULAR` entries, a number at the top of
`rush.cpp`, are the ones that visit every arena);
sanctuaries are set up in `Room::setupSanctuaries`. Every boss of a wave arrives inside one of four
corner bases, which belong to `TEAM_BOSS`: `Room::setupTeams` makes them and `spawnWave` deals the
wave round them. A base burns intruders and removes their shots (`Room::integrate`), as a team's
base does. `Room::setupProtectors` stands an Anti-Tank Machine Gun in the middle of each and stores
how far its turrets reach in `Base::reach`; the client shades that ground (`frame` in `render.js`)
and the bots keep 250 units clear of it (`Room::botThink`). To move the guns' reach, change the
turret range or `fov` of the class in `defs_bosses.cpp` (a developer who drives the class gets the same
reach); the size of a corner is the `s` in `setupTeams`, which 4 Teams shares.

**Score, kills and assists**: `Room::hurt` records who damaged a tank or polygon and how much
(`Entity::hits`, through `Room::creditHit`, which damage over time in `status.cpp` calls too, so a kill by
Poison or Burn counts like any other), `Room::damageShares` turns that into each player's part, and the payouts are in
`Room::reap` (polygons) and `Room::onTankDeath` (tanks and bosses).

**Polygons**: shapes are the `FOODS` table, sizes the `TIERS` table and mutations the `MUTATIONS`
table in `defs.cpp`. What spawns and how often is `Room::spawnFood`; growing is `Room::evolveFood`;
crashers think in `Room::crasherThink` (`ai.cpp`). The client draws them in `drawPolygon` (`render.js`).

**Bosses, protectors, closers**: their classes are the `hidden` entries in `defs_bosses.cpp`.
Their size, health and timing are in the `BOSS_KINDS` table (`room_internal.hpp`), `Room::spawnBoss`
(`rush.cpp`), `Room::setupProtectors` (`map.cpp`) and `Room::closeArena` (`room.cpp`); how they think is in `ai.cpp`. To add a boss, add a hidden class
and a line to `BOSS_KINDS` (among the first `BOSS_REGULAR` lines if it should visit every arena, and
bump that number), or name it in a wave in `Room::spawnWave`.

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
`Room::waveAimFix`). `Room::botDodge` is the sidestep, `Room::pickGoal` is where a bot goes when it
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
with a winner calls `win(text, sub, colour)`, which shows the banner and closes the arena. What the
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

**The dominator key, the Sandbox host, idle players**: the key's numbers are the `SEAT_` constants in `room.hpp` (range, cooldown, how long a driver keeps a seat a team-mate wants) and `MOTHER_LEASH`; the rules are `Room::toggleDominator` and `Room::releaseDominator` (`session.cpp`) and `Room::motherLeash` (`modes.cpp`). Who may do what in a shared Sandbox is at the top of `Room::sandboxCommand` (`sandbox.cpp`); the host is chosen in `Room::sandHost`, and `Room::sandSay` limits announcements (`SAND_SAY`). The host's two switches for everybody rest `SAND_SWITCH` seconds, and `SAND_POLYGONS` is shared out like the bosses and bots. Tag remembers who left on which team in `Room::tagRemember` and `Room::tagRecall` (`modes.cpp`, `TAG_REMEMBER`). Idle players are handled by `Room::idleLogic` and `Room::dropIdle` at the end of `session.cpp`; what counts as doing something is decided at the top of `Room::onMessage`.

**Slots**: a `Room` is created with a list of modes and calls `configure` with a random one every
time `resetArena` starts a new game. A mode that never ends on its own (`Room::openEnded`) only
re-rolls when the `--arena-minutes` timer closes it.

**The bounty, regeneration, the trap limit**: the bounty's numbers are the `BOUNTY_` constants at the
top of `src/modes.cpp`; health and shield regeneration are the `REGEN_` and `SHIELD_` constants at the
top of `src/combat.cpp`; the trap limit is `TRAP_CAP` in `defs_tanks.cpp` (any class can have one: set
`t.maxTraps`). Starter drones are `t.starter`.

**Status effects**: the numbers every class shares (the beat `FX_TICK`, the two-effect limit, Frost's,
Acid's and Leech's caps, Shock's cooldowns, Thermal Shock) are the `FX_` constants in `src/room.hpp`; each
elemental class's strengths are the `PSN`, `BRN`, `ICE_T`, `SHK`, `ACD` and `LCH` numbers at the start of the
elemental line in `defs_tanks.cpp`; how much each kind of target resists is the table above
`Room::fxResist` in `src/status.cpp`. The `status effects` group of the self-test prints a balance line
(a Viper dart against a glass cannon, one Burn, two slows) to check a change against.

**Change how things look**: `public/render.js` (`drawTank`, `drawEntity`, `frame`; colours in the
`COLORS` array at the top) and `public/hud.js` (`drawHud`), menu styling in `public/style.css`.

## 5. How the pieces talk

- Browser → server: tiny binary messages. First byte is the type: `0` spawn + name, `1` input
  (key flags, aim offset; flag 64 is the level-up key, 128 is override; an optional second flag byte, bit 0 =
  reverse tank), `2` spend skill, `3` choose class, `4` keep-alive, `5` developer code, `6` control / leave a
  dominator or the Mothership, `7` self-destruct, `8` latency probe (answered with `pong`), `9` chat line (UTF-8 text; cleaned by `sanitizeChat`, rate-limited, sent on to the arena as JSON `chat`), `10` Sandbox command (a command byte, two argument bytes and a point; refused outside the Sandbox; see `Room::sandboxCommand`), `11` the tab's token (exactly 16 bytes, once per connection, sent as soon as it opens; see "keep the tank" in `session.cpp`). See `Room::onMessage`.
- Server → browser: JSON text for rare events (`init`, `lb`, `msg`, `chat`, `banner`, `dead`, `full`, `closed`, `nospawn`, `dev`, `pong`;
  keep the tank: `resume` (your tank waited: back into play), `away` (what became of it, and the score kept), `taken` (another tab has your token now);
  Assault: `ground` (a door has opened: the map's ground again)) and one binary
  snapshot per tick (one in three ticks for a client that is still on the start screen). An object the client already has is sent in short form: where it is,
  not what it is. Since protocol 11 a record can end with the object's status effects (tag bit 0x10: a byte of effects, and with Leech the tank holding the tether), sent only when they change. The layout is written out above `Room::writeSnapshot` in `src/proto.cpp`. The once-a-second `lb` message also carries what each mode shows: `lead` (the bounty),
  `tag`, `br` (with `mirror` in a portal version: four circles), `ms`, `koth`, `siege`, `ctf`, `rush`, `assault`, `wh` (the wormholes of a portal version), `hill` (Portal King of the Hill: where the hill stands now and when it moves) and, in the Sandbox, `sand` (is this player the host; are the natural polygons on).
- The server never trusts the browser: every message is bounds-checked, movement and shooting are
  simulated server-side, and a class or skill can only be picked if the server agrees it is available.

## 6. Things that are easy to get wrong

- **Don't put game rules in `public/`.** Anything the browser decides, a cheater can change.
- **Keep `proto.cpp` and `onUpdate` in step**, and bump the protocol version when you change them. Anything you add to a snapshot record that can change
  while the object is on screen belongs either in the short form or in `sig` (the number that decides when the full form is sent again); `--selftest` fails if it is in neither.
- **Commit small and often**, so a bad change is easy to undo (`git revert`).
- **Never commit secrets** (server passwords, API keys). The repository has none today; keep it so.
- **The name.** "Polyrift" was made up for this project and has not been checked against existing
  games or trademarks. Search before you launch publicly, and rename if needed (the title lives in
  `public/index.html` and a few log lines).
