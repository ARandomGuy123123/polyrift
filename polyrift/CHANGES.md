# Fair ends, seats that keep what your tank did, and another round of fixes (still protocol 14)

This update's code was written by the developer. As with the rest of the Markdown docs, this entry
was written with AI assistance (see `workflow_and_ai_declaration.md`): the docs were checked against
the changed code and brought up to date. (Once more there was no copy of the code before it to compare with, so this
list goes by the new code, its comments, its self-test and the line numbers in the manual.) The protocol is still 14:
open tabs keep working.

## How a round is decided

- **Two tanks that destroy each other in the same tick both get the kill** (`Room::foe`): the reward, the name on the
  other's death screen and, in Tag, the change of team. The one cleared away first used to get nothing.
- **A level end is a draw** (a `DRAW` banner): Tag when its time is up and the biggest teams are level
  (`Room::modeLogic`), Mothership when both fall in the same tick, Capture the Flag when both flags are captured in the
  same tick and the score is level at the goal or in overtime (both captures count).
- **A Battle Royale whose last tanks nothing can destroy** (developers with No damage on) ends in a draw once the circle has
  closed (`Room::brLogic`).
- No bounty is shown or paid once the arena is closing or the game is decided.
- Nobody can press Play in a Boss Rush that has been lost, from the defeat until the new game.
- What a sanctuary had fired goes when it falls, as with a captured dominator.

## Seats

- **What your tank did before you took a seat goes on counting as yours** (`Room::fighter`, `Effects::handOn`,
  `Client::domHits`): shots in the air, traps, Poison and the other effects, and the damage done to a boss, in the seat and
  back in the tank.
- **A seat does not wipe who damaged your tank**: they keep their part and their assist, and closing the tab from the
  seat is no way out of the fight.
- The "Alive" time on the death screen runs on through a seat.
- A rare polygon or Assault's sanctuary destroyed from a seat goes out under the player's name, not the dominator's.
- A Necromancer that leaves a seat gets its first drones beside the tank, not at its base.

## Leaving and coming back

- A page that reloads, or a copy of the tab that takes over, in the very tick in which the tank is destroyed no longer
  loses the score it carries over.
- **Tag**: a tank that is destroyed while its player is away joins the new team for a new tab from that address as well.
- A tank that is out of health takes no class, seat or operator tool (Repair, say) any more: changing class every tick kept a closing
  arena from ever closing.
- The time for an idle player on the death screen starts when the tank is destroyed.

## Fighting

- **Kept drones and satellites take on the new class's status effect** (`Room::setDef`): a Hurricane that becomes a
  Blizzard freezes with the ones it had, too.
- Traps laid before a class change count towards the new class's trap limit; the oldest over it go at once.
- A shot that touches two targets at once puts its effect once on each of them (`Entity::fxFirst`), and a repair shot
  takes its half second off Poison and Burn once.
- Damage over time whose owner has gone: the last tank to hit the victim gets the kill, and a neutral dominator goes to
  the team that wore it down. In Siege, damage over time keeps the overtime going.
- Burn's last beat lets Wildfire's fire jump as the others do.
- A tank that rams an arena closer is no longer spared by its own body damage.
- Idle drones circle as smoothly in an arena that has been running for months as on its first day.

## Bots, walls and polygons

- **Bots in a maze Boss Rush** are no longer held in a corner of a corridor near the bosses' corners: the guns' reach is a
  circle now, not the square round it (`Base::nearGuns`).
- An Assault turret does not aim at what stands behind the closed door.
- A polygon that grows, or comes with a group, is pushed out of walls and other polygons, and a new wall
  pushes out the polygons that reach into it. One wider than the gap between two walls does not end up inside either.

## Staff commands and tools

- **`$team` moves the whole tank**: its drones, shots and traps change side with it, and its Poison and other
  effects, its tethers and the record of who hit it are gone.
- **The teleport tool takes the tank's drones along** (`Room::bringDrones`), as a wormhole does, between the parts of a
  portal map too.
- **A `#number` is digits only**: `#1abc` or a number too big to be one is nobody's. A name in quotes is always a name,
  even `"#5"` or `"me"`. A level or team number too big for `$level` or `$team` is refused instead of wrapping round.
- The Remove tool, and a bot taken off the Sandbox's list, pay nobody.

## Start-up

- A number too big for an option stops at the option's largest value, and `--mutations inf` works in a MinGW build for
  Windows as well.
- `--bind` takes a whole IPv4 address and nothing after it: `0.0.0.0:8080` is refused.
- A ban file, role file or word list saved with a byte order mark (Notepad can do that) is read from its first line on.

## Connections

- A program that shuts its sending side after its request still gets the whole answer.
- When the system has no file descriptors left, the server waits a tenth of a second instead of spinning.
- The class tables in the `init` message are made once (`classTables`), not again for every player.
- At `--snapshot-rate 10` every hit still flashes, whichever tick it fell on.

## The browser

- **A page that was let in before tries once more when it is refused** (`letIn` in `net.js`): more likely the server
  was restarting.
- Going to another arena clears the messages, chat lines, banner and armed tool of the last one.
- The Enter that confirms a name in an input method (Chinese, Japanese, Korean) is not Play, and on a Mac letting go of Cmd
  lets go of every key.
- The line at the top of the class picker and of the boss list fits a narrow screen beside **Close**, and a long banner wraps.
- A HUD size in the browser's storage that is damaged is put back to Normal.

## Tests

- Three new groups in `--selftest`: `endings` (overtime, draws, a contested hill, the closing circle), `fair ends`, and
  `plain rules` (rules that had always held but were never checked on their own, such as winning Domination and a dropped flag's
  way home). New checks for the rest that the server does are in the groups that were there: `new rules`, `status effects`,
  `staff and content`, `hardening`, `keep the tank`, `network` and `command line`.
- When these docs were updated, the build had no warnings with `-Wall -Wextra`, `--selftest 1500` passed, also under
  AddressSanitizer and UBSan, and `make test-client` passed. In headless Chrome the start screen, Settings, the class tree and ten
  modes opened without a page error; the changes under "The browser" were read in the code, not tried one by one. The Windows build was
  not run.
- Bots won 13 of 18 games of Boss Rush in the same six runs of `--sim rush 120` (the last two entries: 16 of 18).

## Docs

- `README.md`: draws, what `$team` moves, `#number` and names in quotes, `--bind`, files with a byte order mark, what is written
  to the staff log, whom staff may kick and ban, and the new Boss Rush figures.
- `docs/PLAYING.md`: draws, `assault` and the `maze` and `portal` names for `--slots`, a developer's **Classes** button, and
  the page's second try after a refusal.
- `docs/HOSTING.md`: seats, `#number` and quoted names in the abuse table, and new CPU and bandwidth figures.
- `docs/DEVELOPING.md`: the new self-test groups, `Room::fighter`, `Room::foe` and `Room::bringDrones`.
- `docs/CHANGES_ARCHIVE.md`: its note at the top said that "The big files split" is the first entry here.
- `workflow_and_ai_declaration.md`, its Word copy and `Polyrift User Manual.docx`: this update. The manual's worked
  examples were built again on this code.

# Captured dominators, a ban file you can edit, and another round of fixes (still protocol 14)

This update's code was written by the developer. As with the rest of the Markdown docs, this entry
was written with AI assistance (see `workflow_and_ai_declaration.md`): the docs were checked against
the changed code and brought up to date. (Again there was no copy of the code before it to compare with, so this
list goes by the new code, its comments, its self-test and the line numbers in the manual.) The protocol is still 14:
open tabs keep working.

## Dominators and captures

- **What a dominator had fired goes with its old side** (`Room::onTankDeath`, `Room::assaultCapture`): its traps,
  blocks and shots are removed when it is captured or falls back to neutral, in Domination and in Assault. A
  Trapper's old traps would go on hurting the team that had just won it.
- **Nothing is captured once the arena is closing** (`Room::siegeCapture`, `assaultCapture`): a Siege gate or an
  Assault dominator that is shot down then is simply repaired.

## Battle Royale

- **A tank that is there alone waits for a second one** (`brWaiting_`, `Room::brLogic`), and then both get the last
  ten seconds and the notice. The notice also comes ten seconds before a battle that only bots begin.

## The Sandbox and walls

- **What the panel set stays in the Sandbox** (`Room::resetArena`): in a slot that goes on to another mode, the added
  bots and the bots' skill are left behind. (The default slots keep the Sandbox to itself.)
- A polygon spawned on a wall is pushed out of it.
- **A tank wider than a maze's corridors never ends up inside a wall** (the end of `Room::resolveWalls`): the size tool
  goes up to 300%, and the walls on both sides used to push such a tank to and fro.

## Leaving, and what destroyed a tank

- **A tank shot down by somebody who has just left is not said to be a crasher's**, and a waiting tank that was shot down
  is not said to have waited its minute out.
- **A tank that was kicked, or had just self-destructed, is not handed on to another tab** with the same token
  (`Room::takeOver`, `Room::onMessage`).
- `$team` in Tag counts the new team as one that is in the game.

## Staff, bans and start-up

- **The ban file is yours to edit** (`saveBans`, `banLine`): your comments, blank lines and the addresses you add while
  the server runs stay when it saves a ban or lifts one. The new text goes to `bans.txt.new` first and then
  takes the file's place, so a full disk costs none of the bans kept before. An address you add counts from the
  next start.
- **A file that cannot be read stops the server from starting**: the ban file, the role file and the word list. An
  unreadable ban file would have let everybody back in without a word. (A ban file that is not there yet is fine.)
- **An empty `--join-token` stops the server from starting** as well, so an unset variable in a start script does not open a
  private server to everyone.
- **A developer can sign in as staff in the same tab.** A wrong token there counts like any other.
- A developer's tank that waits for them is left out of the whole-server leaderboard, like the developer.

## Connections

- **A slow phone gets its files** (`httpTimeoutMs`, `httpMaxMs`, `Conn::sentAt`). A request must still arrive within ten
  seconds, but its answer may take up to two minutes, as long as the client takes some of it every ten.
- **A tab in the background keeps its connection** (`keepAlive` in `net.js`): browsers slow the timers of a hidden tab, so
  every snapshot that arrives now prompts the sign of life too.
- **A kicked player always reads why** (`Server::flush`, `Server::kick`): keys still on their way no longer reset the
  connection before the message is read. The game itself is rid of them at once.
- A page on `https://` says so when the server picked has an `http://` address, which no browser lets it play on.
- Spaces and tabs round a request header's value are left out.

## On a phone

- On a narrow or low screen, messages and the lines above the minimap keep clear of the skill panel.

## Build

- Visual C++ reads the sources as UTF-8 (`/utf-8` in `CMakeLists.txt`): without it the word filter's accented letters
  are misread on Windows.
- CMake copies `public/` beside the program at every build, also when only `public/` has changed.

## Tests

- New checks for everything above that the server does, in the groups that were there: `new rules`, `leaderboard and
  movement`, `keep the tank`, `staff and content` and `network`. A run keeps its files in a temporary folder
  of its own, so two self-tests can run at once.
- When these docs were updated, the build had no warnings with `-Wall -Wextra`, `--selftest 1500` passed, also under
  AddressSanitizer and UBSan, and `make test-client` passed. The phone layout and the sign of life of a tab
  whose timers are stopped were checked in headless Chrome. The Windows build was not run.
- Bots do in Boss Rush exactly as the last entry says: 16 of 18 games won in the same six runs of `--sim rush 120`.

## Docs

- `README.md`: captured dominators, the wait and the notice in Battle Royale, the ban file, files that cannot be read, the
  empty join token, and staff and developer in one tab.
- `docs/PLAYING.md`: the same for players, and two more messages under "If something goes wrong".
- `docs/HOSTING.md`: the ban file (and why Docker needs a folder for it), slow downloads, kicks and the dominator key in
  the abuse table.
- `docs/DEVELOPING.md`: `saveBans`, `/utf-8`, what CMake copies, `brWaiting_`, `keepAlive` and how a connection ends.
- `workflow_and_ai_declaration.md`, its Word copy and `Polyrift User Manual.docx`: this update.
- Two older rules had never been written down and now are: the dominator key is refused while a tank is poisoned,
  burning or leeched, and kills made from a seat are the driver's.

# Sandbox tools on a phone, evenly spread satellites, and a round of fixes (still protocol 14)

This update's code was written by the developer. As with the rest of the Markdown docs, this entry
was written with AI assistance (see `workflow_and_ai_declaration.md`): the docs were checked against
the changed code and brought up to date. (There was no copy of the code before it to compare with, so this list
goes by the new code, its comments, its self-test and the line numbers in the manual.) The protocol is still 14:
open tabs keep working.

## Satellites

- **Always spread evenly round their circle** (`orbitPlaces`, `Room::orbitPlace` and `Room::orbitDeal` in
  `combat.cpp`): when they are launched while the tank turns, when lost ones are replaced, and after an
  upgrade. A new satellite takes the first free place, counted from the ones already out there, and the ones a
  tank keeps when it changes class are dealt out over the new class's circles (`Room::setDef`).
- **Each circle has places of its own**: Tempest's fourteen are shared out between its two circles, and one
  circle being full does not keep the other from filling up.

## On a phone

- **The class picker opens without a keyboard**: a **Classes** button under **More**, in the Sandbox and for a
  developer, and a **Close** button on the picker. Hints name the key the picker is on now, or the button.
- **Teleport, Remove and Wall work with a tap on the map** (`useTool` in `net.js`), and a **Cancel** button
  takes the place of Esc.
- **The second-action button says what it does** (`steers` in `hud.js`): **Draw in** for satellites, **Repel**
  for drones and minions, and no button for a class that has no second action. The hints on a computer say
  the same.
- **Less lies on top of something else**: messages keep clear of the upgrade boxes as well as the
  leaderboard, the skill panel stands above the buttons on a phone held upright, and on a low window the
  leaderboard and the rows of the Sandbox panel make room for each other.

## The Sandbox

- **An empty Sandbox goes back to how it started** (`Room::sandLeft`, `SAND_EMPTY`): 30 seconds after the last
  player has gone, walls, bosses, bots and a cleared map are undone and the bots' skill is what the server
  set. A tank that waits for its player counts as playing. Until it is done the arena keeps ticking with
  nobody connected (`Room::awake`).
- **A vanished tank stays hidden when something hits it.**
- After a reload the size tool goes on from the size the tank has (`grow` in the `resume` message).

## The word filter

- **A letter held down counts once** (`startsWord`, `moderation.cpp`), from three in a row on: "fuuuck" is
  starred, "shiitake" is not.
- **Ordinary words that start like a swear word are left alone** (`FINE_WORDS`): "pussycat", "retardant",
  "shitake" and nine more, unless the server's own `--word-filter` list has them.
- Six usual compounds are on the built-in list (21 words now; it was 15). The browser's own filter ("Hide swear words in
  chat" in Settings) follows the same rules.
- A line with a starred word counts as said already, like any other: it cannot be repeated within ten seconds.

## Staff commands, bans and tokens

- **`$close` with anything but a whole number closes nothing** (`$close soon`, `$close -5`, `$close 5 minutes`): the
  answer says how to write it.
- **IPv6 addresses typed by hand work in any spelling** (`typedAddress`), in the ban file and after `$unban`: they
  stand for the /64 network that visitors are known by, and `::ffff:1.2.3.4` is `1.2.3.4`.
- **A staff token in the role file may have a `#` in it**: a comment starts at the beginning of a line or after
  a space.
- `$broadcast` sends the whole line in any alphabet.
- The server warns when the ban file could not be written in full (a full disk), and a chat report that could not
  be is reported as not saved.

## Seats and bots

- **A driver's keys do not stay down on the seat**, neither when they let go of it nor when their connection
  goes. Override left on would have kept a sanctuary's turrets from healing and a Mothership's drones from
  guarding it (`Room::releaseDominator`, `Room::removeClient`).
- **Bots no longer get stuck behind Assault's dominators** (`Room::botThink`). A wall stands right behind most of
  them, and bots used to push into the pocket between the two for minutes. Now they go round the open side.

## Leaderboard

- **The crown is on the right row when two tanks share a name**: every row of `lb` and `lp` now ends with the
  tank's id, and `leaderRow` in `hud.js` goes by that.

## Connections

- **A site called `127.something` is not this machine** (`loopback`, `net.cpp`): only a whole address that starts
  with 127, `localhost` and `[::1]` are.
  A page of such a site is a stranger's.
- **`HEAD` is answered** like `GET`, without the body: some uptime checkers ask `/status` that way.

## The start screen

- After a kick or a refused connection, **Play** connects again.
- A private server's own page asks for its join token as soon as it opens, when it is in a list with a picker
  and marked `private` there. The `id` of a server in `servers.json` may be a number.
- Picking another arena puts the invite link away, because it was the link of the one before.
- Pressing Play while Controls waits for a key no longer binds the first key of the game.

## Tests

- New checks: a driver's keys on a seat (`new rules`), bots beside every dominator of both Assault maps (`assault`,
  384 tries), the filter's new rules, role and ban files, `$close` and `$broadcast`, evenly spread satellites and
  the empty Sandbox (`staff and content`), a vanished tank that is hit (`exploits`), `HEAD`, sites called 127.something
  and a WebSocket that reads nothing (`network`). A developer in the Sandbox becomes every class, one after
  the other.
- When these docs were updated, the build had no warnings with `-Wall -Wextra`, `--selftest 1500` passed,
  also under AddressSanitizer and UBSan,
  and `make test-client` passed (`tests/net_sync.js` is unchanged). The phone buttons were looked at in headless
  Chrome's phone emulation.
- **Bots do better in Boss Rush than the last entry says**: in `--sim rush 120` over six seeds a team of twelve
  won 16 of 18 games (in 26 to 43 minutes, 35 on average) and lost the other two in wave 16. The first game of
  each seed of `--sim endless 120` lasted 34 to 42 waves. The Whirlwind line's level-45 classes still lose most of their
  fights: 6 to 10 kills for 45 to 64 deaths in `--sim ffa 120` over three seeds.

## Docs

- `README.md`: the Sandbox, satellites, bots in Assault, the crown, the phone buttons, bans, `$close`, `$team`, the
  word filter, the role file, `HEAD`, a private server's own page, which arenas are frozen, and new bot results
  in "Known limits".
- `docs/PLAYING.md`: the phone buttons, satellites, the Sandbox and coming back after a kick.
- `docs/HOSTING.md`: the abuse table (slow connections, whose 512 KB limit had not been written down, sites called
  127.something, the empty Sandbox, bans, the word filter), `HEAD` for monitors, and new bandwidth figures.
- `docs/DEVELOPING.md`: how satellites are spread, the filter's lists and their copy in the browser, `typedAddress`,
  `useTool`, the empty Sandbox, the leaderboard rows and `resume` messages, and the new checks.
- `workflow_and_ai_declaration.md`, its Word copy and `Polyrift User Manual.docx`: this update.

# Polygon Kings, a different Boss Rush every game, and fairer rules (protocol 14)

This update's code was written by the developer. As with the rest of the Markdown docs, this entry
was written with AI assistance (see `workflow_and_ai_declaration.md`): the docs were checked against
the changed code and brought up to date. The protocol is now 14: tabs left open from before reload by
themselves.

## The Polygon Kings

- **65 new bosses: a king for every polygon, in five tiers** (`king` at the end of `defs_bosses.cpp`, the
  last rows of `BOSS_KINDS`): "Egg King 1" to "Present King 5". A king looks like its polygon
  (`TankDef::look`, drawn by `drawLook`) and keeps the same three weapons in every tier: one on its faces,
  one round its corners, one as its crown. Tier 1 has the faces and the crown, tier 2 adds three turrets,
  tier 3 the whole outer ring, tier 4 an inner ring of three, tier 5 an inner ring of five and the crown
  back in the middle; each tier's shots do 10% more damage and last 10% longer, fly 4% faster and come 4%
  sooner than tier 1's, for every tier above it. Tier 1 is an elite's equal (3,400 to 4,800 health), tier 3
  a terrestrial's, tier 4 a celestial's, and tier 5 (24,500 to 34,600 health, 147,000 to 176,000 reward)
  stands between the celestials and the eternals.
- They come in Boss Rush and Endless and can be summoned in the Sandbox; they do not visit the other arenas.
  There are now 179 computer-controlled classes (175 playable ones, as before).

## The Legionary Crasher

- **Rebuilt as every crasher in one body**, as big as before (size 110, 30,000 health): Destroyer cannons,
  Gunner streams, traps, swarms and minions on its faces, and layers of turrets with the weapons of the
  elites, the Delta elites, the Legions and the Sentinels on top. It spins faster (0.03 radians a tick, it
  was 0.012), keeps six small crashers round it and up to twelve minions (nine before), closes right in
  instead of keeping its distance (`TankDef::charge`), and does more damage when it touches (16, it was 10).
  Its reward is 180,000 (it was 150,000).

## Boss Rush

- **Different bosses every game** (`Room::rushWave`). A special boss comes at a random wave in each of
  eight stretches (5-6, 7-9, 10-11, 12-13, 14-15, 16-17, 18-19, and always 20). Its kind is rolled first
  (terrestrial from wave 5, celestial from 7, the Legionary Crasher and the rogue celestials from 12, an
  eternal from 18), then the boss, never one that has already been in this game. From wave 12 to 19 a second
  one comes with it 35% of the time. Wave 20 is one of the four eternals (Kronos, Amun, Odin, Ragnarok) at
  full strength; before that an eternal arrives with 55% of its health, a terrestrial with 85% and the
  Legionary Crasher with 70%.
- **The lesser bosses of a wave are never two alike**, and the Polygon Kings are among them: tier 1 in waves
  1 to 8, tier 2 in 4 to 12, tier 3 in 8 to 16, tier 4 in 12 to 20, tier 5 in 16 to 20.
- **A wave is made for the whole team** (`Room::teamMembers`), players and bots waiting to respawn included,
  not for the tanks that happen to be alive when it starts.
- **Parked tabs do not count** (`Room::helping`, `HELP_WINDOW`): in both Boss Rushes a player takes a bot's
  place, and makes the waves stronger, only while they have hit or healed something in the last 60 seconds.
- **With every sanctuary down nothing else is decided**: until one is won back no wave is cleared and none
  begins, even if its last boss falls in the meantime. Before, clearing wave 20 just then won the game.
- **Only the players can knock down a fallen sanctuary**: status effects from anything else no longer land
  on it (`Room::applyFx`).
- Bosses of a wave no longer arrive on top of each other (`Room::waveBoss`), and in a maze they go straight
  over the walls to the nearest sanctuary, with or without somebody to shoot at (`Room::marchStep`).

## Endless Boss Rush

- **Waves 1 to 20 keep their big bosses on fixed waves** (`Room::endlessWave`): a celestial on 5, 10 and 15,
  terrestrials on 8 and 14, the Legionary Crasher on 12, a rogue celestial on 17, Kronos, Amun or Odin on 19
  and Ragnarok on 20. The lesser bosses are drawn by lot, with one king for every polygon in the draw.
- **From wave 21 anything goes** (`Room::randomWave`). Every boss of a wave is one roll over all 167 rows
  of `BOSS_KINDS`, each as likely as the next, so the same one can come twice. Wave 21 has two bosses (three
  with a team of ten, four with twenty) at about a fifth of their full health; one more comes every seven
  waves, eight at most, and their health doubles every twenty. Before, the same twenty waves came round
  again with twice the health.

## Bosses in general

- **A boss pays for the health it has**: its reward goes up with its health without the old limit of 1.5
  times (never below 0.3 times), so the giants of late Endless waves are worth their trouble.
- **Two of a kind at once have two names**: "Paladin" and "Paladin #2".
- **The tips of a triangle boss can be hit** (`triangleReach`, `combat.cpp`): everything is hit as a circle,
  and shots flew through the corners of the triangle-shaped bosses. Shots, drones and traps now hit them.

## The Sandbox

- **Every boss at a glance.** A click on the boss's name in the panel (it has a ▾ now) opens a list of all
  167 bosses, drawn as they look; a click chooses one, a click beside them or Esc closes it (`drawBossList`
  in `hud.js`).
- **The tools are not for use on each other** (`Room::keptApart`). While a player has damage switched off,
  has vanished or is bigger than normal, that tank and everything it fires pass through other players'
  tanks and theirs, both ways, status effects included. Polygons, bots and bosses are hit as before. The
  game says so when the tool is switched on.

## Staff commands

- **Names with spaces** (`Room::splitWho`): `$kick John Smith being rude` finds John Smith and passes on
  "being rude". When it could mean two players (John, or John Smith) nothing is done and the answer gives
  their numbers; a `#number` or a name in quotes (`$kick "John Smith" being rude`) leaves no doubt.
- **A kicked or banned player loses the tank**, and nothing waits for them (`Client::removed`,
  `Room::forgetHeld`). Before, the tank waited a minute and the score five.
- **`$close SECONDS` lets the game go on until then** (`staffCloseAt_`). Before, the modes took the game for
  decided the moment the command was given, so no wave came and nobody could win.
- **A tank that `$team` moves drops the flag it carries** (Capture the Flag).

## Chat and names

- **All the tabs of one address share an allowance** (`CHAT_SHARE`): six lines in a row, then one every two
  seconds, on top of each player's own three in a row. Whoever has said nothing for 15 seconds can still say
  a line (`CHAT_OWN_TICKS`), so one person's tabs cannot silence somebody else at the same address.
- **The word filter sees through disguises** (`unmask`, `moderation.cpp`): signs between the letters, letters
  spaced out one by one, accents, full-width and "mathematical" letters, and Cyrillic and Greek letters that
  look like Latin ones. "push it", "who're" and "Mishit" stay as they are.
- **No more blank names** (`textHidden`, `textBlank`, `textModifier` in `util.hpp`): Hangul fillers, the
  empty Braille cell and the other spaces and invisible characters no longer make a name nobody can see.
  Emoji, Korean and accents stay as they are.

## Walls, bots and idle players

- **A wall never pushes a tank off the map** (`Room::resolveWalls`, `Room::nearestOpen`). A tank with walls
  built all round it, or on top of it, is put on the nearest open ground.
- **A bot gives up on a polygon it cannot reach**: after ten seconds without getting anywhere it leaves
  polygons alone for six and goes somewhere else (`FARM_PATIENCE`, `FARM_REST` in `ai.cpp`).
- **On the death screen only Play counts as doing something** (`Room::onMessage`): a page that went on
  sending other messages could hold its place on the team for ever.

## Protocol 14, client

- **The `init` message names its guns by number** (`GunLists`, `proto.cpp`). The classes repeat each
  other's guns a lot, so every different list of guns is sent once (`lists`) and the classes, and their
  turrets, refer to it. With 65 more classes the message is about 97 KB, where it was 112 KB. A class
  drawn like a polygon carries `lk`. The snapshot has not changed.

## Tests

- Two new parts of the `new rules` group. `testBossWaves`: a king for every polygon and tier, each stronger
  than the last; twelve games of Boss Rush in which nothing comes before its time, no special boss comes twice
  and no two games are alike; the rescue rule; bosses that march straight in a maze; waves made for the whole
  team; the tips of triangle bosses; 140 waves of Endless. `testHouseRules`: `$close`, names with spaces,
  kicked and banned tanks, shared chat, parked tabs, the Sandbox's tools between players, blank names and
  disguised words, `$team` with a flag, and walls.
- When these docs were updated, the build had no warnings with `-Wall -Wextra`, `--selftest 1500` passed,
  also under AddressSanitizer and UBSan, and `make test-client` passed (`tests/net_sync.js` is unchanged).
- **Boss Rush is harder for bots now.** In `--sim rush 120` over six seeds, a team of twelve bots won 10 of
  18 games (in 28 to 49 minutes, 37 on average) and lost the others in waves 16 to 19; the version before won
  all 8 of its games in the same runs over three seeds. In
  `--sim endless 120` the first game of each seed lasted 33 to 48 waves, about as long as before.

## Docs

- `README.md`: Boss Rush and Endless, the Polygon Kings and the Legionary Crasher, who counts as one of the
  team, the Sandbox's boss list and tools, chat's shared allowance, staff commands, the word filter, blank
  names, idle players, and the bots' results in "Known limits".
- `docs/PLAYING.md`: the same for players, and three more messages under "If something goes wrong".
- `docs/HOSTING.md`: the abuse table (chat flood, parked tabs, kicks and bans, the word filter, names, the
  operator tools) and new bandwidth figures.
- `docs/DEVELOPING.md`: how the waves are put together, the kings (a new polygon now
  needs one, or the server crashes), `charge` and
  `look`, `splitWho` and the other new pieces of moderation, protocol 14.
- `workflow_and_ai_declaration.md`, its Word copy and `Polyrift User Manual.docx`: this update.

# Free score, hidden leaders and more network fixes (still protocol 13)

This update's code was written by the developer. As with the rest of the Markdown docs, this entry
was written with AI assistance (see `workflow_and_ai_declaration.md`): the docs were checked against
the changed code and brought up to date. The protocol is still 13: open tabs keep working.

## Free score

- **Score that cost nothing is kept apart** (`TankData::freeScore`, `Room::earnedScore` in `room.hpp`,
  `Room::addFreeScore` in `spawning.cpp`). Free score is what the level-up key gives (players and bots
  alike), the part of a start raised to `--start-level`, a developer's level 45, and a level set in the
  Sandbox or with `$level`. Everything else a tank has is earned.
- **Destroying a tank pays from its earned score only**: half of it (of at most 24,000, so 12,000 at
  most), and never less than 20, shared by damage as before (`Room::onTankDeath`). Before, half the whole
  score was paid, so a second tab that held the level-up key and was shot down was worth 12,000 a time.
  Bots use the level-up key too: a bot that has only levelled for free now pays the 20, plus half of what
  it earned from polygons and kills.
- **What a tank carries over keeps its share of free score.** The score a tank takes into its next life
  (a third, at most level 30's), the score of a tank that waits for its tab, and the tank a player gets
  back after leaving a dominator's or Mothership's seat keep the same part free (`Room::keptFree`,
  `Client::keepFree`, `Client::domFree`), so free levels cannot be turned into earned score by dying.

## The leader and hidden tanks

- **The leader is the tank that earned the most** (`Room::bountyLogic`, `modes.cpp`): the bounty goes to
  the living tank with the highest earned score, 10,000 or more, and is a quarter of that earned score
  (2,500 to 15,000). Free levels make nobody the leader. The leader is no longer always the top of the
  leaderboard, so the `lead` list in `lb` now ends with its name, and the crown on the leaderboard is
  put on the row of that name (`leaderRow` in `hud.js`).
- **A hidden leader is not given away.** While the leader is vanished (the operator tool) or an
  invisible class has faded to less than half (`LEAD_SHOW_ALPHA`), the `lead` list gives -1, -1 for its
  place: no star on the minimap and no arrow at the edge of the screen, though the bounty line still
  names it and the bounty is still paid. It is marked again as soon as it shows itself.
- **A victim's camera does not follow a hidden killer.** After a death the camera follows the tank that
  did it, and the centre of the view travels in every snapshot, so following an invisible or vanished
  killer gave its place away. The camera now stops where it is while that tank is hidden from the
  viewer (`Room::sendUpdates`, `proto.cpp`); on the start screen the camera skips hidden tanks too.

## Staff commands

- **A name two players share is no target.** `$kick Bob` (and every other command that takes `who`)
  with two players called Bob, in any mix of capitals, acts on nobody and answers with their numbers
  ("2 players are called Bob (#4, #9): use their number from $players"); `$kick #9` then acts on the one
  meant (`Room::findClient`, `moderation.cpp`). Before, the first to join was picked, so a troll could
  take a player's name and hide behind them.

## Which pages count as the server's own

- **A site name is not enough** (`Server::knownHost`, `net.cpp`). A page is now taken for one of the
  server's own, whose developer codes and staff tokens are looked at, only when the site it came from
  is an address written as numbers, `localhost`, a site given with `--allow-origin`, or a server in
  `public/servers.json`. Any other name could be a stranger's: with DNS rebinding a site points its own
  name at this server, and the browser then sends that name as both `Host` and `Origin`. Such a page may
  still play, but its codes are not looked at, and the server says once in its output
  `[origin] a page of yourgame.example is not known to be this server's own ... start it with
  --allow-origin yourgame.example`.
- **What this means for a server behind a domain:** start it with `--allow-origin https://yourgame.example`
  (or list that address in `public/servers.json`), or the developer code and staff tokens typed on your
  own site are refused, even when the proxy passes the `Host` header on. Players are not affected.

## Addresses behind a proxy

- **`--trust-proxy` believes only this machine** (127.x) now, not every private network
  (`Server::fromProxy`). In a container every player can arrive from the bridge's private address, and
  then anyone could have claimed any address with `X-Forwarded-For`.
- **`--proxy-address ADDR`** (new; may be given more than once; implies `--trust-proxy`) names the
  address or network your proxy connects from when it is not this machine, such as `10.0.0.5` or
  `172.17.0.0/16` (`net::parseNet`). The server refuses to start with anything else. Anyone who connects
  from such an address can claim any address, so name only your own proxy. At start-up the server says
  which connections it reads `X-Forwarded-For` from.
- **IPv6 players are known by their /64** (`net::normalizeAddress`). An address a proxy reports is
  tidied up before bans, limits, the code guard and Tag use it: an IPv4 address loses its port,
  `::ffff:1.2.3.4` becomes `1.2.3.4`, and an IPv6 address is cut to its network,
  `2001:db8:aa:bb::/64`, because one subscriber is usually given a whole /64 and could otherwise take a
  new address for every ban. Anything else is cut to 64 printable characters. (The server itself listens
  on IPv4 only, so IPv6 addresses only come through a proxy.)
- `X-Forwarded-For` is now read for every request from the proxy, not only for WebSockets, so the
  allowance for plain HTTP below is per player behind a proxy too.

## Plain HTTP

- **Request heads are cut at 16 KB** (`Server::maxHead`). A longer one is answered 431 and the
  connection closed. Heads used to be read up to 1 MB, and the whole buffer was searched again for its
  end each time a few more bytes arrived, so one address dripping bytes into a few such heads could lag
  every arena. Now only the new bytes are searched.
- **A byte allowance per address** for files, `/status` and `/changes.md` (`Server::takeHttpBytes`):
  4 MB at once, refilled at 512 KB a second, each answer costing its size and at least 2 KB. An answer
  that does not fit is replaced by 429 (with `Retry-After: 2`). A whole page load is about 300 KB, so
  players never notice; one address asking for the biggest file over and over can no longer fill the
  server's upload. Off with `--max-per-ip 0`, like the other limits per address. Behind a proxy it needs
  `--trust-proxy`, or every visitor shares the proxy's allowance.
- **A lingering close after every plain HTTP answer** (`Server::flush`, `Conn::lingerUntil`, `lingerMs`
  in `net.hpp`). Closing a socket that still has unread input resets the connection, and Windows then
  throws away the answer the client has not read yet: the 431 for a head past 16 KB never arrived, and
  the Windows build failed its self-test. Now the server shuts only its own side once the answer is
  out (the client reads that as the end), reads and drops what the client still sends, and closes the
  socket when the client does, after 1 s, or after 4 MB. A lingering socket is the first to make way when
  every slot is taken, and does not count against its address. (Written with AI assistance after the
  Windows build failed.)

## What's new

- **`/changes.md` is only the headings now** (`Server::changesDigest`): the `#` and `##` lines of the
  latest eight updates of `CHANGES.md`, which is all What's new shows (a few KB instead of over 100 KB).
  It is made once and made again only when the file's size or time changes, so a request reads nothing
  from the disk.

## Tests

- `hardening` (new group): free tanks shot down pay the least, an earned score is paid as before, free
  score carried over stays free, a developer's and a set level are free, the bounty by earned score, no
  place for an invisible or vanished leader, a victim's camera does not follow a hidden tank, and a name
  two players share is no target.
- `network`: request heads past 16 KB (whole, endless and a byte at a time), `--proxy-address` and the
  addresses `--trust-proxy` believes, IPv6 players by their /64, names the server does not know (DNS
  rebinding), `/changes.md` as the latest headings only, and plain HTTP per address.
- When these docs were updated, the build had no warnings with `-Wall -Wextra`, `--selftest 1500` passed,
  also under AddressSanitizer and UBSan, and `make test-client` passed (`tests/net_sync.js` is unchanged).
  After the lingering close, the Linux checks passed again and the Windows build (MinGW) compiled with no
  warnings; the self-test on Windows itself is left to CI.

## Docs

- `README.md`: `--proxy-address` and the narrower `--trust-proxy` in the options; codes only from pages
  the server knows as its own, and `--allow-origin` for a server behind a domain; free score in the
  kill reward and the bounty; a hidden leader; a name two players share; IPv6 addresses by their /64;
  `/changes.md` as headings.
- `docs/HOSTING.md`: `--allow-origin` with your domain beside the Caddy and nginx examples;
  `--trust-proxy` and `--proxy-address`, Docker included; the abuse table (heads, the byte allowance,
  pages known as the server's own, IPv6, free score).
- `docs/DEVELOPING.md`: free score and the bounty, the `lead` list's name, the `hardening` group and the
  new network checks, the HTTP limits in `net.hpp`.
- `docs/PLAYING.md`: the bounty by earned score, and why codes may be refused on a server's own domain.
- `workflow_and_ai_declaration.md`, its Word copy and `Polyrift User Manual.docx`: this update.

# Security and network fixes (protocol 13)

This update's code was written by the developer. As with the rest of the Markdown docs, this entry
was written with AI assistance (see `workflow_and_ai_declaration.md`): the docs were checked against
the changed code and brought up to date.

## Which pages may connect

- **Pages of other sites are refused** (`Server::originAllowed`, `net.cpp`). A browser names the page
  that opens a WebSocket in its `Origin` header. A page is let in when that site is the one the browser
  asked for (the `Host` header, or the first site in `X-Forwarded-Host` from a proxy in front), a site in
  the new **`--allow-origin SITE`** (may be given more than once; `*` lets every site in), a server listed
  in `public/servers.json` (its page plays here when this server is picked in its list), or a page on this
  machine talking to this machine. A program that sends no `Origin` at all is let in, as before. Without
  this check any web site could have its visitors' browsers join the game in the background, counted
  against those visitors' own addresses. A refused page gets 403, and so does a `null` origin (a file or
  a sandboxed page) unless `--allow-origin "*"` is given.
- **A proxy that hides the site.** Behind a proxy that passes its own address on as `Host` (nginx does
  unless told otherwise), the server cannot tell its own pages from other sites'. Until `--allow-origin`
  is given it then lets such pages in, and says so once in its output (`[origin] let in a page from ...`).
  Once `--allow-origin` is given, only the sites named (and the pages it can recognise as its own) get in.
- **Codes only from the server's own page.** A page let in without being known to be one of this
  server's own (`net::Conn::foreignPage`, `Client::codesOk`) may play, but the developer codes and staff
  tokens it sends are neither tried nor counted as wrong: the start screen says "Codes are only accepted
  on this server's own page". Otherwise any page the owner visited could send five wrong codes from the
  owner's address and lock the owner out.

## Addresses and limits

- **`--trust-proxy` believes only a proxy's address.** `X-Forwarded-For` is now read only from a
  connection that comes from this machine or a private network (127.x, 10.x, 172.16-31.x, 192.168.x,
  100.64-127.x: `net::proxyAddress`), and its right-most entry is used (the one your own proxy added).
  Anyone else is known by the address they connect from, whatever the header says. (Since narrowed to
  this machine and `--proxy-address`: see the update above.)
- **Sockets per address with `--trust-proxy`.** The limit of sockets of any kind (four times
  `--max-per-ip` plus eight) now goes off only for the proxy's own address, not for everyone
  (`Server::socketsPerIp`). A connection from anywhere else is held to it as usual.
- **Wrong join tokens are limited.** A private server (`--join-token`) used to let one address try
  thousands of tokens a second. Now ten wrong tokens from one address within ten minutes shut it out for
  ten minutes: every WebSocket it opens is answered 429, the right token included
  (`Server::joinLocked`, `Server::joinFailed`; `joinTries`, `joinWindowMs`, `joinLockMs` in `net.hpp`).
  The right token does not wipe the count, so others behind the same address cannot guess on the
  strength of one player who gets in. The token is compared without stopping at the first difference,
  and **`--join-token` must now be 12 to 64** letters, digits, `-` or `_` (it was 4): it travels in the
  page's address, and a short one can be guessed.

## WebSocket messages in pieces

- A message the client sends in pieces (a first frame without FIN, then continuation frames) is now
  joined and handed on as one message; ping and close frames between the pieces are answered as usual.
  The pieces together are held to the same 64 KB as one frame. A continuation with nothing to continue
  is ignored, and a new message that starts before the last one was finished replaces it. (Before, the
  first piece was taken as the whole message and the rest dropped. Browsers never split messages this
  small, so play is not affected.)

## Moderation

- **A ban is never shortened** and a permanent ban never turns into a temporary one (`mod::ban`).
  Whether there was a ban already used to be judged by its name, so a permanent ban read from the ban
  file without a name was taken for a new one: a temporary `$ban` replaced it, and the next save left it
  out of the file.
- **`$ban who [minutes]` needs a whole number** from 1 (anything else used to count as 0, a ban of one
  minute); the server answers with an example instead. No time means an hour, as before, and the
  longest ban is a year (525,600 minutes).
- **A ban that would shut out staff is refused.** A ban is by address, so `$ban` and `$permban` are
  refused when another player on the target's address, in any arena, is staff of the banner's rank or
  above. Kick that player instead.

## Leaving a fight

- **Closing the tab is no way out of a fight.** A tank that goes with its connection (no token, or its
  address at its `--max-per-ip` tanks) while a tank of another team has hit it in the last ten seconds
  is destroyed by that tank: the kill, the bounty and, in Tag, the change of team go as if it had landed
  the last shot (`Room::removeClient`, `COMBAT_LOG_TICKS`). With no recent hit but Poison, Burn or a
  Leech tether still working on it, the one doing the most damage gets the kill. Otherwise nobody is
  credited, as before. (A tank that waits for its tab could always be shot down where it stands.)

## Leaderboard

- **The whole-server view leaves out score that cost nothing**: the Sandbox and developers (a
  developer's connection or the Developer tank), so the list is of what was earned in play
  (`Room::buildGlobalBoard`).

## Movement prediction (protocol 13)

- The snapshot's own part has two more bytes after the kill bar, each out of 255: the part of its speed
  the tank covers (less under Frost, `Room::integrate`) and how hard it accelerates (85% for a flag
  carrier, `Room::thinkTank`). `predictOwn` in `render.js` uses them (`me.cover`, `me.push`), so a slowed
  tank or a flag carrier is no longer pulled back every frame. Tabs still open from protocol 12 reload
  themselves once.

## The client

- **A refused tab stops knocking.** When a connection closes without ever opening, the page asks the
  server's `/status`. If the server answers, it refused this tab (a ban, too many connections from the
  address, a wrong join token), so the page says so and waits for the player to pick an arena instead
  of trying again every 1.5 s. If it does not answer, it is down or restarting: the page keeps trying, a
  little less often each time (1.5 s, 3 s, 6 s ... at most 30 s).
- **A wrong join token is asked for again** at the next connection to that server, and a private server
  that refused the token says so (with the ten-tokens rule).
- **Codes stay with their server.** Picking another server in the server list empties the code box, so
  a developer code or staff token typed for one server is never sent to the next.
- **What's new reads the picked server.** `/changes.md` may now be read by any page
  (`Access-Control-Allow-Origin: *`, like `/status`), so What's new shows the changes of the server picked
  in the list, not only of the page's own.

## Tests

- `network`: the pages that may connect (14 checks, `X-Forwarded-Host` and `--allow-origin` included),
  messages in pieces, sockets per address with `--trust-proxy` and the addresses it believes, wrong join
  tokens and the lock-out, a page not known to be the server's own, and `/changes.md`.
- `developer code`: another site's page is not listened to, and its codes are not counted.
- `leaderboard and movement` (new group): the whole-server list leaves out the Sandbox and developers;
  Frost and a carried flag reach the player's prediction bytes.
- `keep the tank`: closing the tab in a fight gives the kill, the bounty and the Tag.
- `staff and content`: a permanent ban is kept through a temporary one, ban lengths, a ban on staff's
  address.
- When these docs were updated, the build had no warnings with `-Wall -Wextra`, `--selftest 1500` passed
  under AddressSanitizer and UBSan, `make test-client` passed with protocol 13 (`tests/net_sync.js` is
  unchanged), and a server with `--threads 3` and players in four arenas ran under ThreadSanitizer
  without a report.

## Docs

- `README.md`: `--allow-origin` and the 12-character join token in the options; the developer code and
  staff tokens only from the server's own page; ban lengths and the staff-address rule; leaving a fight;
  the whole-server view; What's new on another server is no longer a known limit.
- `docs/HOSTING.md`: the nginx example passes the `Host` header on (`proxy_set_header Host $host;`):
  without it every page is a stranger's and codes typed on your own site are refused; `--allow-origin`;
  what `--trust-proxy` believes now; the abuse table (pages of other sites, join-token lock-out, sockets
  per address behind a proxy, ban lengths, leaving a fight).
- `docs/DEVELOPING.md`: the two prediction bytes, the `dev` reply's `foreign`, `/changes.md` for any page,
  the self-test groups, and `-pthread` in the sanitizer build line.
- `docs/PLAYING.md`: the troubleshooting table has the start screen's new messages (a refused tab, an
  unreachable server, a refused join token, codes from another site's page).
- `workflow_and_ai_declaration.md`, its Word copy and `Polyrift User Manual.docx`: this update.

# Network feel, settings, moderation and the Whirlwind line (protocol 12)

This update's code was written by hand by the developer. Its ideas came from comparing Polyrift with
Open Source Arras: some of the features the developer found, others were suggested by AI; the developer
chose which to build. As with the rest of the Markdown docs,
this entry was written with AI assistance (see `workflow_and_ai_declaration.md`).

## Movement prediction and smoother play

- **Your own tank is predicted** (`public/render.js`, `predictOwn`): it moves at once from your own keys,
  the way the server will move it (the class's speed now travels in the class data, `sp`), and leans back
  towards the server's position, so a wrong guess (a wall, a shove, a slow) fades within a few frames.
  Shooting, damage and everything else stay on the server. A jump of more than 300 units (a respawn, a
  wormhole, a teleport) starts again from the server's position. On by default; Settings turns it off.
- **Smooth movement** (the easing between snapshots) and a **smooth camera** that follows a little behind
  are settings now. The latency probe runs whenever prediction is on, because prediction uses the round trip.

## Less bandwidth, less CPU

- **Quiet polygons** (protocol 12): a polygon that has not moved or been hit for 30 ticks is tagged quiet
  (tag bit 0x08) and is then left out of up to `--quiet-polygons` − 1 snapshots in a row (default 3: sent
  at least once in three). The client keeps it, still turning, until it is sent again or named in the new
  list of gone objects at the end of each snapshot. A quiet polygon that moves or is hurt is sent at once.
  The shape byte of a polygon also carries two more bits of its kind (bits 6–7) for the new shapes.
- **`--snapshot-rate 30, 15 or 10`**: snapshots a second to each player (30 by default). 15 halves the
  number of snapshots; the client's smoothing covers the gaps.
- **Entity sleep**: a polygon that has all but stopped and has not been hit lately skips its movement and
  its collisions with other sleeping polygons (`Room::asleep`). Anything that touches it still collides
  with it and wakes it. `--no-sleep` turns it off.
- **`--threads N`**: the arenas of one tick are shared out between N threads (at most one a slot; `TickPool`
  in `main.cpp`). What they send is queued and handed to the network afterwards, in arena order;
  packets, connections and moderation stay on the main thread. The default is still one thread. The two
  tables that were built the first time they were used (`foodName`, `droneArm`) are now built safely for this.
- Measured with the self-test (`--selftest 6000`): 10.8 to 21.1 KB/s to one player among bots, 15.1 on
  average, against 18.0 before. The snapshot check sends 45% of the bytes of sending every record in full
  (62% before).

## Settings panel and colour themes

- A **Settings** button on the start screen (`public/settings.js`, new; kept in the browser, never sent to
  the server): 14 colour themes (Normal, Dark, Night, Midnight, Pastel, Neon, High contrast, Sunset,
  Forest, Ocean, Desert, Greyscale, Candy, Retro); outlines, sharp corners, the grid or a hexagonal grid,
  a coloured nest, the shield in a bar of its own, health bars in the tank's colour, pointy or curvy traps;
  what the screen shows (leaderboard, minimap, names, scores, health bars, upgrade choices, a crosshair)
  and the size of the HUD; low, normal or full-HD resolution and glows on or off; prediction, smoothing
  and the smooth camera; and an optional client-side filter that hides swear words in chat.
- **What's new** on the start screen lists the latest eight updates of this file, read from the server
  (`/changes.md`). Release archives and the Docker image now include `CHANGES.md` for it.

## Leaderboard views

- Click the leaderboard's title to switch between **Leaderboard** (every tank), **Players** (no bots),
  **Bosses** (each boss in the arena with its health) and **Whole server** (the best ten of every arena,
  bots marked). The choice is kept. The whole-server list is rebuilt once a second between ticks
  (`Room::buildGlobalBoard`).

## Server picker

- `public/servers.json` lists the servers the page can play on: name, address, region, location, and
  `featured` (listed first), `hidden` (only with `?server=ID` in the address) and `private` (asks for its
  join token). With two or more listed, a **Server** list appears above the arenas, showing players and
  ping from each server's `/status`. An invite link names the picked server. The file shipped lists only
  the page's own server, so nothing changes until you add more.
- `/status` may now be read by any page (`Access-Control-Allow-Origin: *`) and also gives `protocol` and
  `private`.
- **`--join-token TOKEN`** makes a server private: only pages that connect with `?join=TOKEN` get in (403
  otherwise). The picker asks for the token once a session. The page sends the token only for a server
  picked in the picker, so a private server is reached through a list with at least two entries.

## Moderation (`src/moderation.cpp`, new)

- **Staff tokens**: `--mod-token`, `--admin-token` (each may be given more than once) and `--role-file`
  (lines of `admin TOKEN` or `moderator TOKEN`). Staff type their token into the start screen's code box
  (now "Developer code or staff token"), under the same guard against guessing as the developer code.
  The role lasts as long as the connection.
- **$ commands** typed into the chat box (never shown as chat): everyone has `$help`, `$role` and
  `$report [why]`; moderators `$players`, `$kick who [why]`, `$ban who [minutes]` (an hour if no time is
  given, a day at most), `$unban address`, `$bans` and `$broadcast text`; admins also `$permban who`,
  `$close [seconds]`, `$level who|me level`, `$team who|me team` and bans of any length. A player is named
  by name, the start of exactly one name, or `#number` from `$players`. Nobody acts on staff of their own
  rank or above, and nobody bans their own address.
- **Bans** are by address and checked when a WebSocket opens (403). Temporary bans last while the server
  runs; permanent ones are written to `--ban-file` (default `bans.txt`) and read back at the next start.
  A kicked or banned player's page says why and does not reconnect by itself.
- **Word filter** on chat lines, names and broadcasts: a short built-in list, more with `--word-filter
  FILE`, `--word-filter off` to switch it off. It matches where a word starts, sees through capitals and
  stand-ins (0 for o, $ for s...) and stars the whole word ("class" is left alone).
- **Chat reports**: `$report` saves the arena's last ten minutes of chat (time, number, name, address,
  line) to a file in `--log-dir` (default `logs`). One a minute a player, one every three minutes an
  address, 30 an hour for the whole server. Every staff command goes into `logs/operators.log` and the
  server's output.
- **Team chat** (message 12): in team modes Tab in the chat box switches between everyone and the team,
  and a line starting with `/t ` goes to the team. Team lines are marked [Team].

## Operator tools

- The Sandbox panel gains **Teleport**, **Remove** and **Wall** (click the map after choosing; Esc
  cancels; the wall tool stays ready), **Vanish** (invisible to the other teams), **Size −/+** (50% to
  300%) and a stat setter (Sandbox commands 10–17, `Room::toolCommand`). In a shared Sandbox only the host
  removes things and builds walls. Remove never takes a player's tank or what a mode is played for.
  Walls are 200-unit cells (an open map gets an empty grid with the first); Siege, Assault and portal
  maps keep their walls, and nothing is walled in on an objective.
- A **developer** (the `--dev-code`) has the same tools in every arena, in a **Developer tools** panel
  with Repair and No damage.

## 23 new classes: the Whirlwind line and more of the main tree

- **Whirlwind** (from Basic at level 15) and its line: **Tornado**, **Hurricane**, **Typhoon**, **Whirl
  Guard** (level 30); **Vortex**, **Mega Tornado** (Tornado), **Tempest**, **Blizzard** (Hurricane), **Hexa
  Whirl**, **Whirl-3** (Typhoon; Whirl-3 also from Whirl Guard). They carry **satellites** (`G_ORBIT`, new):
  projectiles that circle the tank and damage what they touch. Holding fire widens the circle, alt-fire
  draws it in. Satellites count like drones, are kept on upgrade up to the new class's number, follow the
  tank through wormholes, stay out of maze walls and do no damage while the tank is spawn-protected.
  Blizzard's satellites carry Frost; Tempest has two circles going opposite ways.
- Twelve level-45 classes for the main tree: **Marksman** (Rifle), **Deadeye** (Assassin), **Nimrod**
  (Hunter), **Revolver** (Minigun), **Shotgun** (Sprayer), **Coil** (Helix), **Fork** (Triple Shot),
  **Duplicator** (Double Twin), **Munition** (Artillery), **Prophet** (Overseer), **Riptide** (Volute) and
  **Thunderbolt** (Destroyer). Deadeye and Nimrod zoom; Nimrod's view slides farthest of all.
- 175 playable classes in all. Bots on a satellite class close in without strafing, then fight from the
  edge of their circle.
- Not yet tuned. One two-hour bot-only FFA (`--sim ffa 120`, one seed, run when these docs were updated)
  put most of the twelve main-tree classes above the median K/D of 0.57 (Nimrod 2.9, Revolver 2.2,
  Duplicator 2.2), and the Whirlwind line's level-45 classes far below it: 10 kills for 75 deaths between
  them, four of them with no kill at all.

## Bosses and polygons

- **Odin**, a third eternal for wave 19 of Boss Rush (Kronos, Amun or Odin): a storm of satellites, a
  ring of sniper turrets and heavy cannons. **The Riftwarden**, the developer's own boss: a hexagon in two
  circles of satellites going opposite ways, with six auto-turrets; from wave 13 it tears into a wave now
  and then (4% a wave). 114 computer-controlled classes.
- **Shiny Sentries**: now and then a Sentry or Sentinel is shiny: green, three times as tough and worth ten
  times as much (1 in 50 at the default `--mutations 100`, none at 0).
- **Eight new polygons**: Heptagon, Octagon and Nonagon, and the curiosities Gem, Jewel, Cube, Tesseract
  and Present, each drawn in its own way. About one polygon in eighty outside the nest is one of them; the
  nest grows heptagons, octagons and nonagons now and then. They do not grow into one another.
- **Polygon groups**: now and then a small egg, square or triangle comes with three to six of its kind in a
  ring round it.

## Tests

- Two new self-test groups. `staff and content`: the word filter, tokens, every $ command and its rank,
  the ban file, team chat, satellites, the new polygons, the tools, Odin, the Riftwarden, shiny Sentries,
  `--snapshot-rate` and the new options. `exploits`: random packets to the code box, chat, team chat and
  the tools in four modes, the limits of every tool, staff ranks and ban lengths, report spam, satellites
  against spawn protection, maze walls and wormholes, a vanished tank in the snapshots, and quiet polygons
  in all 46 versions against a client that keeps them.
- The `snapshots` group counts the quiet polygons the client kept while they were left out.
- When these docs were updated, `--selftest 1500` and `--selftest 6000` passed, `make test-client` passed
  with protocol 12 (`tests/net_sync.js` itself is unchanged), the build had no warnings with
  `-Wall -Wextra`, and `--selftest 1500` passed under AddressSanitizer and UBSan.

## Build

- The server now links the thread library (`-pthread` in the `Makefile`, `Threads::Threads` in
  `CMakeLists.txt`) for `--threads`. Nothing else is needed: the game still uses no outside libraries.

# Docs brought up to date with the status effects

No change to the code. The Markdown docs and the user manual were checked against the status-effects
update, and the gaps found are closed:

- `docs/HOSTING.md` and the manual (chapter 13): bandwidth per player among bots is now 14 to 27 KB/s
  (it was 10 to 23). Protocol 11's status part adds about an eighth: the same 6000-tick self-test averaged
  18.0 KB/s a player against 15.9 before.
- `docs/DEVELOPING.md`: damage over time credits score through `Room::creditHit`, which `Room::hurt` now
  calls; where the status-effect numbers live (the `FX_` constants, each class's strengths, `fxResist`).
- `docs/PLAYING.md`: the Sentries at the nest.
- `CHANGES.md` (below): the Viper dart does 49 of a glass cannon's 230, not 46; the nest's Sentries guard
  every mode with a nest except Boss Rush, not only FFA.
- `Polyrift User Manual.docx`: the worked example that adds a turret class called "Sentry" now calls it
  "Rearguard". A class called Sentry would take the new boss's name (`tankIndex` finds the playable class
  first), so the Sentries would spawn as the reader's class and the self-test would fail; the renamed
  example builds and passes. The table of smaller files has the new line counts and function lines of
  `tests.cpp` (with `testStatus`), `ai.cpp`, `modes.cpp`, `portal.cpp` and `proto.cpp`, and the Sentries'
  row no longer says FFA only.
- `workflow_and_ai_declaration.md` and its Word copy: 152 classes, not 128, and the earlier "latest
  update" is now named the Maze, Portal and Assault update.

# Status effects, the elemental classes and an expanded boss roster (protocol 11)

This update's code was written by hand by the developer, like the rest of the game; some of the ideas for it
were suggested by AI. It was checked with the self-test, the client check, sanitizers, `--sim` and a headless
browser. As with the rest of the Markdown docs, this entry was written with AI assistance
(see `workflow_and_ai_declaration.md`).

## Status effects (`src/status.cpp`, new)

- Six effects, carried by what an elemental gun fires (`GunDef::fx`, `fxPow`, `fxDur`, `fxCap`, `fxFlags`, `fxCd`)
  and put on the enemy tanks, polygons and drones it damages (`Room::applyStatus` / `applyFx`):
  - **Poison** (purple-green bubbles): flat damage every half second through the shield; stacks up to 3 on the
    dedicated Poison classes, 1 on hybrids; stops the rest regeneration. A hybrid's cap is raised by a
    dedicated class's hit (`pCap = max`), a weaker hit only refreshes, and the clock never goes down
    (`timer = max`). One attacker adds at most one stack in `FX_POISON_ICD` (4) ticks.
  - **Burn** (orange embers): one slot, the strongest kept with its owner; the shield takes it first.
  - **Frost** (cyan ring): movement slowed (the share is taken off how far the target moves each tick); the
    strongest slow is kept and only an equal or stronger one extends it. At most 30% on a player, 16% when a
    boss slows a player, 15% on drones, 12% on a flag carrier.
  - **Shock** (yellow sparks): reload slowed, auto-turrets lose their targets and find none while it lasts;
    1 s, then 4.5 s before the same target can be shocked again, whoever shoots. The Smasher line's Engine
    Acceleration is left alone (it keeps the turret effect).
  - **Acid** (lime haze): everything that hits the target does 11% more (12% at most on players, 8% on
    computer-controlled tanks); the extra damage is credited to the Acid's owner.
  - **Leech** (crimson tether): drains the target and heals the attacker by half of it, 7 health a second at
    most over all its tethers; one tether a victim, three an attacker; breaks out of range (900), through a
    wormhole, or when either end dies. Draining a drone heals a tenth as much.
- **Two effects at most** on a target. A new one displaces the weakest only if it ranks higher (Shock, Frost,
  Acid, Poison, Burn, Leech, strongest first); otherwise it is refused.
- Damage over time is flat, lands on a beat of its own (`FX_TICK`, half a second) that refreshes never move,
  and is not a hit for the shield and rest-regeneration clocks: they wait while it runs instead. Its damage is
  credited in `Entity::hits`; a lethal beat sets the killer, so kills, assists, bounties and rare-polygon
  announcements work as for any hit. `Room::creditHit` is the old credit code of `Room::hurt`, moved out.
- Resistances (`Room::fxResist`): polygons, drones, elites, big bosses (`TankDef::npc = NC_BIG`), dominators,
  sanctuaries and arena closers each take a set share; big bosses take at most 8 from one beat. A Bastion's
  ring cuts Poison, Burn and Acid from outside it to a tenth.
- Edge cases: spawn protection and the Battle Royale lobby block every effect; a new class sheds Frost and
  Shock but keeps Poison and Burn; Tag clears a converted tank; a repair shot takes half a second off Poison
  and Burn; damage over time keeps a hidden tank at least 35% visible, Frost 12%; computer-controlled tanks
  mend at half speed while damage over time runs.

## 24 elemental classes (`src/defs_tanks.cpp`)

- **Alchemist** (from Basic, level 15) → **Venom**, **Cryo**, **Pyro**, **Volt** (level 30) → Plague, Viper,
  Miasma, Blight (Venom); Glacier, Whiteout, Permafrost, Rime (Cryo); Inferno, Cinder, Meteor, Wildfire (Pyro);
  Tesla, Railvolt, Static, Dynamo (Volt); and three hybrids with two parents each: **Leech** (Venom, Overseer),
  **Catalyst** (Pyro, Cryo), **Toxin-Guard** (Venom, Trap Guard). 152 playable classes in all.
- New mechanics: toxic traps that poison everything near them (`FX_AURA`, Miasma 14 traps, Toxin-Guard 9);
  Meteor's fireball bursts into four burning sparks when it dies (`SubDef::onDeath`, `Room::fireOnDeath`);
  Wildfire's Burn jumps to the nearest enemy when its victim dies; Tesla's Shock jumps to one more enemy;
  Catalyst's Burn and Frost barrels set off a Thermal Shock (22 damage, once in 3.5 s a target); Rime's turret
  ignores the cursor and goes for enemies that are not slowed yet (`TurretDef::indep`, `unslowed`).
- Elemental barrels, shots and drones are drawn in their element's colour.
- Balance from `--sim` (12 one-hour games in FFA, 2 Teams and 4 Teams, five passes): Burn went from 9.5 to
  12.5 a second (the plan's own fallback), Inferno got more range, Miasma four trap barrels, Leech faster
  drones, and Tesla, Static, Dynamo, Whiteout and Rime small buffs. Most elemental classes now sit in the
  middle of the kill/death table among bots; Viper is near the top (K/D about 1.6) and Miasma at the bottom
  (about 0.15, against a median of 0.7: bots step round its clouds on purpose). The last pass made Tesla's bolts
  hit harder and reach further (now mid-table) and gave Miasma's clouds 6 damage a second and its traps more body.
  A full-damage Viper dart does 49 of a level-45 glass cannon's 230, about a fifth (the self-test prints it).

## Bosses

- Six elemental bosses: **Miasma Warden** (Poison, terrestrial), **Rime Sovereign** (Frost, celestial),
  **Cinder Tyrant** (Burn, celestial), **Tempest Core** (Shock, terrestrial), **Blight Matriarch** (Acid; keeps
  crashers round it) and **Vesper Leech** (Leech; rams and heals off its tethers).
- The rest of the arras roster, with weapons designed here: 26 more celestials, the eternal **Amun** (faint until
  hit), three more terrestrials (**Tellus**, **Demeter**, **Geb**), five mysticals (Witch, Shaman, Preacher,
  Herbalist, Sangoma), six nest bosses (Nest Champion, Nest Curator, Nest Deacon, Ravager, Devastator, Mega
  Crasher), five Delta elites, five Legions, eight Sentries and Sentinels (minor bosses: no announcement), and
  **Nemesis**. 112 computer-controlled classes in all; every one can be summoned in the Sandbox.
- Boss Rush deals its celestials and terrestrials from pools of ten (seven celestials always, three more drawn
  from the other twenty-six each game); wave 1 adds Sentries, wave 19 is Kronos or Amun, the new mysticals and
  elemental elites join from wave 6, the nest bosses from wave 9, the Delta elites and Legions from wave 11, and
  Nemesis can turn up from wave 10.
- The pentagon nest keeps up to two Sentries or Sentinels on guard, in every mode that has a nest except
  Boss Rush (none with `--boss-minutes 0`). A Sentry that dies no longer
  reschedules the next boss visit (only a visiting boss does).

## Bots (`src/ai.cpp`)

- Frost classes (and Rime) prefer enemies that are not slowed yet; a bot on a Leech tether goes for its
  holder or runs until the tether snaps; bots step round enemy toxic clouds (a steering force next to the
  path, not a cost in the path search); short-range classes such as Inferno close in to where their shots reach.

## Protocol 11, client

- A snapshot record can carry the object's status effects (tag bit 0x10): one byte, and the tether's holder
  with Leech; sent with a full record when anything is on, and with a short one only when it changes. `net.js`,
  `applySnapshot` in `tests.cpp` and `tests/net_sync.js` read it.
- Class data sends each barrel's element (an eighth number in every gun); bullets, toxic traps and drones carry
  theirs in the shape byte. Six new colours (21–26). `render.js` draws the six cues and Poison's stack count;
  `hud.js` names your own effects at the top of the screen.

## Tests

- New group `status effects` in `--selftest`: Poison through the shield on its beat and through a stream of
  refreshes; hybrid → dedicated cap; pellets; Burn's slot; Frost's extension block and movement; Shock's turret
  drop, per-target cooldown and the Smasher exception; Acid's credit; the two-effect limit; Leech's three
  tethers, one-per-victim, heal cap and range; upgrades; stealth; Catalyst, Tesla, Wildfire, Meteor; boss,
  dominator, Bastion-ring and closer resistances; kills, bounty and a rare polygon by Poison; a CTF carrier
  killed by Poison drops the flag; the Battle Royale lobby; the snapshot's status part. The arena summary has a
  line of effect counts.
- `tests/net_sync.js` checks the status byte and the tether.
- Passed: `--selftest 1500`, the same under AddressSanitizer and UBSan, `make test-client`, and a headless Chrome
  check of the gallery, the effect cues and the elemental bosses with no page errors.

# Docs brought up to date with the two fixes

No change to the code. The user manual (`Polyrift User Manual.docx`) and the workflow and AI declaration
(`workflow_and_ai_declaration.md` and its Word copy) now describe this version, and a few gaps in the Markdown
docs are closed:

- `Polyrift User Manual.docx`: both fixes in the note at the front, in Assault's description (chapter 1), the
  file map (chapter 3), `--max-per-ip` and Assault's map (chapter 11), hosting (chapter 13) and the glossary;
  `tanksPerAddr` in the field reference and "429 Too Many Requests" in the network terms and the index. Every
  line number and line count that moved is updated (`room.cpp`, `room.hpp`, `main.cpp`, `net.cpp`,
  `tests.cpp`, `tests_net.cpp`, `assault.cpp`), and so is every page number in the contents and the index.
  Figure 15 is a new screenshot from this build, so its minimap shows the new walls.
- `docs/DEVELOPING.md`: the self-test row names the new checks; Assault's maps must keep the wall cells
  between neighbouring dominators.
- `docs/PLAYING.md`: one network keeps at most six waiting tanks; a new row in the troubleshooting table for
  tabs opened faster than one address may open connections.
- Every worked example in the manual was rebuilt on this code and passes `--selftest 1500` and
  `make test-client`.

# Assault: no dominator can shoot another

A player sitting in a Destroyer or Bastion Dominator (the F key) could destroy a neighbouring dominator
of the other side from the seat. Both fire 1,120 units, and on both Assault maps the dominators down
each side of a fortress stand 825 to 900 units apart with open ground between them. A Destroyer shell
destroys a dominator in one hit, so whoever held one of them could take or win back the next without
leaving their seat. (Gunner and Trapper Dominators, and the sanctuaries, never reached one another.)

## Fixed

- **One wall cell between each pair of dominators within reach** (`assault.cpp`, the two hand-drawn
  maps), mirrored for the other side:
  - D-Day: (1,16) between the top and middle dominators, (2,20) between the middle and bottom ones,
    and (25,16), (24,20) on the right.
  - D-Day in four parts: (5,24) between the two lower dominators of each fortress, and (23,24).
- Each cell stands beside the upper dominator of its pair, on the side away from where Blue comes in.
  Walls placed on Blue's side (a first try) also shielded the dominators from Blue: among bots Blue's
  share of wins fell from 39% to 17%. Of every cell that stops the shots, these cut the fewest of
  Blue's lines of sight.

## Measured

- A player in every dominator, as each kind, sweeping their aim across every other dominator and
  sanctuary within 1,600 units, polygons cleared and the target unshielded: before, 12 shooter/target
  combinations did damage on D-Day and 8 on D-Day in four parts; now none, with three random seeds.
- Routes: every dominator and sanctuary is as many cells from Blue's base (or a wormhole) and from
  Green's spawn as before; no open ground is sealed off.
- Balance among bots (`--sim assault 240`, six seeds): Blue won 39% of games before and 36% now. Games
  last longer: 26 minutes in the middle instead of 19, and once in 44 games 136 minutes. Green now finds
  it harder to win back the upper dominators from the south, so Blue holds half of them, and Green's
  clock stands still, for longer. (Splitting the walls between the two sides gave 29% and 22 minutes.)
  Portal Assault is unchanged: among bots Green won every game before and still does.

## Tests

- `--selftest`, Assault: a player in a Destroyer and a Bastion Dominator at every site sweeps their aim
  across every dominator and sanctuary within 1,400 units on both maps (44 tries); not one may do
  damage. On the old maps the same check reports all 20 lines of fire.

## Not changed

- No change to the rules, the classes, the protocol (still 10) or the client: the walls reach the
  browser in the map as before. `Polyrift User Manual.docx` still shows the old maps.

# Security fix: one address could fill every arena with waiting tanks

Keeping the tank (a closed tab's tank waits 60 s for it) let one address lock everyone else out. A
waiting tank keeps its place against `--max-players`, but `--max-per-ip` only counted connections that
were open, and nothing limited how fast an address could open new ones. A script that opened a tab,
spawned and closed it, over and over, filled an arena to 40 of 40 in about four seconds; real players
were told the arena was full, and repeating it every minute kept all eight slots locked. The waiting
tanks also pushed the bots out.

## Fixed

- **At most `--max-per-ip` tanks an address, waiting ones included,** counted over every arena
  (`Room::holdTank`, `Room::tanksFrom`). A tab that closes while its address is at the limit takes its
  tank with it, as every tank did before tokens, and nothing is kept for its token (records cost nothing
  to make, and enough of them would push genuine ones out of an arena's 256). A tab that comes back is
  never refused, and a copy of a tab still takes its tank over at the limit (`Room::takeOver` passes
  `handover`). With `--max-per-ip 0`, or for a client with no address (the self-test), there is no limit.
- **New WebSockets per address: 12 in a row, then one every 3 seconds** (`Server::takeWsToken`, a token
  bucket per address; `wsBurst` and `wsRefillMs` in `net.hpp`). A reload or a change of slot is one
  connection, so players do not notice; a connection refused for this costs nothing, and the page's own
  retry (every 1.5 s) gets in within 3 s. It also ends the other half of the problem: every connection
  is sent the arena's 53 KB `init`, and one address could have the server send megabytes a second. Off
  with `--max-per-ip 0`; behind a proxy it needs `--trust-proxy`, like `--max-per-ip` itself. At most
  8,192 addresses are remembered, and those whose allowance has filled up again are forgotten.
- `Room` can no longer be copied (every arena is in the list `Room::tanksFrom` walks).

## Measured

- The same script (45 open-spawn-close cycles from one address): before, 40 of 40 places taken and the
  next player told "full"; with the cap alone, 6 waiting tanks and players join normally; with both
  changes, 12 connections and then 429 for the rest.
- One address opening and closing connections as fast as it can, six at a time, for 5 s: before, 3,780
  connections (about 200 MB of `init`); now 12, then one every 3 s.

## Tests

- `--selftest`, keep the tank: two tanks of one address wait in two arenas; at the limit a third tab
  that closes leaves no tank and no record behind; another address is not affected; a returning tab and
  a copy of a tab still get the tank at the limit.
- `--selftest`, network: wsBurst WebSockets in a row and the next answered 429; another address is not
  affected; one more after wsRefillMs; no limit with `--max-per-ip 0`.
- Both checks were confirmed to fail with their protection switched off.

## Not changed

- No change to the rules, the protocol (still 10) or the client.
- A tank is still kept however young it is: with the cap, a minimum age would not stop anything more and
  would cost a player whose connection drops just after spawning (or just after leaving a dominator) their tank.

# Docs brought up to date with the Portal versions, Assault and keeping the tank

No change to the code. The user manual (`Polyrift User Manual.docx`) and the workflow and AI declaration
(`workflow_and_ai_declaration.md` and its Word copy) now describe this version, and a few gaps in the Markdown
docs are closed:

- `README.md`, `docs/PLAYING.md`: the dominator key (F) works in Assault too, for both sides, and Green can sit
  in its sanctuary while it stands; the project layout mentions the four parts of a portal map (`map.cpp`) and
  keeping the tank (`session.cpp`).
- `docs/DEVELOPING.md`: the developer code box is behind the **server owner** link; the server's `ground`
  message (an Assault door has opened) and the `hill` and `br.mirror` fields of `lb` are listed; a missing comma
  in the self-test row.
- `docs/HOSTING.md`: the cost figures are for eight arenas, not six.
- Every worked example in the manual was rebuilt on this code and passes `--selftest 1500` and `make test-client`.
  Changing the default slots now means changing three lines of `tests.cpp`: two in `testCommandLine` and the
  count of versions in `testVersions`.

# Bug fixes: drones through wormholes, bosses in four parts, and four smaller glitches

Found by a review of the last three changes and by new stress tests (below). No change to the rules.

## Fixed

- **Drones lost behind the wall (Portal versions).** When a tank went through a wormhole, only the
  drones within 900 units came with it, shifted by the same distance. A drone farther away stayed in
  the old part for good, and one shifted into the wall was pushed out of it on the nearer side, which
  was sometimes the wrong part. Either way the drone could never reach its tank again and still counted
  against its limit. Now every drone comes along: where it was round the tank if that is open ground in
  the same part, otherwise close beside the tank (`Room::warp`). A tank with no room round the twin's
  rim comes out of the middle of the twin instead of a spot that was not checked.
- **Bosses pushing against the wall (Portal versions).** A boss with nothing to march on picked a goal
  anywhere on the map, often in another part, and drove into the wall for the rest of its visit. It now
  picks goals in its own part (`Room::goalInPart`).
- **The hill's ten-second warning** (Portal King of the Hill) only came if the game began on a tick
  that is a multiple of 30, so in most games after the first it never came.
- **"Wormholes have opened"** was only announced in an arena's first game.
- **Assault's clock** lost an extra tick at every capture (the capture ran the whole clock logic again).
- **A fallen Assault sanctuary** could be sat in with the dominator key (a weaponless dominator that
  cannot be hurt), and was drawn with the shield ring.
- **Client:** a tank that came through a wormhole (or respawned far away) slid across the map for one
  frame, and the view with it. A jump of more than 700 units is now drawn at once.

## New checks

- `versions`: in every portal version, nothing (tank or drone) gets from one part to another except
  through a wormhole, no tank's centre is ever inside a wall, and no drone is in another part than its tank.
- `wormholes`: a drone far away and one placed so the shift would land it in the wall both come through
  into the right part; a visiting boss only makes for somewhere in its own part; the hill's warning comes
  once in a later game; every game announces its wormholes.
- `assault`: a capture takes no extra time off the clock; nobody sits in a fallen sanctuary.
- Each new check was confirmed to fail with its bug put back.

## Stress tests run (not part of the self-test)

- A probe that watches every tank, boss and drone in all 21 portal versions, with bots, for six simulated
  minutes each: after the fixes, nothing crosses a wall and no tank ends up inside one.
- A chaos run under AddressSanitizer and UBSan: one slot rotating through all 46 versions, players
  connecting, reloading, copying tabs and leaving with tokens, taking seats and sending random packets,
  the arena closing every 2,500 ticks; 150,000 ticks over four seeds. No memory errors, no tank ever had
  two players, no tank pointed to a player who had left.
- A 30-minute soak of five busy arenas: entity counts and the time a tick takes stay level.

# Portal versions in four parts, and Assault as D-Day

The protocol stays 10: what is new travels in the JSON messages (`init`, `lb`, and a new `ground` message).

## Portal versions: four parts, joined only by wormholes

- Every portal version is now a map of four parts, mirror images of each other left to right and top to
  bottom, with a wall between them from edge to edge: 29 cells of 200, the middle row and column being the
  wall (`Room::portalWalls`). There is no other way from one part to another than a wormhole.
- A maze version with wormholes draws its maze in one part and mirrors it into the others, keeps the biggest
  open region of each part, and keeps what the mode sets up clear in all four parts alike (`generateMaze`).
- Each set of wormholes puts one in each part, at mirror-image positions. Sets take turns linking the parts
  three ways: across, side to side, and top to bottom. With two sets open, every part has a way to every
  other (the self-test checks that within two minutes every part is linked directly to every other).
- A flag carrier now goes through (the flags are in different parts; before, the wormholes refused it).
- Bots find their way: `Room::routeStep` sends a bot that wants to be in another part to the nearest
  wormhole on its side, preferring one whose twin is in the right part, and otherwise keeps it in its own
  part until one opens. In ten simulated minutes bots made 60 to 260 trips per mode.
- What each mode does with four parts:
  - 2 Teams, Domination, King of the Hill: each team's base is cut in two by the wall. Domination has one
    dominator per part.
  - 4 Teams and Boss Rush: one team base, or one sanctuary and boss corner, per part. A wave boss marches
    on a sanctuary in its own part, and in the maze version (where bosses float over walls) it is held in
    its part.
  - Mothership and Capture the Flag: Blue's Mothership or flag in the top left part, Green's in the bottom
    right, mirror images.
  - King of the Hill: the hill stands in the middle of one part and moves to another every 45 seconds
    (warned ten seconds before; the HUD counts down).
  - Battle Royale: four safe circles, one per part, mirror images of each other, closing together; the
    bots and the arena closers use the circle of their own part (`Room::zoneCentre`).
  - FFA: no nest in the middle (it is the wall).
- A team with two half-bases spawns in either, on open ground.

## Assault, as D-Day in arras

Replaces the open-map Assault of the last version (`src/assault.cpp`).

- A hand-drawn 27-cell map. Blue's base runs along the top edge (three base protectors). The bottom half is
  Green's fortress: walls, six dominators (one of each kind, in turn), and in the middle of Green's spawn
  the sanctuary, behind a three-cell door.
- The door is a wall to Blue and to everything Blue fires; Green drives and shoots through it
  (`Room::doorShut`, used by wall collisions and by the bots' path finding).
- A destroyed dominator changes sides. When Blue holds every dominator the door opens for good (the
  clients are sent the new ground at once), and the sanctuary loses its shield.
- The sanctuary is the new Assault Sanctuary class (a Trapper Dominator with three healing turrets, as
  arras's sanctuaries in Assault are); it was the Assault Base before. Destroying it wins for Blue; it
  becomes a weaponless Blue dominator.
- Green's clock is ten minutes. It stands still while Blue holds at least half of the dominators (as in
  arras, where Blue can prolong a game this way), and Green wins when it runs out.
- Blue gets about three players for every two of Green's (`smallestTeam`).
- Green spawns round its sanctuary; Blue in its base.
- Portal Assault: a 29-cell map in four parts, Blue's two at the top, a fortress in each bottom part with
  three dominators, a door and a sanctuary. A fortress's dominators open its own door; Blue must destroy
  both sanctuaries. Wormholes never open in a fortress or a spawn.
- Client: the fortress floor is tinted green, the spawn more so, a shut door is drawn as green bars; the
  minimap shows the fortress; the HUD shows Green's clock (and when it has stopped), the dominators Green
  holds, the door, the sanctuaries left, and what to do.
- Bots: Blue attacks the dominators (and the sanctuary once open); Green wins dominators back and guards them.
  In simulated bot games with the sanctuary at 4,500 health, Blue won most games and Green some; games ran
  15 to 37 minutes, because the clock keeps stopping while Blue holds half of the dominators.

## Checked

- `make` with `-Wall -Wextra`, g++ and clang: no warnings. The whole self-test passes, also under
  AddressSanitizer and UBSan. Changed lines:
  - `versions`: every portal version is four parts sealed by the wall; what its mode sets up stands in a
    part; maze portal versions mirror into all four parts; wormholes come one per part, mirror images,
    each linked to another part.
  - `wormholes`: the wall holds a tank driving at it; the three kinds of set link every part with every
    other; a flag goes through; four Battle Royale circles; the hill moves between parts.
  - `assault`: rewritten for D-Day: the map, the sanctuary and its healers, spawns, the door (stops Blue,
    lets Green through, opens when Blue holds every dominator), captures both ways, the clock standing
    still, the sanctuary win, the clock win, three Blue players to two Green, and Portal Assault's two
    fortresses.
- `make test-client`: ok.
- In Chrome: the D-Day fortress and its door, Portal Assault, Portal 4 Teams' four parts, Portal Maze
  King of the Hill. The keep-the-tank and phone-button browser checks still pass.

# Portal and Maze versions of the modes, Assault, and a slot list that scrolls

Sixteen modes now come in 46 versions, played in eight slots. The protocol stays 10: what is new
travels in the JSON messages (`init`, `lb`), which older pages ignore.

## Portal versions: wormholes

As in arras, the portal versions link distant parts of an arena, and keep it symmetric. Instead of a
fixed portal in the middle of the map, there are **wormholes** that open and close at random places
(`src/portal.cpp`, the `WH_` constants in `room.hpp`).

- A set is four wormholes: two linked pairs at (x, y), (W−x, y), (x, H−y) and (W−x, H−y). Each pair
  crosses the middle of the map, and mirroring the map either way turns one pair into the other, so no
  team, side or corner gets a better wormhole. Twins share a colour.
- A new set opens every 12 to 20 seconds, at most two sets at once. Each takes 2 seconds to open, stays
  open for 20 to 32, and takes 2 to close; while opening or closing it is drawn dashed and nothing goes through.
- A tank that drives in comes out of the twin beyond its rim, still moving the same way, with the drones
  that were round it. It can't go through again for 2.5 seconds.
- Only tanks with a player or a bot at the controls go through. A flag carrier cannot (it is told why);
  nor can a tank waiting for its player. Bosses, dominators, Motherships, polygons and bullets never do.
- Wormholes open only on open ground: never inside a base or the ground its protectors guard, near what
  the mode sets up (`Room::objectiveSpots`), on the hill, near the edge, or outside the Battle Royale
  circle; in Battle Royale they close early once the circle leaves them behind.
- Bots go through when they happen to drive in (39 trips in ten simulated minutes of Portal Maze 2 Teams).
- Client: `drawHoles` (`render.js`) draws them swirling, opening and closing; rings on the minimap; a hint
  near one; the first set is announced.

## Maze versions

`Variant` (`room.hpp`) is a mode plus two flags. `Room::configure` gives a maze version the maze map and
"Maze" in its name. `Room::objectiveSpots` lists what each mode sets up (dominators, sanctuaries,
Motherships, flags, the hill, Assault's bases) so that the maze keeps it clear of walls and reachable.
Mazes with four teams or Boss Rush's four corners are now mirrored top to bottom as well as left to
right. In maze Boss Rush the wave bosses float over the walls (a celestial is wider than a corridor);
what they fire does not. In maze Battle Royale the circle closes on open ground.

## Assault

A new mode (`src/assault.cpp`), as in arras: Blue attacks, Green defends, on the 2 Teams map.

- Green holds five bases: four outer dominators (one of each kind) and its **main base**, the new
  **Assault Base** class (a Trapper Dominator with three healing turrets), in front of Green's spawn.
- Green must hold at least four of the five for eight minutes. While it does, the main base is shielded
  (it wears the ring and takes no damage). Once Blue holds two outer bases the shield is down
  ("THE SHIELD IS DOWN"), and destroying the main base wins for Blue.
- Destroying an outer base turns it to the other side, so Green can win bases back (and the shield comes
  back up). Blue respawns beside the base it holds nearest the main base. The bases mend slowly, as in Siege.
- Bots attack and win back bases; defenders with nothing to win back guard theirs. In three simulated
  20-minute runs Blue won three games and Green four.
- HUD: the clock, how many bases Green holds, whether the main base is shielded, what to do, and a ring
  on the minimap round the main base once it is open.

## Slots and the start screen

- `DEFAULT_SLOTS` (`cli.cpp`) is now eight slots, as requested (see README). `--slots` and `--sim`
  read the versions' names: `maze` and/or `portal` in front of a mode's name, in either order
  (`portalmaze2tdm`, `mazeportalrush`); `maze` alone is still the maze FFA and `mazedom` Maze Domination.
- The start screen lists the slots in a box that scrolls up and down, as in arras: one row per slot with
  its number, what it plays now and how many are playing. The slot the tab is in stays in view.
- The description under the list is built for any version: the rules, then what the maze and the
  wormholes add (`modeInfo`, from the new `base`, `maze` and `portal` fields of `init`).

## Checked

- `make` with `-Wall -Wextra` (g++ and clang): no warnings. The whole self-test passes, also under
  AddressSanitizer and UBSan. New lines:
  - `versions`: all 46 versions are built with their own names; 21 mazes keep what the mode sets up
    on open ground and are mirrored where teams need it; 21 portal versions open wormholes, every one
    opposite its twin and on open ground. Each version is then played.
  - `wormholes`: nothing goes through while one opens; a tank comes out of the twin going the same way,
    with its drones; not straight back; they close and go; a flag does not go through.
  - `assault`: five Green bases with the main one shielded; captures both ways; the shield follows;
    Blue respawns at the front; the main base wins for Blue, the clock for Green.
  - `slot rotation` now goes through all 46 versions (40 restarts); `command line` checks the version
    names and the eight default slots.
- `make test-client`: now also checks a Portal Maze 2 Teams slot (wormhole records) and Assault.
- `--sim` runs of every unusual combination (maze Boss Rush and Endless, portal maze Battle Royale,
  King of the Hill, Mothership and Domination, maze Capture the Flag and Tag, Portal Assault): no crashes.
- In Chrome: the slot list scrolls on desktop and on a phone-sized screen; a wormhole, its minimap rings,
  and the Assault HUD drawn in play. The keep-the-tank and phone-button browser checks still pass.

# Keep the tank, phone buttons, invite links, and drone repel as in arras

The protocol stays 10: the new packet (11) is ignored by older servers, and older pages simply never
send it. Browsers holding an old copy of the page keep working; they just do not get the new features
until they reload.

## Keep the tank

A tank no longer dies with its connection. Reloading the page, closing it by mistake or a phone
losing its network used to cost the whole game.

- `public/net.js`: every tab makes a random token once (16 bytes from `crypto.getRandomValues`) and
  keeps it in `sessionStorage`, with the slot it is in. It sends the token as packet 11 the moment a
  connection opens. A reload therefore goes back to the same slot with the same token.
- `src/session.cpp`, `removeClient` → `Room::holdTank`: if the tank is alive it is not destroyed. It is
  detached from its player, stops moving and firing (its turrets and drones wait, as with override),
  loses any spawn protection and stays open to damage for `HOLD_TANK` (60) seconds. A player driving a
  dominator or the Mothership is put back in their own tank first, and that tank is the one kept.
- Packet 11 → `Room::resumeTank`: the same token in the same arena with the tank still alive gets it
  back, exactly as it was (class, score, skills, kills, Sandbox bosses and bots, developer mode). The
  server sends `{"t":"resume"}` and the page leaves the start screen and carries on.
- `Room::holdLogic`: after 60 seconds the tank is removed the way a closed tab's tank always was.
- `keepScore` (what a destroyed tank carries over) is kept for the token for `HOLD_SCORE` (5) minutes:
  after the minute runs out, when the tank is destroyed while its player is away (the kill counts as
  usual), and when the player leaves from the start screen or the death screen. Coming back, the page
  says what happened (`{"t":"away"}`) and the next Play starts with that score.
- Waiting tanks count against `--max-players` (`Room::players`), keep their place among the bots and
  on their team (`manageBots`, `smallestTeam`, `teamMembers`), and are all forgotten when a new game
  starts (`resetArena`). `/status` reports them as `away`. An arena where a tank is waiting keeps
  ticking with nobody connected, so the tank still goes after its minute.
- Two tabs never share a tank. A copy of a tab starts with the same token; it asks the other tabs
  over a `BroadcastChannel` before it connects and makes a token of its own if one of them has it.
  Where that cannot work, the server gives the tank to the newest connection with the token
  (`Room::takeOver`): the other tab is sent `{"t":"taken"}`, goes back to the start screen and makes a
  new token. This also covers a phone that reconnects before the server has noticed its old
  connection died.
- Players are told apart by the token, never by their address, so people sharing one network are
  separate players. There are no save codes and no separate server: the token is enough.
- Two small consequences of tanks that wait: a waiting tank does not hold the hill in King of the Hill,
  and it drops (and cannot pick up) a Capture the Flag flag. In Tag a waiting tank stays on its team,
  and a player whose tank was tagged while they were away comes back on the new team.

## Phone buttons

`public/hud.js`: beside the Chat button there is now **More**, which folds out a row of buttons
registered in `uiHits` like the others: **Autofire**, **Autospin**, **Override** and **Reverse** flip the
same variables as their keys (the key handlers in `public/input.js` now call the same functions), the
dominator key (**Control**, **Drive** or **Leave**) sends packet 6 and shows only within reach of a
dominator or Mothership your team holds, or while you are in one, **Destruct** (only while
spawn-protected) asks for a second tap within three seconds, and **Full screen** calls
`requestFullscreen` and is hidden where the browser does not have it. Browsers only allow full screen
once a tap has ended, so that one button acts on `touchend`. The row stays clear of the bars at the
bottom; on a phone held upright it stands above the map, out of the left thumb's way. A touch
anywhere, the Play button included, now counts as a touch screen, so the buttons are there from the
first frame.

## Invite links

- `public/game.js`: before the first `connect`, an address ending in `#3` opens slot 3 (`#gallery` is
  still the gallery). A reload goes back to the slot the tab was in. While the address names a slot it
  follows the slot the tab is in, and a new `#N` typed into an open tab is followed from the start
  screen.
- **Copy invite link** on the start screen copies the site's address plus `#` and the slot number.
  Copying needs HTTPS or localhost; elsewhere the link is shown, selected, to copy by hand.
- `public/index.html`: the developer code box is behind a small **server owner** link under Play.

## Drone repel

Right-click (or Shift) already pushed a drone class's drones away from the cursor. In arras it does so
even while the fire button is held or autofire is on; here attract used to win, so a drone class with
autofire on could not repel at all. Repel now wins (`Room::thinkDrone`). Desktop players with a drone
class see a hint for it.

## Checked

- `make` with `-Wall -Wextra`: no warnings. `--selftest` has two new lines. `keep the tank`: a reload
  brings back the same tank, which stood still, fired nothing and could be damaged while it waited; a
  copy of the tab takes over and the first tab is sent back; a token of the wrong length is ignored;
  closing the tab removes the tank after 60 s and keeps its score; a tank destroyed while away counts
  as a kill and its score is kept; the start screen keeps the score; a dominator is let go first;
  waiting tanks fill the player limit; a new game forgets them; a page without a token behaves as
  before. `drone repel`: an Overseer's drones go to the cursor on click, away on right-click, still away
  with both held, and back on click. The malformed-input check now starts its unknown opcodes at 12.
- `make test-client` (Node 22): unchanged, ok.
- In headless Chrome against a running server: the invite link opens its slot and is copied; the
  server owner link; a reload returns to the same tank without pressing Play; a copied tab makes its
  own token and the first keeps its tank; without `BroadcastChannel` the copy takes over and the first
  tab is told; a closed tab's tank shows as `away` and is gone after a minute. With touch emulation at
  800×380, 390×760 and 1024×768: the row folds out beside Chat, every switch flips, Destruct needs two
  taps, full screen goes on and off, and the left thumb steers the Mothership while the right aims it
  with the row open. Not tried on a real phone.

# Tests: one shared helper, smaller groups, and the parts that were never checked

The game plays exactly as before, and the protocol stays 10. `--selftest` is reorganised and
covers more: malformed packets, the network layer, the command line. There is also a new, optional
check of the browser's packet reader.

## The refactor (no change in behaviour)

- `src/tests.cpp` has a `TestEnv` struct holding what every check used to write again for itself:
  `fail`, `wire`, `join`, `spawn`, `tankOf`, `input`, `become`, `upgrade`, `spend`, `sand`,
  `clearFood`, `drones`, `count`, and the inbox of text messages. `rulesTest`, `snapshotTest`,
  `protectionTest` and `devCodeTest` use it.
- `modesTest` (1,279 lines) is six functions called from `selfTest`: `testCoreAndDrones`,
  `testDominationAndBots`, `testArenaModes`, `testSiege`, `testMothershipBrEndless` and
  `testSandboxAndIdle`. A few sections moved to the group they belong to: the dominator key in
  Domination, Mothership seats, and a Tag tag kept through a page reload.
- Checked: all 258 checks are still there. `--selftest 1500` prints the same lines (timings aside)
  and exits 0, before and after.
- Each group now has its own inbox. The old one was shared by all of `modesTest` and keyed by the
  addresses of `Client` objects on the stack, so text from one section could show up in a later one.

## New checks in --selftest

| Line | What it checks |
| --- | --- |
| `malformed input` | `Room::onMessage` given truncated packets, unknown opcodes 11 to 255, NaN and infinite aims and Sandbox positions, class ids past the end (also for developers), stat ids past the end, a 1 MB chat line, a 100 KB name, a 200 KB developer code, and Sandbox arguments past their ends. Then 12,000 random packets in Sandbox, Domination, Mothership and Tag, after which every entity must be finite and in range. Throughout, every text frame is checked to be strict JSON in valid UTF-8, and every snapshot is decoded the way `net.js` does it |
| `network` | A real `net::Server` on a free local port (`Server::port()` is new). 33 ways out of the public folder (`..`, encoded, backslashes, absolute paths, folders); methods other than GET; pipelining; a 1 MB request head; slow requests; the WebSocket handshake (RFC 6455 accept key, header case, a missing key); frames that arrive split, that use every length form, pings, close, continuation and reserved opcodes; unmasked, too long and 2^63-byte frames; `maxMsgsPerSec`, `--max-per-ip`, sockets per address, `maxConns` (players are never evicted), idle WebSockets, and `--trust-proxy` |
| `command line` | `parseSlots`: separators, case, spaces, empty and unknown names, the 12-slot limit. Every number option: its bounds, numbers that overflow an int, and text that is not a number. `--mutations` with nan and inf, `--bot-level`, and `--dev-code` from 7 to 100,000 characters |

The options moved from `main()` to `src/cli.cpp` (`parseOptions`, `parseSlots`, `parseMode`,
`printUsage`), so they can be tested without starting a server. Messages and exit codes are unchanged.

## Two small fixes the new checks found

- **`--mutations nan`** went straight through `std::clamp` and stored NaN. Arenas treated it as 0;
  now the option is 0, like any other value that is not a number.
- **Number options that overflow an int** were read with `atoi`, which is undefined there. On Linux
  `--bots 2147483648` gave 0 bots and `--port 4294967295` gave port 1. They now go to the top of
  their range, the same on every platform.

## Known and left as it is

- The server does not join fragmented WebSocket messages. A first fragment (FIN not set) is
  handed on as a whole message, and continuation frames are dropped. Browsers never split messages
  this small, so the game is not affected, and the self-test only checks that continuation frames
  are never handed on and that reading stays in step afterwards.

## Client check (optional)

`tests/net_sync.js` (run it with `make test-client`; needs Node 22) starts the server and loads the
real `public/net.js` with stand-ins for the page. net.js's own `connect`, `sendSpawn`, `sendInput`,
`sendUpgrade` and `sendSkill` play in five modes. For every snapshot it checks that `onUpdate` read
exactly the bytes it was sent and that no short record named an unknown object. It also checks the
objects themselves, and that upgrades and skill points sent by net.js come back. The workflow runs it
on Linux. When `net.js` and `Room::writeSnapshot` are one field apart, or `PROTO` differs, it fails.

## Checked

`make` with `-Wall -Wextra`, g++ and clang: no warnings. Also built for Windows with MinGW.
`make test` passes, and so does the whole self-test under AddressSanitizer and UBSan, fuzzing
included. 22 bugs were planted one at a time in `session.cpp`, `sandbox.cpp`, `util.hpp`, `net.cpp`
and `cli.cpp`. The new checks caught 21: one of them made the self-test crash, which fails the build
too. The one that got through is an off-by-one at `S_COUNT`, which the class's stat mask already
blocks. Four planted mismatches in `net.js` were all caught by the client check.

## Documentation

- `README.md`: the source tour lists `cli.*`, `tests_net.cpp` and `tests/net_sync.js`; the "Tested
  on" table has a row for the client check.
- `docs/DEVELOPING.md`: the self-test row names the three new groups, `make test-client` has a row
  of its own, the Actions description mentions the client check, and the upload step's file count
  is 45.
- `workflow_and_ai_declaration.md` and `Workflow And AI Declaration.docx`: the test overhaul is
  recorded as human work, and the pre-release network section says what `--selftest` now covers.
- `Polyrift User Manual.docx`: file tables, line numbers, the options and developer-code sections,
  the mode recipe and the error table follow `cli.cpp` and the new `tests.cpp`. Changing a default
  option, the default slots or the developer code in the code now also needs one line of
  `testCommandLine` changed (chapter 10 and 11 say which).

---

# The big files split

The four longest source files are now split by topic. No code changed: every function, constant
and comment moved as it was, and the server's behaviour is the same, line for line (below). The
protocol stays 10.

## Where things are now

| Was | Now |
| --- | --- |
| `src/room.cpp` (3,304 lines) | `room.cpp` the arena itself: setup for a mode, the entity list, the tick loop, mode logic, closing and restart |
| | `map.cpp` maze and Siege maps (`SIEGE_LAYOUTS`), walls, line of sight, teams, bases, dominators, protectors |
| | `combat.cpp` spatial grid, tank, projectile and drone ticks, guns, turrets, collisions, damage, movement, reaping; the base stats and the regeneration constants |
| | `spawning.cpp` tanks, levels, score and stats, polygons and their growth, bot and polygon populations, `onTankDeath` |
| | `rush.cpp` the bosses that visit every arena, Boss Rush and Endless Boss Rush, sanctuaries |
| | `sandbox.cpp` the Sandbox commands, the host, pruning |
| | `session.cpp` joining and leaving, `onMessage`, the dominator key, idle players, the developer-code guard |
| | `room_internal.hpp` the bot names, the boss table (`BOSS_KINDS`) and `skillPointsAt`, which several of those files share |
| `src/main.cpp` (2,544 lines) | `main.cpp` options and the server loop (301 lines); `tests.cpp` and `tests.hpp` every self-test check, `selfTest` and `simulate` (`parseMode` stays in `main.cpp` and is declared in `tests.hpp`) |
| `src/defs.cpp` (1,329 lines) | `defs.cpp` skills, polygons, mutations; `defs_tanks.cpp` the 128 playable classes, projectile guns, `classify()` and the upgrade tree; `defs_bosses.cpp` every other class (`addComputerTanks`); `defs_build.hpp` the gun builder and gun templates they share |
| `public/game.js` (2,049 lines) | `game.js` shared state and start-up; `net.js` connection and packets; `render.js` colours, drawing, `frame()`; `hud.js` minimap, leaderboard, upgrade bar, class picker, skill panel, banners, Sandbox panel; `input.js` keys, mouse, touch, bindings, start screen, Controls panel |
| `CHANGES.md` (1,504 lines) | this file, and `docs/CHANGES_ARCHIVE.md` for everything from before protocol 10 |

`CMakeLists.txt` and `Makefile` pick up every `src/*.cpp`, so neither changed. `public/index.html`
loads the five scripts in order.

## Worth knowing

- **The client is five plain scripts sharing one scope**, not modules: what was inside one function
  is now at the top level of each file, so every file sees every other file's names, as before.
  While a file loads it may only use what it or an earlier file defines. That is why the timers,
  the connection and the first frame now start on `DOMContentLoaded` (the bottom of `game.js`)
  instead of where they used to sit in the file.
- **The class order is unchanged.** A class's index is its place in `TANKS`, so `buildTankDefs`
  (`defs_tanks.cpp`) still creates every projectile gun first, then the playable classes, then
  calls `addComputerTanks` (`defs_bosses.cpp`), then links the tree.

## Checked

- `make` and the CMake build with `-Wall -Wextra`, and clang: no warnings.
- `--selftest 1500` prints exactly what it printed before the split, apart from the timing lines
  (it is deterministic), and `--sim ffa 1 --seed 3` matches too.
- Every line of the four old files appears exactly once in the new ones (apart from the file
  headers, includes and the client's start-up block, which was re-indented).
- The client in headless Chrome against the new server: start screen, the Controls panel, playing
  (moving, shooting, levelling up, a skill point, the latency readout), the class picker, chat and
  the `#gallery` page, with no error in the console. The same run against the old server for
  comparison.

Not checked: Windows and macOS (nothing here is platform-specific), Safari and Firefox.

---

# Boss Rush: the bosses arrive in four guarded corners

In Boss Rush and Endless Boss Rush every boss now arrives in a corner of the map, and each corner
is guarded by an Anti-Tank Machine Gun the size of a Base Protector, so a boss can no longer be
camped where it appears. No other mode changed: bot-only games of the other thirteen modes match
the build before, line for line. The binary packets are unchanged (protocol 10). The message a
browser gets when it joins has one more number for each base; a page from the build before ignores
it.

## What changed

- **The four corners are the bosses' bases.** Each is a square 756 units across, the same size as a
  base in 4 Teams, and works as a team's base does: a tank that enters burns, and shots, traps and
  drones fired into it are removed. They are drawn in the elite bosses' pink, on the ground and on
  the minimap.
- **Every boss arrives inside one.** A wave is dealt round the four corners in turn, starting at a
  random one. Before, each boss appeared at a random point along one of the four edges, 200 units
  in, where anybody could be waiting. A boss walks out of its corner by itself, towards the nearest
  sanctuary, as before.
- **An Anti-Tank Machine Gun guards each corner.** It stands in the middle of the base, as a Base
  Protector does in a team's, has the same radius (46), cannot be damaged, and is on Team Polygon
  with the bosses, so it only ever shoots the players. Its sixteen turrets open fire on any tank
  within 921 units of the gun. That ground is shaded in a paler pink round the corner, so the
  limit can be seen. The gun is at the class's full strength: a level 45 tank that steps in 600 to
  900 units from the gun and stays is destroyed 1.5 to 2.1 seconds later, and one with Max Health
  at 9 lasts 1.9 to 2.5 seconds. Nothing shoots a tank that stays off the shaded ground.
- **Bots stay clear.** A bot keeps 250 units outside the guns' reach and waits there for the bosses
  to come out.
- **The class is smaller.** The Anti-Tank Machine Gun is now the size of a Base Protector for a
  developer who drives it too: radius 46 at level 45, where it was 92. Its turrets, barrels and
  firepower are the same; they are drawn to the smaller scale.

## Where

| What | File |
| --- | --- |
| The corner bases (team `TEAM_BOSS`) | `Room::setupTeams`, `src/room.cpp` |
| The gun in each, and how far it reaches (`Base::reach`) | `Room::setupProtectors`, `src/room.cpp`; `struct Base`, `src/room.hpp` |
| Where a wave arrives | the `corner` lambda in `Room::spawnWave`, `src/room.cpp` |
| The death screen's "the bosses' base" | `Room::integrate`, `src/room.cpp` |
| Bosses are not turned away from their own base; bots stay clear of the guns | `Room::bossThink`, `Room::botThink`, `src/ai.cpp` |
| The base's colour and the reach, sent to the browser | `Room::sendInit`, `src/proto.cpp` |
| The paler ground; the line under the Boss Rush button | `frame` and `MODE_INFO`, `public/game.js` |
| The class's size | the "Anti-Tank Machine Gun" block, `src/defs.cpp` |
| The self-test | the last block of `rulesTest`, `src/main.cpp` |

`src/main.cpp` is 48 lines longer (the new test). Every other source file has the number of lines
it had, so the line numbers the manual quotes for them still hold; the manual's numbers for
`main.cpp` were moved on.

## Checked

- **Self-test** (`--selftest 3000` and `20000`): passes. Its new block checks that four Anti-Tank
  Machine Guns of radius 46 that cannot be damaged stand in the corners, that a tank 1,000 units
  from one is left alone and one 700 units from it is destroyed within six seconds, and that every
  boss of the first wave is inside a corner when it arrives. Each of the three checks fails when
  the rule it covers is taken out.
- **Six bot-only games of Boss Rush, an hour each** (`--sim rush 60 --seed 1` to `6`), against the
  build before. The bots win all six in both. They clear the 20 waves in 34:28 on average (27:10
  to 40:37); before, 32:27 (30:05 to 38:32). Over the six games the guns destroyed five bots, and
  no bot burned in a corner.
- **How soon a boss is first hurt**, in the same games. Before, the quickest hit landed 0.0 to 0.5
  seconds after the boss appeared. Now no boss is hurt in its first 2.5 seconds, and the median
  boss walks for 17 seconds before anything hits it (13 before).
- **Endless Boss Rush**, 90 minutes, two seeds: the bots are on waves 45 and 39 when time is up
  (before: on wave 38, and lost at wave 37).
- **The other thirteen modes** (`--sim MODE 12 --seed 3`): the same games as the build before.
- **Build and memory:** no warnings with `-Wall -Wextra`; the CMake build works; the self-test and
  bot games of both Boss Rush modes run clean under the address and undefined-behaviour sanitizers.
- **In Chrome:** Boss Rush played beside a corner (the shading, a boss walking out, being shot,
  the death screen naming the Anti-Tank Machine Gun), the smaller class driven as a developer in
  the Sandbox, and 2 Teams, 4 Teams, Boss Rush and the Sandbox joined at desktop and phone size.
  No page errors.

## Worth knowing

- The corners keep a boss safe where it arrives, not all the way to the fight. Once it has walked
  out of the dark square it can be hit from outside the paler ground, and the bots do that: about
  half the bosses were first hurt while still under the guns' cover.
- The guns' bullets fly on past their reach when they miss, like any bullet, so a tank standing
  behind one that is being shot at can be hit.
- All the bosses now come from the corners, so no wave arrives half-way along an edge any more.
- To change how far the guns reach, change the turret range or `fov` of the class in `defs.cpp`;
  the shading and the bots follow. A developer who drives the class gets the same reach.

# Decorative barrels on turrets no longer fire, and six bosses reload faster

A fix to one rule and a small buff to the six bosses it weakened. The packets are unchanged
(protocol 10) and no source file gained or lost a line. Bot-only games that one of the six bosses
takes part in no longer match the build before; the others do, line for line.

## What was wrong

`G_DECOR` is "drawn but never fires", and for a tank's own barrels that was true
(`Room::updateGuns` skips them). `Room::updateTurrets` did not skip them: a decorative sleeve on
a turret launched a small drone every reload (0.6 seconds), which chased the nearest enemy for two
seconds. Six bosses have such sleeves and gave off a stream of drones nobody designed: Elite
Skimmer (3 sleeves), Nest Guardian (1), Ezekiel (5), Zaphkiel (12), Nyx (7) and Napoleon (5).

## The fix

One line of `Room::updateTurrets` (`src/room.cpp`): a turret's `G_DECOR` barrel is never fired. The
Anti-Tank Machine Gun's sleeves had been given a reload that never comes round to get past this;
that is gone, and they are plain `G_DECOR` barrels now.

## The buff

Those drones did real damage to anything that stood still: between a tenth and two fifths of what
the boss dealt. To make up for it, the launchers that wear the sleeves reload faster. Nothing else
about the bosses changed: not their health, not their other weapons, not what a missile does.

| Boss | Launcher | Reload before | Now |
| --- | --- | --- | --- |
| Elite Skimmer, Ezekiel | skimmer missiles (`skimmerTurret`) | 2.6 | 2.0 |
| Nest Guardian | the twister launcher on top | 2.4 | 1.9 |
| Zaphkiel | the ring of skimmer launchers | 2.4 | 1.8 |
| Zaphkiel | the twister launchers in the middle | 2.8 | 2.1 |
| Nyx | the ring of rocket launchers | 2.6 | 1.8 |
| Napoleon | the launchers of blocks with a turret | 3.6 | 2.8 |

The reloads were chosen by measuring. One tank that does not fight back and cannot die is put 420
units from the boss, and the damage it takes in a minute is counted, once standing still and once
circling the boss at 6 units a tick. Damage a second, standing / circling:

| Boss | Build before | Fixed, no buff | Fixed and buffed |
| --- | --- | --- | --- |
| Elite Skimmer | 67 / 9 | 40 / 8 | 54 / 10 |
| Nest Guardian | 119 / 83 | 106 / 84 | 114 / 87 |
| Ezekiel | 116 / 13 | 73 / 13 | 95 / 17 |
| Zaphkiel | 412 / 174 | 322 / 171 | 375 / 186 |
| Nyx | 166 / 102 | 117 / 102 | 152 / 106 |
| Napoleon | 264 / 142 | 221 / 144 | 256 / 145 |

So each boss now does a little less than it did to a tank that stands still (80 to 97%) and a
little more to one that keeps moving (103 to 130%); the two together come to between 98 and 106%
of the build before. The drones only reached about 500 units, and missiles reach farther, so the
balance also shifts with range: at 250 units a standing tank takes 81 to 95% of what it did, at
650 units 107 to 141%. Three bosses without sleeves (Elite Gunner, Freyja, Julius) measure the
same to the decimal before and after.

Six bot-only games of Boss Rush, an hour each (`--sim rush 60 --seed 1` to `6`): the bots first
clear all twenty waves after 32:32 on average in the build before and after 32:27 now.

## Files changed

`src/room.cpp` (one line), `src/defs.cpp` (six reloads, and the Anti-Tank Machine Gun's sleeve),
`CHANGES.md`.

## Checked

- Built with `make` (`-Wall -Wextra`): no warnings. `--selftest 1500` and `--selftest 3000` pass,
  the first also under the address and undefined-behaviour sanitizers.
- `--sim MODE 12 --seed 3` for all fifteen modes. Ten are identical to the build before (Maze,
  2 Teams, 4 Teams, Domination, Maze Domination, Siege, Capture the Flag, Battle Royale, King of
  the Hill, Sandbox). Five differ, as they must: an Elite Skimmer visits in Free For All, Tag and
  Mothership, and Boss Rush and Endless have Zaphkiel and Nyx.
- The measurements above were made with a scripted test that is not kept in the self-test (it
  would move every line number of `main.cpp` that the manual quotes). It also counts the drones
  that belong to no hatch: none for five of the six bosses now, and for Napoleon only those of its
  swarm launchers.
- The Anti-Tank Machine Gun's own test (the section below) passes without the workaround: its
  sleeves fire nothing.

Not checked: the buff was measured against a scripted tank and against bots, not played by
people. The user manual needed no change: it already says a `G_DECOR` barrel never fires, which is
now true on turrets too, and it quotes none of these reloads.

Worth knowing, and not changed: a turret leads its target and follows a player's cursor by its
**first** barrel. On these six bosses the first barrel is the sleeve, so their launchers lead a
moving target as if the missile flew at bullet speed 1 (theirs is 0.45 to 1.2). Putting the sleeve
after the launcher in each list would change how well they aim, so it was left alone.


# The Anti-Tank Machine Gun: a ring of sixteen auto-turrets

One developer-only class, redrawn and rearmed after a reference picture
(`Anti-Tank_Machine_Gun_no_front_barrels.png`). Nothing else in the game changed: the packets are
unchanged (protocol 10), and `--sim` prints the same bot-only games as the build before in all
fifteen modes, line for line. No source file gained or lost a line, so every line number in the
user manual still points at the same thing.

## What it looks like now

- **No barrel of its own.** The three front barrels and their sleeve are gone.
- **A dark octagon** under the round body, flat side to the front, 1.48 body radii out to its
  corners. It turns with the tank, so the turrets always sit in the same places on it. (A
  dominator's hexagon, which this class used to borrow, does not turn.)
- **Sixteen auto-turrets** in a ring, one every 22.5 degrees, 1.16 body radii from the centre: on
  the rim of the body, over the octagon. Each has a radius of 0.154 body radii and carries a
  small copy of the old gun: three thin barrels, the middle one longer, with a sleeve over their
  feet.
- **A bigger body:** `t.size` went from 1.7 to 3.0, a radius of 92 at level 45 where it was 52 (a
  celestial driven by a developer is the same size). At the old size a turret's radius was 8
  units and a barrel was 3.3 wide inside an outline 2.7 thick, so the ring was sixteen grey blobs.
  This is the one change that is not about looks alone: it is one number to put back.

Every proportion was measured off the picture. Drawn by the game's own `drawTank` at the picture's
size, 0.14% of the pixels differ from it by more than a shade (the picture's outlines are a little
softer).

## What it does now

The turrets are ordinary auto-turrets, so the class plays like a very large Auto-5:

- **By themselves** they shoot the nearest enemy tank within 868 units, or a polygon when there is
  no tank. Each turns up to 90 degrees to either side of where it is mounted, so about seven of
  the sixteen can bear on any one target.
- **While fire is held** the turrets that can turn far enough shoot where the player points (seven
  of them, for a point straight ahead); the others carry on by themselves.
- **Override (R)** makes all of them wait: nothing fires unless fire is held.
- **It still cannot be damaged** (`t.godmode`), moves at 0.9 and sees 1.4 times as far as a Basic.

| | Before | Now |
| --- | --- | --- |
| Barrels | 3, on the tank | 48, three on each of 16 turrets |
| Reload of one barrel | 0.22 | 1.5 |
| Bullet speed, damage, health, lifetime | 1.9, 2.4, 3.5, 1.4 | the same |
| Bullet radius at level 45 | 8.4 | 5.8 |
| Bullets a second at one point (no Reload points) | 23 | 23 (seven turrets) |
| Bullets a second with every turret firing | 23 | 53 |
| Body radius at level 45 | 52 | 92 |

So pointed at one spot it fires as fast as it did, with smaller bullets; what is new is that it
covers every side at once. In a field of polygons with nothing pressed it keeps about 110 bullets
in the air (134 at most in 40 seconds).

## Decorative barrels on turrets

When this class was drawn, a decorative barrel on a turret still fired (the section above), so its
sleeves were given a reload that never comes round. That rule has since been fixed and the
workaround removed: the sleeves are plain `G_DECOR` barrels.

## Where

| What | Where |
| --- | --- |
| The class: its turrets, their barrels, size | the "Anti-Tank Machine Gun" block, `src/defs.cpp` |
| The new body shape, `SH_FORT` (21) | `BodyShape`, `src/defs.hpp` |
| The octagon | `drawTank`, `public/game.js` |
| How far the name is drawn above it | `BODY[21]`, `public/game.js` (no sides: the body stays round) |
| Its size in the class picker and the gallery | `drawTree` and `drawGallery`, `public/game.js` |

`SH_FORT` is an ordinary class setting: give it to another class and it gets the same octagon.

## Files changed

`src/defs.cpp`, `src/defs.hpp`, `public/game.js`, `README.md`, `docs/DEVELOPING.md`, `CHANGES.md`,
and `Polyrift-User-Manual.docx` beside the `polyrift` folder (three passages: the `t.shape` row of
the class settings, what the developer code unlocks, and the glossary entry).

## Checked

- Built with `make` (`-Wall -Wextra`) and with CMake the way the GitHub recipe does: no warnings.
  `--selftest 1500` and `--selftest 3000` pass, also under the address and undefined-behaviour
  sanitizers. Their statistics lines differ from the build before, because the self-test's
  developer drives every class for a moment, this one included; every check passes.
- `--sim MODE 12 --seed 3` for all fifteen modes: identical to the build before, apart from the
  line that says how long it took.
- A scripted test on the server, not kept in the self-test (it would move every line number of
  `main.cpp` that the manual quotes). A level-45 Twin with full Max Health, 600 units away, is
  found by seven turrets and destroyed in 55 ticks with nothing pressed; with nothing in range all
  sixteen go back to rest and no bullet is left; with fire held seven point at the cursor; with
  override on nothing fires; four seconds of a Twin's bullets (12 contacts) leave its health at 188
  of 188; and at no time is there a drone.
- In Chrome, on a running server: unlocked with the code, picked from the T menu by clicking it,
  then idle, firing, with override on and driving about, in the Sandbox and in a Maze. No page
  errors; the screenshots show the octagon, the ring, and turrets tracking polygons.

Not checked: it was not played by a person, and not seen on a phone. At a body radius of 92 it
fits between two walls of a maze (a cell is 200 across) with 8 units to spare each side, and its
octagon is drawn over them.


# The developer code: no default, and a lock-out that only hits the guesser

One part of the third pre-release check, changed on its own. The packets are unchanged (protocol
10; the `dev` reply gained two optional fields), and `--sim` prints the same bot-only games as the
build before.

## What was wrong

- A server started without `--dev-code` used the code `1234`, which is printed in this public
  repository. Anybody could become a developer on such a server and close every arena.
- Wrong codes were counted for the whole server: twenty of them within ten minutes, from anybody,
  locked developer login for ten minutes **for everybody**. A stranger could keep the owner out
  for as long as they liked by sending a wrong code every thirty seconds.

## What it does now

- **No default code.** Without `--dev-code` (or with `--dev-code off`) nobody can become a
  developer, and the start screen answers "This server has no developer code."
- **A minimum length.** The code must be 8 to 64 characters (`DEV_CODE_MIN`, `DEV_CODE_MAX` in
  `room.hpp`). The server prints why and does not start with a shorter one.
- **Wrong codes are counted per address** (the table at the top of `room.cpp`). Five within ten
  minutes (`DEV_TRIES`, `DEV_WINDOW`) lock that address out for ten minutes (`DEV_LOCK`); while it
  is locked not even the right code is accepted from it. Nobody else notices.
- **Repeat offenders wait longer.** Each further lock-out of the same address is twice as long, up
  to six hours (`DEV_LOCK_MAX`). A day without a wrong code (`DEV_FORGET`) or one right code wipes
  the slate.
- **One code a second per connection** (`DEV_PAUSE`). A code sent sooner is not looked at and not
  counted.
- **The server-wide lock is gone.** With eight characters or more, guessing is hopeless at five
  tries per address per ten minutes, even from thousands of addresses. The table holds at most
  4,096 addresses (`DEV_TABLE`); when it is full the stalest entry makes way.
- **The start screen says what happened**: no code on this server, wrong code, too fast, or locked
  out and for how long. A click on **Unlock** always sends the code; pressing Play still sends it
  only once.
- **Start-up tells you where you stand**: "Developer tank: off" or "on", and with a code but
  without `--trust-proxy` a reminder that behind a reverse proxy every player shares the proxy's
  address.

## If you are updating a server

- You started it **without** `--dev-code` and used `1234`: add `--dev-code` with a code of 8
  characters or more, or you no longer have a Developer tank.
- You started it with a code **shorter than 8 characters**: it will not start until you pick a
  longer one.
- You run it **behind a proxy**: make sure `--trust-proxy` is on, otherwise one address (the
  proxy's) stands for all players.

## Files changed

`src/room.cpp` (the guard and `case 5` of `onMessage`), `src/room.hpp`, `src/main.cpp` (the
option, the start-up lines, a new self-test `devCodeTest`), `public/game.js` (the messages),
`README.md`, `docs/HOSTING.md`, `docs/DEVELOPING.md`.

## Checked

`./polyrift --selftest 1500` has a new line, "developer code: ok": no code means nobody gets in;
five wrong codes lock out one address, a second connection from it included, while another address
gets in; a code sent within a second is not looked at; the second lock-out lasts twenty minutes;
slow typing mistakes do not add up; and with 6,000 addresses guessing the table stays at 4,096
and the owner still gets in.


# Five glitches from the second check

Five smaller things the second pre-release check found, each with a check of its own in the
self-test. The packets are unchanged (protocol 10), and `--sim` prints the same bot-only games as
the build before for FFA, Tag, Domination and Mothership, line for line.

## 1. H picked a class instead of taking the seat

The dominator key was **H**, which is also the fourth upgrade key, and upgrades come first: with four
or more upgrade boxes showing (nearly every fresh tank) a player who pressed H to drive the
Mothership or sit in a dominator was given the fourth class instead. The dominator key is now
**F** by default. F is otherwise only used in the Sandbox ("spawn shape"), and the Sandbox has
nothing to sit in, so the two never meet; the Controls panel no longer flags that pair as a clash.
H is "upgrade 4" and nothing else. The server's two lines that said "Press H to leave it" now say
"Press the same key again", since the key can be rebound. A browser that had saved the old
default (H for both) moves to F by itself.

## 2. The idle warning came every second with a short idle time

With `--idle-seconds` under 30 the warning ("Are you still there?") was due the moment a player
did anything, so it was sent again after every key press. It now never comes before half the idle
time is up: 30 seconds before the end, or at the half-way point, whichever is later.

## 3. Reloading the page undid a tag

A tagged player who reloaded the page was a new connection and was dealt the smallest team. A
Tag arena now remembers, by address, the team of every player who leaves (or is sent back to the
start screen for idling) for five minutes (`TAG_REMEMBER`); coming back in that time puts them
on that team again, unless it has lost everyone and is out. There are no accounts, so two players
behind one router are one address: the next of them to join takes the remembered place.

## 4. A message stayed on the start screen

"You were away for a while..." (and "This arena is full" and the like) stayed on the start
screen after the player was back in the game, to show again the next time the menu opened. The
status line is now cleared when the tank spawns.

## 5. The Sandbox host could flick the arena on and off

- The host's two switches for everybody, "Clear shapes / Shapes back" and "Bot skill", each work
  once in ten seconds (`SAND_SWITCH`). Sooner than that the host is told how long is left.
- The polygons players spawn with the panel are shared out like the bosses and bots: with two
  players each can have 350 of the 700 on the map (`SAND_POLYGONS`), so nobody fills the map alone.
- Unchanged: the host can still send away other players' bosses and remove their bots. Someone
  has to be able to tidy up. On a public server where that matters, leave `sandbox` out of `--slots`.

## Where

| What | Where |
| --- | --- |
| The dominator key | `DEFAULT_BINDS` and the keyboard handler, `public/game.js` |
| When the idle warning comes | `Room::idleLogic`, `src/room.cpp` |
| Tag's memory | `Room::tagRemember`, `Room::tagRecall`, `src/modes.cpp`; `TAG_REMEMBER`, `src/room.hpp`; `Client::addr`, set in `src/main.cpp` |
| The start screen's status line | `onUpdate`, `public/game.js` |
| The host's switches, the polygon share | `Room::sandboxCommand`, `src/room.cpp`; `SAND_SWITCH`, `SAND_POLYGONS`, `src/room.hpp`; `Entity::sandBy` |

# Five fixes from the pre-release check

Five things the check before release found, each now with a check of its own in the self-test.
Nothing else in the game changed: `--sim` prints the same bot-only games as the build before for
FFA, Domination, Siege and Mothership, line for line. The packets are unchanged, so the protocol
number stays 10; the once-a-second `lb` message has one more field in the Sandbox (`sand`), which
an older page simply ignores.

## 1. The dominator key was a free repair and a trip home

Pressing **H** twice put a tank at full health and shield in its base with spawn protection, from
anywhere on the map: there was no range limit, and the only condition was five seconds without
damage. Now:

- **Range.** The key only works within 700 units of a dominator or Mothership of the player's team.
  Farther away it answers "Get closer to...".
- **The tank comes back as it left.** The same health and shield (as parts of the maximum), no spawn
  protection, and in the same place: where it was put away for a dominator, beside the ship for a
  Mothership (which moves).
- **A cooldown.** After leaving a seat, or being thrown out of one, the key rests for ten seconds.

## 2. One player could lose Mothership mode for the whole team

A player at the helm could drive the Mothership across the map into the enemy, and nobody could
take the seat back. Now:

- **A leash.** A player steers the Mothership within 850 units of its post, the same limit the
  computer keeps (`MOTHER_LEASH`). Past it the steering that leads away is dropped and the ship is
  pulled back; its driver is told why.
- **A hand-over.** A team-mate who presses H beside an occupied seat takes it over once its driver
  has had it for 60 seconds; before that they are told how long is left. The driver gets their own
  tank back. This applies to dominators too, when every one in reach is taken.

## 3. Skill points were lost after levelling in a seat

A tank that gained levels from the score it earned while driving came back with the unspent points
it had before: a level-30 tank that reached level 45 in the seat had 29 points instead of 42, for
the rest of that life. `Room::releaseDominator` now works out what is left to spend from the tank's
level and what it has spent.

## 4. The Sandbox: announcements and other players' things

Every Sandbox command that was announced went to everyone, three times a second, with the
player's name in it: a way to flood the screen, and to talk on a server started with `--no-chat`.
And any player could clear the map, send away bosses someone else had summoned and remove their
bots. Now:

- **Announcements.** One player's commands are announced to everyone at most once in five seconds
  (`SAND_SAY`); in between only that player is told.
- **A host.** The player who has been playing in the Sandbox longest is its host, and only the host
  can clear the map, switch the natural polygons or change the bots' skill. When the host leaves or
  goes idle the next player takes over and everyone is told. The panel shows "Sandbox · host".
- **Your own bosses and bots.** "Bosses away" sends away the bosses you summoned, and "Bot −"
  removes the last bot you added. The host can remove any; so can anyone a boss or bot whose
  player has left.
- **Shares.** With several players in the Sandbox the six bosses and twelve bots are shared out
  (two players: three bosses and six bots each), so nobody takes every place.

## 5. Idle players were never removed

The browser keeps its connection alive by itself, so a player who walked away stayed in the game:
a tank in the base, a place on a team, a bot kept out, and in Tag a team that could not be finished
off while its last member sat on the death screen. Now a player who touches no key or button for
three minutes is warned ("Are you still there?"), and thirty seconds later is sent back to the
start screen. On the death screen it takes a minute and a half, and no warning. They stay connected
as spectators and can press Play again.

- A keep-alive, a latency probe and an input that repeats the keys of the one before do not count
  as doing something. The aim alone does not either, because autospin moves it with nobody there.
- Waiting where there is no way back in (the arena is closing, a Battle Royale is under way, every
  sanctuary is down, a Siege respawn wave) is not idling.
- `--idle-seconds N` sets the time; `0` switches it off.

## The numbers, and where they are

| What | Value | Where |
| --- | --- | --- |
| Reach of the dominator key | 700 | `SEAT_RANGE`, `src/room.hpp`; the rule is `Room::toggleDominator`, `src/room.cpp` |
| Cooldown after leaving a seat | 10 s | `SEAT_COOLDOWN` |
| A driver's turn before a team-mate can take over | 60 s | `SEAT_TURN` |
| How the tank comes back | as it left | `Room::releaseDominator`, `src/room.cpp` |
| The Mothership's leash | 850 | `MOTHER_LEASH`; `Room::motherLeash` and `Room::motherThink`, `src/modes.cpp` |
| Sandbox announcements | one in 5 s a player | `SAND_SAY`; `Room::sandSay` |
| Sandbox bosses and bots | 6 and 12, shared | `SAND_BOSSES`, `SAND_BOTS`; `Room::sandboxCommand` |
| The Sandbox host | longest-playing player | `Room::sandHost` |
| Idle time | 180 s (90 s on the death screen), warning 30 s before | `--idle-seconds`, `Room::idleDefault`, `IDLE_WARN`; `Room::idleLogic` and `Room::dropIdle` |
| What counts as doing something | any message but 1, 4 and 8; an input whose keys changed | the top of `Room::onMessage` |

## Files changed

`src/room.hpp`, `src/room.cpp`, `src/modes.cpp`, `src/proto.cpp`, `src/main.cpp` (the
`--idle-seconds` option and the new checks), `public/game.js` (the H hints, the Sandbox panel),
`README.md`, `docs/PLAYING.md`, `docs/HOSTING.md`, `docs/DEVELOPING.md`.

## Checked

- `--selftest 3000` passes, with new checks for the key's range, the tank coming back as it left
  and where, the cooldown, the skill points, the leash, the hand-over, the Sandbox host, each
  player's own bosses and bots, the announcements, and idle players alive and on the death screen.
  One older Siege check was adjusted: it pressed H from far away and now walks up to the gate first.
- The same self-test and two long runs of random messages pass under the address and
  undefined-behaviour sanitizers.
- On a running server over a real WebSocket: an idle player was warned and then sent back to the
  start screen, stayed connected and could press Play again; the Sandbox told the first player they
  were the host and refused the second player's "Clear shapes".
- Not checked: none of this was played in a browser by a person.

# A hosting figure corrected

No code changed: every file in `src` and `public` is the same as in the build before. Only
`docs/HOSTING.md` and this file did.

The hosting notes gave one figure for the bandwidth of a full arena: 12 to 31 KB/s for each of 38
players, 22 on average. That was measured in Free For All, where players spread out. In a team
mode with all 38 crowded round the bases and firing, each player is sent about 70 KB/s (71 in
Domination, 74 in 2 Teams; between 38 and 92 for a single player), because everyone has everyone
else's tanks and bullets in view. That is a worst case, about 20 Mbit/s for one arena, and it is
not new: the build before the Bastion Dominator measures the same. The notes now give both
figures, the range seen over several Free For All runs (22 to 28 on average), and 4 to 7 KB/s for
a visitor on the start screen.

# A fourth dominator: the Bastion

Domination and Maze Domination now have one dominator of each kind: Destroyer, Gunner, Trapper and
the new **Bastion**, which takes the place of the second Gunner. Nothing else in the game changed:
`--sim` prints the same games as the build before for FFA, Siege, 2 Teams and Boss Rush, line for
line. Siege gates are still only Gunners and Trappers.

## What it is

Each dominator asks something different of its attackers. The Gunner is beaten from far away, the
Destroyer by dodging, the Trapper by firepower. The Bastion is the one to fight **up close**.

- **A ring.** A dashed ring is drawn round it, 450 units out. A hit does only a tenth of its damage
  while the tank it came from is outside that ring. What counts is where the tank is when the hit
  lands, not where the bullet, drone or trap is, so a drone class has to come in as well. Ramming
  always counts in full.
- **A long, heavy shot.** One fast shell (2.2 times bullet speed, three times the damage and
  health of a Basic's bullet) every 0.9 seconds, reaching 1,120 units: as far as the Destroyer
  sees. Shooting back down its barrel from far away does little anyway, because its shells stop
  ordinary bullets they meet head-on.
- **A slow barrel.** It turns 0.018 radians a tick (about 31 degrees a second), where the other
  dominators turn 0.12. A tank circling inside the ring outruns it; a tank that stands still, or
  walks straight at it from far away, does not. The barrel is as slow for a player who takes
  control of it with H as it is for the computer.
- Health (1,800), size, self-repair and the score for capturing it are those of every dominator.

## The numbers, and where they are

| What | Value | Where |
| --- | --- | --- |
| Ring | 450 | `t.armourRing` in the "Bastion Dominator" block, `src/defs.cpp` |
| Damage from outside the ring | a tenth | `ARMOUR_FAR` in `src/room.hpp`; the rule is in `Room::hurt`, `src/room.cpp` |
| Barrel turn rate | 0.018 a tick | `t.aimTurn` in the same block; used in `domThink` (`src/ai.cpp`) and `thinkTank` (`src/room.cpp`) |
| Shell | speed 2.2, damage 3, health 3, reload 1.5 | the `GB(...)` line of the same block |
| Which kinds stand in Domination | one of each | `types[4]` in `Room::setupDominators`, `src/room.cpp` |
| Where bots fight it from | 0.6 of the ring (270) | `botThink`, `src/ai.cpp` |

`armourRing` and `aimTurn` are ordinary class settings (`TankDef` in `src/defs.hpp`): give them to
another dominator class and it behaves the same way. The ring's size travels to the browser with
the class list (`ar`), and `drawEntity` in `public/game.js` draws it. The snapshot is unchanged,
so the protocol number stays 10.

## What bots made of it

Bots only, so a guide and not a verdict. "Falls" counts every time a dominator ran out of health
(a capture or a knock back to neutral); "kills" the tanks it destroyed.

| 1,200 simulated minutes of Domination (4 seeds) | Games finished | Bastion | Destroyer | Gunner | Trapper |
| --- | --- | --- | --- | --- | --- |
| Before: falls | 8 | | 127 | 316 each | 382 |
| Now: falls | 12 | 366 | 126 | 308 | 363 |
| Before: kills | | | 1,306 | 553 each | 120 |
| Now: kills | | 521 | 1,399 | 531 | 125 |

In 900 minutes of Maze Domination (3 seeds) it fell 493 times, the Gunner 437, the Trapper 435 and
the Destroyer 246, and 24 games finished where 28 did before. So among bots it is about as hard to
take as a Gunner or a Trapper, and about as deadly as a Gunner. With a barrel turning at 0.012 it
fell a third more often than any other kind; at 0.024 a little less often than at 0.018.

## What was checked

- The self-test has a new check: every Domination has one dominator of each kind, a tank firing
  from inside the ring does full damage, the same tank from outside does a tenth, and the barrel
  turns no faster for a player who has taken control. Each rule was broken on purpose once to see
  the check fail.
- Built with `make` and with CMake the way the GitHub recipe does, with no compiler warnings;
  `--selftest 1500` and `--selftest 3000` pass, also under the address and undefined-behaviour
  sanitizers.
- In Chrome: the ring is drawn round a Bastion at the right size, and every mode plays with no
  page errors.
- Not checked: how people, rather than bots, fare against it.

## Files

`src/defs.hpp`, `src/defs.cpp`, `src/room.hpp`, `src/room.cpp`, `src/ai.cpp`, `src/proto.cpp`,
`src/main.cpp`, `public/game.js`, `README.md`, `docs/PLAYING.md`, `docs/DEVELOPING.md` (the number
of files in the upload is 23, not 24), `CHANGES.md`.

# A self-test check that failed by luck, and a corrected figure

No game code changed: the server that players connect to is the same, and `--sim` prints the same
games as the build before, line for line. One line of the self-test and one line of this file did.

## 1. "bots spend all 42 points" no longer depends on luck

The self-test lets bots play 70 seconds of Free For All at each difficulty, then looks at the bots
that are at level 45 and have been alive for 45 seconds. Every one of them must have spent all 42
skill points. It also demanded **at least five** such bots, and how many there are is luck: between
2 and 12, depending on how that short game happens to go.

So a change that broke no rule could turn the GitHub build red with
`RULE CHECK FAILED: bots spend all 42 points`. Adding a class or a polygon is enough, because it
changes which class a bot aims for or what it meets on the map. With no change at all, 13 of the 40
seeds from 33 to 72 gave fewer than five bots; the seed the test uses was simply one of the others.

The rule is still checked for every bot that qualifies. Only the count is relaxed: the check now
fails when there is no such bot at all (`bots < 1`, was `bots < 5`, in `modesTest()` in
`src/main.cpp`). None of those 40 seeds gives fewer than three.

## 2. A wrong number in this file

The section on smaller snapshots said that an object used to take 22 bytes on every tick, and a
tank 31 or more plus its name. The right figures are **26** and **35**: an id (4 bytes), kind,
shape, colour and flags (1 each), position, angle and size (16), health and shield (2); a tank
added its class, score, level, transparency and the length of its name (9). The savings in that
section were measured, not worked out from these figures, and are unchanged.

## What was checked

- Built with `make` and with CMake the way the GitHub recipe does; `--selftest 1500` and
  `--selftest 3000` pass.
- The self-test passes with each of the 40 seeds from 33 to 72 in place of the one it uses.
- A class, a missile class, a boss, a polygon, a skill and a mode were each added to a copy, as a
  user of the template would, and the self-test passes on every copy. Two of those copies (the
  polygon and the missile class) failed it before this change.
- `--sim` output is identical to the build before for the same seeds.

## Files

`src/main.cpp` (one line), `CHANGES.md`.

# Two start-up fixes: where the build recipe lives, and a checked PORT

No game code changed. `--sim` prints the same games as the build before, line for line.

## 1. The build recipe is inside the project folder

`.github/workflows/build.yml` tells GitHub how to build the game on Linux, macOS and Windows, run
the self-test and make the downloads. It used to sit *beside* the `polyrift` folder and ran every
step inside a `polyrift` subfolder. The README and both guides say the opposite: upload what is
inside `polyrift`, so that `README.md`, `src`, `public`, `docs` and `.github` are at the top of the
repository. Followed as written, the recipe was either never uploaded or failed at its first step.

Now `.github` is inside `polyrift` with the rest, and the recipe counts every path from the top
of the repository (four paths changed, the `working-directory: polyrift` default removed). The
README, `docs/DEVELOPING.md`, `docs/HOSTING.md` and the Dockerfile were already written for this
layout and did not need to change.

Checked: the recipe's own commands were run in order on a clean copy, as GitHub's Linux machine
would (configure, build, package, self-test, archive). All passed and `polyrift-linux-x64.tar.gz`
appeared where the upload step looks for it. Not checked: the macOS and Windows machines, which
only GitHub has. The first push is their test.

## 2. `PORT` is checked

The `PORT` environment variable was used as it came. `PORT=abc` or `0` became port 0, which makes
the system pick a port at random; `PORT=99999` wrapped round to 34463 and `PORT=-5` to 65531; and
the address printed at start-up was the wrong one each time (`http://localhost:0`, `:99999`, `:-5`).

Now `PORT` has to be a whole number from 1 to 65535. Anything else prints a warning that names the
value and the server uses 3000. An empty `PORT` counts as not set. `--port` on the command line
still wins, and then `PORT` is not looked at (no warning). `main` in `src/main.cpp`.

Checked by starting the server with each value and connecting: `abc`, `0`, `-5`, `99999`, `3.5` and
`80 80` warn and answer on 3000; `8124` and `8123` with a trailing space answer on those ports;
`PORT=abc` with `--port 8200` answers on 8200 without a warning.

---

# Spawn protection no longer covers a tank's drones

A spawn-protected tank cannot be hurt. Its drones could still fight: they were launched while the
protection lasted, picked their own targets, and could be steered with right-click, which did not
end the protection. A drone class could stand still and fight for twenty seconds without risk,
then self-destruct and do it again. In a test an Overlord destroyed five squares in three seconds
and damaged a boss while protected.

Server only: `public/` is unchanged and the protocol version stays 10.

## The rule now

- **Drones are still launched during protection**, so a drone class has them ready when it joins
  the fight, as before.
- **Until then they wait.** While their tank is protected they take no orders, pick no targets and
  circle the tank (`Room::thinkDrone`). Minions do not shoot.
- **Nothing that belongs to a protected tank hurts or is hurt** (`Room::collidePair`): its drones
  and minions and what they fire. This is the rule the tank's own body already followed.
- **Ordering drones about ends the protection**, like firing does (`Room::thinkTank`). For a class
  that steers its drones, right-click or Shift is a weapon. For a Hunter it is still only zoom,
  and for the Desmos line it still only mirrors the wave: neither ends protection.

What a player will notice: for the first three seconds after spawning (twenty if they stand
still), a drone class's drones circle it and do nothing until the player clicks. Nothing else.

## What was checked

- **The exploit.** The same test as before: an Overlord at level 45, five squares around it, no
  input. Before: all five destroyed in three seconds, protected throughout. After: none in twenty
  seconds; when the protection runs out the drones destroy them as usual. Then every one of the 46
  playable classes that launches drones or minions was put next to four squares for seven seconds
  of protection: none destroyed or earned anything.
- **`--selftest`** has a new test, `spawn protection:`. A protected Overlord stands with a square
  and an unprotected enemy tank placed in the path its drones circle. For eight seconds the drones
  touch them (322 contacts) and neither loses any health, nor does a drone; the tank has its full
  eight drones, all beside it. The second button then ends the protection and the drones hurt the
  enemy. A Hunter zooming for two seconds keeps its protection. Built against the old rules, the
  test fails.
- **Bots are affected too**, so simulated games no longer match the build before, game for game: a
  bot that respawns and becomes a drone class within its three seconds used to have its first
  drones fighting at once. The totals did not move. Siege, the mode that was balanced most
  carefully, over 14 seeds of 180 minutes each: Blue won 131 of 288 games before (45%) and 136 of
  291 after (47%), a difference of 1.2 points where one standard error is 4.1. The median game is
  8.4 minutes both times. (With only six seeds it looked like a drop from 48% to 41%; that was noise.)
- `make` with `-Wall -Wextra` and clang: no warnings. The self-test under AddressSanitizer, UBSan
  and the leak checker: clean. The server under the same, with 460,000 random game messages in ten
  arenas and about 480 malformed HTTP and WebSocket exchanges: clean.

## Files

| File | What changed |
| --- | --- |
| `src/room.cpp` | `steersDrones` (new); the protection check in `thinkTank`; `held` in `thinkDrone`; owners in `collidePair` |
| `src/main.cpp` | `protectionTest` |
| `README.md`, `docs/PLAYING.md` | The line about spawn protection |

---

# Smaller snapshots (protocol 10)

The server sends each browser less. Nothing about the game changed: the rules, the 30 ticks a
second, how far a player sees and how often a player is sent the world are all as they were.
`--selftest 3000` reports the same kills, deaths, scores and captures in all fifteen modes as the
build before, line for line, and `--sim` prints the same games.

**The protocol version went from 9 to 10**, so `polyrift` and `public/game.js` must be updated
together. A tab still holding the old client reloads itself once, as before.

## What it saves

| Measured | Before | After | |
| --- | --- | --- | --- |
| One player among bots (`--selftest 3000`, the same game both times), average of the fifteen modes | 35.6 KB/s | 14.6 KB/s | 59% less |
| ...the lightest and the heaviest mode (Domination, Mothership) | 23.2 and 56.4 | 10.1 and 21.8 | 56% and 61% less |
| 38 people playing in one arena, each firing and moving | 76 KB/s each, 22.6 Mbit/s in all | 22 KB/s each, 6.6 Mbit/s in all | 70% less |
| A visitor on the start screen | 28 KB/s | 7 KB/s | 74% less |
| Server CPU with those 38 players | 4.9% of one core | 4.1% | no real difference |

(The 38-player and start-screen figures are from live runs, which are never the same game twice.)

## The three changes

1. **What an object is, is sent once.** Before, every object in view was sent whole on every tick:
   26 bytes, and 35 or more plus its name for a tank. Now the server remembers, for every client,
   what the last snapshot it sent held (`Client::seen`). An object that was in it goes out in
   short form: where it is, which way it faces and its health (for a tank also its shield, flags,
   transparency and turrets). That is usually 9 or 10 bytes. Shape, colour and size, and a tank's class,
   level and name, are in the full form, which is sent
   - the first time the object is in that client's view, and again after it has been out of it,
   - whenever one of those values changes (a class upgrade, a level, a polygon that evolves, a
     dominator that changes hands, a gate that shrinks),
   - and once every 150 snapshots (five seconds) regardless, so nothing could stay wrong for long
     even if the two ends ever disagreed.
   A tank's score changes far more often than the rest, so it travels by itself when it changes.
2. **Smaller numbers.** Positions are two bytes each instead of four: an eighth of a unit apart,
   which is about a third of a pixel on a 4K screen. Angles are two bytes: a 65,536th of a turn.
   Object numbers are sent as the difference from the one before, usually one byte instead of four.
   Shield and flags are sent for tanks only (nothing else has them; "was hit this tick" is one bit).
3. **The start screen gets one snapshot in three.** A client that has not played in the current
   game is looking at the arena as a blurred picture behind the menu. It now gets ten snapshots a
   second instead of thirty. Anyone who has spawned gets every tick, alive or on the death screen,
   so watching the rest of a Battle Royale after being destroyed is as smooth as before.

## What a player could notice

Nothing that I could find. To be exact about what is different on the wire:

- Where other objects are drawn can be off by up to a sixteenth of a unit, and so can the aim
  point the browser sends (it is measured from the player's own tank as drawn). At a typical aim
  distance that is a hundredth of a degree.
- A score above 4,294,967,295 is now sent as that number. Before, it was undefined what was sent.
- Right after spawning, the client forgets the slower pace of the start screen at once (`updGap`
  in `onUpdate`), so movement is not smoothed over too long a time in the first second of play.

## Files

| File | What changed |
| --- | --- |
| `src/proto.cpp` | `Room::sendUpdates` now only decides who gets a snapshot this tick; `Room::writeSnapshot` (new) writes it. The layout is written out above it. |
| `src/room.hpp` | `PROTOCOL_VERSION` 10; `SNAP_POS_BIAS`, `SNAP_POS_SCALE`, `SNAP_REFRESH`, `SNAP_MENU_EVERY`; `Client::seen`, `snapSeq`, `snapQuiet`; `Room::fullSnapshot` for the self-test |
| `src/room.cpp` | A new arrival and a new game start with nothing "already sent" (`addClient`, `resetArena`) |
| `src/util.hpp` | `ByteWriter::var`, `ByteReader::var` and `str8` |
| `src/main.cpp` | `snapshotTest` and its reader `applySnapshot` (below) |
| `public/game.js` | `PROTO` 10; `onUpdate` reads the new layout; `updGap` reset on spawn |
| `docs/HOSTING.md`, `docs/DEVELOPING.md` | The bandwidth figures; where the layout lives and the rule for adding a field |

## What was checked

- **The short form loses nothing.** `--selftest` has a new test, `snapshots:`. It is a second client
  written in C++ that reads the stream as the browser does. After every snapshot it compares what
  it has built with a snapshot of the same moment in which every record is full. In seven modes
  (FFA, 2 Teams, Siege, Tag, Sandbox, Domination, Boss Rush), with one client playing, changing
  class, pressing the dominator key and living through an arena restart, and one that never leaves the
  start screen: 13,667 snapshots, 635,819 short records and 21,842 full ones, no difference in any
  field. It also checks that a player is sent every tick and a start-screen client one in three.
- **The real client reads it correctly.** `public/game.js` ran in headless Chrome with one line added
  to let a test see its objects. The same bytes were given to a second reader written separately
  from the layout comment. 18 comparisons on the menu, after levelling up and while moving and
  firing in FFA, the Sandbox and 2 Teams: 745 objects, no difference. Then the unmodified client
  was played through all six slots and on two phone-sized screens: no script error, 60 frames a
  second, and the screenshots look as before (names, scores, colours, health bars, drones).
- `make` with `-Wall -Wextra` and clang: no warnings. The self-test under AddressSanitizer, UBSan
  (with the float checks) and the leak checker: clean. The server under the same, with 560,000
  random game messages in all fifteen modes and about 600 malformed HTTP and WebSocket exchanges: clean.
- The fixes of the section below were tested again on this build: all still hold.

Not checked: Windows and macOS (nothing here is platform-specific, but only the GitHub run proves
it), a real phone, and a real slow connection. The numbers are from one machine talking to itself.

---

Older entries, from before the protocol went to 10, are in [docs/CHANGES_ARCHIVE.md](docs/CHANGES_ARCHIVE.md).
