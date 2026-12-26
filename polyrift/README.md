# Polyrift

A multiplayer tank arena in the style of the classic ".io" polygon shooters: farm shapes, level up,
spend skill points, pick one of 175 classes at levels 15 / 30 / 45, and fight. Elemental classes put
**status effects** on what they hit (Poison, Burn, Frost, Shock, Acid, Leech), and the Whirlwind line
surrounds itself with **satellites**. Bosses drop in,
base protectors guard the team bases, and arena closers end a round. Sixteen modes, most of them also
in a maze and with wormholes (46 versions in all), take turns in eight slots, from free-for-all to
Capture the Flag, Assault, Battle Royale and a Sandbox. Your own tank's movement is predicted in the
browser, the start screen has a Settings panel with 14 colour themes, and server owners get staff
roles, bans, a word filter and chat reports.

The whole game server is **C++17 with no third-party libraries**. It runs the simulation, the bots and
all game rules, and also serves the browser client (plain JavaScript + canvas) over its own built-in
HTTP/WebSocket server. Written from scratch; it does not contain code from any other game.

**Just want to play?** Follow **[docs/PLAYING.md](docs/PLAYING.md)**: download from this page, start
the program, open `http://localhost:3000`. Every step for Windows, macOS and Linux is there.

- **[docs/PLAYING.md](docs/PLAYING.md)** — complete player guide: download, run, play alone or with friends, settings, troubleshooting
- **[docs/DEVELOPING.md](docs/DEVELOPING.md)** — putting it on GitHub, the edit → rebuild → see-it loop, where things live
- **[docs/HOSTING.md](docs/HOSTING.md)** — playing with friends, running a public server, launch checklist

## Modes

| Mode | What happens |
| --- | --- |
| **FFA** | Every tank for itself on an open map with a pentagon nest in the middle. |
| **Maze** | Free-for-all inside a randomly generated maze. Walls block tanks and bullets. |
| **2 Teams** | Blue vs Green. Each team has a base that damages intruders. |
| **4 Teams** | Blue, Green, Red and Purple, one base per corner. |
| **Domination** | Two teams fight over four dominator turrets. Destroy a neutral one to capture it (the traps and shots it had out vanish with its old side). The team that holds all four **wins the game**: the arena closes, arena closers clear it, and a new game starts. |
| **Maze Domination** | Domination inside a maze. Bases and dominators are kept clear of walls. |
| **Mothership** | Two teams, no bases. Each team has one **Mothership**: a big tank with twenty drones. You spawn beside yours. The computer drives it until a player beside it takes it over with **F** (the dominator key); F again gives it back. A player steers it no farther from its post than the computer does (850 units), and a team-mate who presses F beside it takes over once the driver has had it for a minute. It never repairs itself: only Healers can mend it. Destroy the enemy's to win. If both are alive after 15 minutes, the one in better shape wins. Two that are level then, or that fall at the same moment, make a draw. |
| **Siege** | Blue attacks, Green defends, on a fixed walled map. Three walls cross it from edge to edge, and each has a single gap plugged by a **gate**: a Gunner or Trapper Dominator. The gaps are on alternate sides, so the way in zigzags, and behind the last wall stands the **Citadel**. Blue must take them in order: only the one at the front can be hurt, the others wear a ring. A gate is a door for Green's tanks and a wall for Blue until Blue destroys it; then it shrinks, stops firing and stands open. The clock starts at 4:00 and every gate adds 2:30, but never to more than 5:00. When the last gate falls the Citadel is exposed and fires faster. At 0:00 the game goes into **overtime** for as long as Blue keeps damaging the objective: five seconds without a hit and Green wins, while a capture adds time as usual. Respawns follow the front: Blue behind the last gate it took, Green one zone behind the gate under attack (in its base once the Citadel is exposed). Taking the Citadel wins for Blue. |
| **Assault** | As D-Day in arras. Blue attacks from the top of a hand-drawn map; the bottom half is Green's **fortress**, a maze of walls with six dominators in it and, in the middle of Green's spawn, a **sanctuary** (a Trapper Dominator with three healing turrets) behind a **door**. Green drives straight through its own door; to Blue, and everything Blue fires, it is a wall. Destroying a dominator turns it to the other side, and the traps and shots it had out vanish (Green can win it back). Walls stand between neighbouring dominators, so one cannot be destroyed from the seat of another (F). When Blue holds every dominator the door opens for good and the sanctuary loses its shield; destroying it wins for Blue. Green wins when its ten-minute clock runs out, but the clock stands still while Blue holds at least half of the dominators, so Blue can keep a game going for as long as it holds them. Blue gets about three players for every two of Green's. **Portal Assault** is the same game in four parts: Blue's two at the top, a fortress with three dominators and a sanctuary in each bottom part; Blue must destroy both sanctuaries. |
| **Capture the Flag** | Two teams. Each flag stands just outside its team's base. Touch the enemy flag to pick it up and carry it to your own stand to score (a carrier is 15% slower and shows on everyone's minimap). A dropped flag returns when a team-mate touches it, or by itself after 20 seconds. First to 3 captures wins; after 15 minutes the higher score wins, and a tie plays on until the next capture. (Both flags captured at the same moment both count, and a level score then is a draw.) |
| **Tag** | Four teams, no bases. A tank that is destroyed by another team's tank **joins that team** (and stays on it: a player who reloads the page within five minutes comes back on the same team). The team that ends up with everyone wins; when the arena timer runs out first, the biggest team wins (a draw when the biggest teams are level). |
| **Battle Royale** | Free-for-all with **no respawns**. First a lobby of about 40 seconds in which tanks level up and cannot hurt each other; a message says when ten seconds are left (a tank that is there alone waits for a second one, and then both get the ten seconds). Then the battle begins: a safe circle closes over four minutes, tanks outside it burn, and arena closers hunt them. The last tank alive wins; when the last ones fall together, nobody does. Anyone who joins late watches and plays the next battle. |
| **King of the Hill** | Two teams. The hill is the circle in the middle. A team that is alone on it scores a point a second; if both teams are on it, nobody scores. First to 150 points wins. |
| **Sandbox** | Nothing is at stake. The level-up key always works, **T** opens a picker with every playable class at any level, and a panel under the leaderboard spawns polygons (any shape, size and mutation) and bosses, clears the map, sets your level, adds bots (up to 12) and changes how well they play, or switches damage to your tank off. A click on the boss's name shows every boss at once to choose from. Its operator tools teleport your tank with its drones, remove what you click on, put up or take down walls, make you vanish from the other teams, resize your tank (50% to 300%) and set any stat. A vanished tank stays hidden from them even when something hits it. The tools are for trying things on polygons, bots and bosses, not on each other: while a player's damage is off, or their tank is vanished or bigger than normal, that tank and everything it fires pass through other players' tanks and theirs, both ways. **F** and **G** spawn the chosen polygon or boss under the cursor. When several people share it, each player's bosses and bots are their own to send away, the six bosses and twelve bots are shared out between them, and the **host** (whoever has played there longest; the panel says "Sandbox · host") is the only one who can clear the map, switch the natural polygons, change the bots' skill, remove other players' bosses and bots, or use the Remove and Wall tools. The host's two switches for everybody work once in ten seconds, and the polygons players spawn are shared out like the bosses and bots. Once nobody has been playing there for 30 seconds (a tank waiting for its player counts as playing) the Sandbox goes back to how it started: no walls, bosses or added bots left over, the natural polygons back, and the bots' skill as the server set it. If its slot goes on to another mode (only with a `--slots` list of your own), the bots and their skill from the panel stay behind in the Sandbox. |
| **Endless Boss Rush** | Boss Rush without a last wave. The first twenty waves bring their big bosses on fixed waves: 5, 10 and 15 a celestial, 8 a terrestrial, 12 the Legionary Crasher, 14 two terrestrials, 17 a rogue celestial, 19 an eternal (Kronos, Amun or Odin) and 20 **Ragnarok**. From wave 21 on **anything goes**: every boss of a wave is drawn from the whole boss list, each as likely as the next, so the same boss can come twice and several giants can come together. Wave 21 starts small, with two to four bosses at about a fifth of their full health; one more comes every seven waves (eight at most), and their health doubles every twenty. There is no victory: the game ends when the sanctuaries fall, and the server remembers the most waves cleared. |
| **Boss Rush** | Everyone is on one team. Bosses attack in **20 waves** and march on your four **sanctuaries**. They arrive in the four corners of the map, which are the bosses' bases: a corner burns any tank that enters it and stops shots fired into it, and an **Anti-Tank Machine Gun** that cannot be damaged stands in the middle and fires on every tank within its reach (the paler ground round the corner, about 920 units from the gun). So nobody can camp a boss where it arrives: wait for it outside the shaded ground. **Which bosses come is different every game.** Wave 1 brings a few **Sentries** to warm up on. Every wave has its lesser bosses, no two alike: elite crashers first; from wave 3 the Elite Skimmer, Rogue Palisade, Summoner and Nest Keeper; from wave 6 the other mysticals, the Blight Matriarch and the Vesper Leech; from wave 9 the nest bosses and the Rogue Armada; from wave 11 the Delta elites and the Legions; and all along the **Polygon Kings** (below), a tougher tier as the waves go on. Eight waves also bring a **special boss**: one of waves 5 and 6, one of 7 to 9, one of 10 and 11, one of 12 and 13, one of 14 and 15, one of 16 and 17, one of 18 and 19, and wave 20. It can be a terrestrial (from wave 5), a celestial (from 7), the Legionary Crasher or a rogue celestial (from 12) or an eternal (from 18), never one that has already been in this game, and from wave 12 two sometimes come together. Wave 20 is always an eternal at full strength: Kronos, Amun, **Odin** or **Ragnarok**. From wave 10 **Nemesis** can turn up uninvited, and from wave 13 the developer's own boss, the **Riftwarden**. Clear wave 20 to win. A destroyed sanctuary turns yellow, the traps and shots it had out vanish, and it can be won back by destroying the yellow one; if all four are yellow for 30 seconds in a row, the game is lost, and until one is won back no wave is cleared and none begins. |

A **sanctuary** is a trapper dominator with a healing turret: you spawn beside one and it repairs hurt team-mates near it. A yellow (fallen) sanctuary does nothing, and nobody can respawn while all four are yellow. Only the players can knock a yellow one down: a boss's status effects no longer touch it. The celestials are **Paladin**, **Freyja**, **Zaphkiel**, **Theia**, **Nyx**, the elemental **Rime Sovereign** and **Cinder Tyrant**, and twenty-six more (Atlas, Rhea, Hyperion, Aether, Styx, Eros, Tethys, Iapetus, Apollo, Hera, Sif, Freyr, Tyr, Hjordis, Vor, Alcis, Baldr, Dellingr, Ullr, Isis, Nephthys, Osiris, Horus, Anubis, Khonsu, Ptah); the terrestrials are **Ares**, **Gersemi**, **Ezekiel**, **Selene**, **Eris**, **Tellus**, **Demeter**, **Geb** and the elemental **Tempest Core** and **Miasma Warden**; and the rogue celestials are **Julius**, **Genghis** and **Napoleon**. Boss Rush draws from all of them; the first twenty waves of Endless deal three celestials and three terrestrials a game, from pools of ten (the seven named celestials and three of the others). Very rarely **Bob** tags along. The **Healer** class (from Basic at level 30) fires bullets that repair team-mates, sanctuaries included, and barely scratch enemies; at level 45 it becomes a **Medic**, **Ambulance**, **Surgeon** or **Paramedic**.

How strong a wave is goes by the size of the **whole team**, bots and players waiting to respawn included, not by who happens to be alive. A player counts as one of the team only while they hit or heal something now and then (within the last 60 seconds): a tab left open neither takes a bot's place nor makes the waves stronger. A boss's reward goes up and down with the health it arrives with (but never below 30% of the full reward), and when two of a kind are there at once the second is called, for example, "Paladin #2".

The **Polygon Kings** are bosses too: one for every polygon, from the **Egg King** to the **Present King**, each in five tiers ("Egg King 1" to "Egg King 5"), 65 in all. A king looks like its polygon and keeps its own three weapons in every tier; each tier is bigger, tougher and better armed than the one before. Tier 1 is an elite crasher's equal, tier 3 a terrestrial's, tier 4 a celestial's, and tier 5 stands between the celestials and the eternals (3,400 health and a 26,000 reward for Egg King 1, 34,600 and 176,000 for Tesseract King 5). They come among the lesser bosses of Boss Rush and Endless, with less health than in the Sandbox: tier 1 in waves 1 to 8 of Boss Rush, tier 2 in 4 to 12, tier 3 in 8 to 16, tier 4 in 12 to 20 and tier 5 in 16 to 20. The **Legionary Crasher** is every crasher in one body: cannons, streams, traps, swarms and minions on its faces, layers of turrets on top, small crashers round it, and it spins and closes right in instead of keeping its distance (30,000 health, a 180,000 reward; as a special boss it arrives with 70% of its health).

### Maze and Portal versions

Most modes also come in a **Maze** version, a **Portal** version, or both ("Portal Maze 2 Teams"):

- **Maze**: the mode's own rules on a random maze (28 × 28 cells; seven wall layouts). Whatever the mode
  sets up (bases, dominators, sanctuaries, Motherships, flags, the hill) is kept clear of walls and
  reachable. Team mazes are mirrored left to right; with four teams or Boss Rush's four corners, top to
  bottom as well. In the maze versions of Boss Rush the bosses float over the walls (a celestial is wider
  than a corridor) and go straight for the nearest sanctuary, but what they fire does not.
- **Portal**: the map is **four parts**, mirror images of each other left to right and top to bottom, with a
  wall between them from edge to edge (a map of 29 cells: the middle row and column are the wall). There
  is no way from one part to another except through a **wormhole**. Wormholes open at random places, stay
  open for 20 to 32 seconds, close, and open again somewhere else: a new set every 12 to 20 seconds, at
  most two sets at once. A set is four wormholes, one in each part, at mirror-image positions, linked in
  two pairs; sets take turns linking the parts across (top left with bottom right), side to side and top
  to bottom, so with two sets open every part has a way to every other. Twins share a colour. Drive into
  one and you come out of its twin, still moving the same way, with the drones that were round you.
  Wormholes take two seconds to open and to close (drawn dashed; nothing goes through then), and after a
  trip a tank waits two and a half seconds before the next. Only tanks with a player or a bot at the
  controls go through (a flag carrier too); not bosses, dominators, Motherships, polygons or bullets.
  Bots use them to get where they are going. What each mode does with four parts:
  - **2 Teams**, **Domination**, **King of the Hill**: each team's base is cut in two by the wall, so a team
    has half a base in each of its two parts. Domination has one dominator in each part.
  - **4 Teams**, **Boss Rush**: a team's base, or a sanctuary and the bosses' corner, in each part. A boss
    stays in the part it arrives in (in the maze version it floats over the maze, not the wall between parts).
  - **Mothership**, **Capture the Flag**: Blue's Mothership or flag in the top left part, Green's in the
    bottom right, mirror images.
  - **King of the Hill**: the hill stands in the middle of one part and moves to another every 45 seconds.
  - **Battle Royale**: four safe circles, one in each part, mirror images, closing together.
  - **FFA**: no nest (the middle of the map is the wall).

Siege and the Sandbox have one version only.

### Slots: which modes are running

The server runs eight **slots**, and each slot picks one of its versions at random every time a new game
starts there:

| Slot | Plays |
| --- | --- |
| 1 | FFA, Maze, Portal FFA, Portal Maze |
| 2 | 2 Teams, 4 Teams, Maze 2 Teams, Maze 4 Teams, Portal 2 Teams, Portal 4 Teams, Portal Maze 2 Teams, Portal Maze 4 Teams |
| 3 | Domination, Maze Domination, Portal Domination, Portal Maze Domination |
| 4 | Mothership, Capture the Flag, Maze Mothership, Maze Capture the Flag, Portal Mothership, Portal Capture the Flag, Portal Maze Mothership, Portal Maze Capture the Flag |
| 5 | Siege, Assault, Portal Assault |
| 6 | Boss Rush, Endless Boss Rush, Maze Boss Rush, Maze Endless Boss Rush, Portal Boss Rush, Portal Endless Boss Rush, Portal Maze Boss Rush, Portal Maze Endless Boss Rush |
| 7 | Tag, Battle Royale, King of the Hill, Maze Tag, Maze Battle Royale, Maze King of the Hill, Portal Battle Royale, Portal King of the Hill, Portal Maze Battle Royale, Portal Maze King of the Hill |
| 8 | Sandbox |

The start screen lists the slots in a box that scrolls, each row showing the slot's number, what it is
playing right now and how many are playing there. A slot
re-rolls when its game ends. Most modes end when someone wins or loses; FFA, Maze, Teams and Tag
have no ending of their own (Tag can go on a long time), so they close and restart every 45 minutes
(`--arena-minutes`). The Sandbox never closes.
Change the layout with `--slots`, for example `--slots ffa,rush` for two fixed arenas or
`--slots ffa/maze/2tdm` for one slot that rotates between three modes. Put `maze` and/or `portal` in front
of a mode's name for its other versions: `--slots portalffa,maze2tdm/portalmaze4tdm,assault`.

In every mode:

- **Level-up key.** Hold **N** to level up for free, up to level 45 (`--free-level` changes or disables this). Level 45 gives 42 skill points.
- **Score is shared by damage.** A polygon, a tank or a boss pays everyone who damaged it, in proportion to the damage they did, not just whoever landed the last hit. The last hit earns the **kill** (two tanks that destroy each other at the same moment both get theirs); anyone else who did at least a tenth of the damage to a tank (a twentieth to a boss) earns an **assist** and is told so. The **kill bar** beside the score bar counts kills, assists and boss kills (P hides it), and the death screen adds the polygons you destroyed and who helped destroy you.
- **Free score and earned score.** What the level-up key gives (bots use it too), a start raised to `--start-level`, a developer's level 45 and a level set in the Sandbox or with `$level` are **free score**; the rest of a tank's score is **earned**. Destroying a tank pays half of its earned score (12,000 at most, 20 at least), shared by damage, so a tank that only levelled for free is worth almost nothing. What a tank carries into its next life keeps the same share free.
- **Bounty on the leader.** The living tank with the highest earned score (10,000 or more, in an arena of at least three tanks) is the **leader**, so it is not always the top of the leaderboard. A gold star marks it on everyone's minimap, a crown sits on its name and on its row of the leaderboard (the right one, also when two tanks share a name), and an arrow at the edge of the screen points to it while it is out of sight. A leader that is invisible (faded to less than half) or vanished is not marked: the bounty line still names it, but neither the star nor the arrow shows where it is. Destroying the leader pays a bounty on top of the usual reward: a quarter of its earned score, between 2,500 and 15,000, shared by damage like the kill itself. There is no bounty in Boss Rush, the Sandbox or the Battle Royale lobby, nor once a game is decided or the arena is closing.
- **Health and shield.** Health comes back at 0.75% of the maximum a second, three times that after ten seconds without damage; every point of Shield Regeneration adds half as much again (at 9 points: about 4% and 12% a second). The shield starts to refill 3 seconds after the last damage and takes about 6.7 seconds; at 9 points of Shield Regeneration it starts after 1.8 seconds and takes about 2.4.
- **Smasher stats.** Smasher, Mega Smasher, Spike, Auto-Smasher and Landmine have five stats instead of ten (Body Damage, Max Health, Engine Acceleration, Shield Regeneration, Shield Capacity) and each takes 10 points instead of 9. Points spent on bullets or movement come back when you become a Smasher.
- **Drones stay.** A tank keeps its drones when it changes class, up to the new class's limit, and they take on what the new class's own carry (a Blizzard's Frost, say). Necromancer, Maleficitor and Infestor, which cannot launch drones, are given four, four and three square drones the moment a tank becomes one.
- **Trap limit.** A Hexa-Trapper or Septa-Trapper can have 45 traps out at once; laying another removes the oldest. Traps laid before a tank became one count too.
- **Polygons.** Eggs, squares, triangles, pentagons and hexagons (about 1 in 48), each in four sizes: normal, **Beta**, **Alpha** and **Omega**. About 1 in 20 is a pink **crasher** that chases and rams the nearest tank. Polygons left alone slowly **evolve** into the next shape or size. Very rarely one is a **mutation** worth far more: Shiny, Legendary, Shadow (fades from sight), Rainbow, Trans or a 3D Platonic solid. `--mutations` sets how rare they are. About one polygon in eighty is one of eight rarer shapes, worth much more than they look and never evolving: **Heptagon**, **Octagon**, **Nonagon** (the nest grows these too), **Gem**, **Jewel**, **Cube**, **Tesseract** and **Present**. Now and then a small shape comes in a **group** of four to seven, in a ring.
- **Bosses.** Every few minutes bosses visit: usually one, sometimes two or three together in a busy arena. Eleven kinds take turns: the elite crashers (Destroyer, Gunner, Sprayer, Battleship, Spawner, Trap Guard, Spinner), the Elite Skimmer, the Rogue Palisade, the Summoner and the Nest Keeper. Each has a name of its own ("Vexa the Elite Gunner"), is marked on the minimap in its colour, and pays its reward (30,000 to 45,000) to everyone who damaged it, by damage. Bosses are on the same team as the polygons (Team Polygon), so they and their shots leave shapes alone, and crashers leave bosses alone. A triangle-shaped boss can be hit on the tips of its corners as well as on its body. Everything else that belongs to no player team is on Team Polygon too: neutral dominators, fallen sanctuaries in Boss Rush and the arena closers that end a round. None of these fight each other or break shapes; they only fight the players.
- **Base protectors** (team modes). Each base has protectors that cannot be damaged. Their drones do almost no damage but throw intruders far back from the base. The bosses' corners in Boss Rush have a protector of another kind: an Anti-Tank Machine Gun, the same size, that shoots to kill.
- **Dominators** come in four kinds. The **Gunner** is short-sighted and fires a storm of hard-hitting bullets that vanish at the edge of its view. The **Destroyer** sees twice as far, reloads slowly, and fires a slow shell that destroys any tank it hits; the shell also vanishes at the edge of its view. The **Trapper** sees as far as the Destroyer and never stops laying traps. The **Bastion** is the one to fight up close: a dashed ring is drawn round it, and a shot does only a tenth of its damage while the tank that fired it is outside that ring. It fires a fast, heavy shell as far as the Destroyer sees, but its barrel turns slowly, so get inside the ring and keep circling. Domination has one of each; Siege gates are only ever Gunners or Trappers. A player driving one (F) sees exactly as far as it does.
- **Mazes** are different every game: the wall randomizer rolls one of seven layouts (Classic, Open field, Tight, Corridors, Blocks, Pillars, Fortresses). Team mazes are mirrored left to right so both sides are equal.
- **Zoom.** Hunter, Predator, X-Hunter, Poacher, Ordnance, Dual, Deadeye and Nimrod slide their view towards where they are aiming while right-click or Shift is held. Nimrod reaches farthest.
- **Satellites.** The **Whirlwind** (from Basic at level 15) and its ten upgrades (Tornado, Hurricane, Typhoon, Whirl Guard; Vortex, Mega Tornado, Tempest, Blizzard, Hexa Whirl, Whirl-3) are circled by satellites that damage whatever they touch. Hold fire to widen the circle, alt-fire (right-click or Shift) to draw it in. Satellites count like drones and are kept on upgrade. They are always spread evenly round their circle: a new one takes a free place, and the ones kept through an upgrade are dealt out again. Blizzard's carry Frost, and Tempest shares its fourteen between two circles turning opposite ways.
- **Status effects.** The **Alchemist** (from Basic at level 15) and its line fire elemental rounds. Six effects: **Poison** (purple-green bubbles; damage through the shield, stacking to three on the dedicated Poison classes), **Burn** (orange embers; damage, the shield first), **Frost** (a cyan ring; movement slowed), **Shock** (yellow sparks; reload slowed and auto-turrets lose their targets, once in 4.5 s per target), **Acid** (a lime haze; everything else hits 11% harder) and **Leech** (a crimson tether; drains the target and heals the attacker, 7 health a second at most). A target carries **two effects at most**: a stronger one takes the weakest one's place (Shock, Frost, Acid, Poison, Burn, Leech, strongest first). Damage over time is flat, lands every half second, and a kill by it is the attacker's (bounty included). Bosses, dominators and sanctuaries resist; the arena closers are immune; spawn protection and the Battle Royale lobby block them all. Your own effects are named at the top of the screen.
- **Sentries.** The pentagon nest keeps up to two Sentries or Sentinels on guard (small turret triangles; not with `--boss-minutes 0`). About one in fifty is **shiny**: green, three times as tough and worth ten times as much (the odds follow `--mutations`).
- **Secondary guns.** Falcon, Eagle, Vulture and Phoenix fire their thrusters with click / Space and their front barrel with right-click or Shift, as in arras. Autofire leaves secondary guns alone.
- **Chat.** Enter opens a one-line chat box; the line shows above your tank and in a short list for everyone in the arena. In team modes **Tab** in the box switches to **team chat** (or start the line with `/t `), which only your team sees, marked [Team]. Lines and names pass a word filter (`--word-filter`). Rate-limited: a player may send three lines in a row and then one every two seconds, and all the tabs of one address share six in a row (whoever has said nothing for 15 seconds can always say a line, so nobody can silence the others at their address). It can be hidden with X, and `--no-chat` turns it off. A line that starts with `$` is a command, never shown: `$help` lists them, and `$report` saves the arena's last ten minutes of chat for the server's staff (see [Moderation](#moderation)).
- **Leaderboard views.** Click the leaderboard's title to switch between every tank, players only (no bots), the bosses in the arena with their health, and the best ten of the whole server (score from the Sandbox and from developers, also of a developer's tank that waits for them, is left out of that one: it cost nothing).
- **Settings.** The **Settings** button on the start screen holds 14 colour themes, how things are drawn (outlines, sharp corners, grid or hexagonal grid, coloured nest, separate shield bar, health bars in the tank's colour, pointy or curvy traps), which parts of the screen show and how big the HUD is, a crosshair, the resolution and glows (for phones and Chromebooks), movement prediction and smoothing, and hiding swear words in chat. They are kept in the browser. **What's new** beside it lists the latest updates from `CHANGES.md`.
- **Control a dominator** (Domination, Siege, Assault). Stand beside a dominator your team holds (within 700 units) and press **F** to sit in it: you aim and fire it, and your own tank is put away. Press F again to get your tank back where you left it, exactly as you left it: the same health and shield, its class, skills and score, and no spawn protection, so the key is neither a repair nor a trip home. Score earned in the seat is yours, and the levels it brings come with their skill points; so are the kills, assists, boss kills and bounties. What your own tank did before (its shots in the air, its traps, its Poison) goes on counting as yours, and whoever damaged it keeps their part in it. The key does nothing within five seconds of being hit, nor while you are poisoned, burning or leeched: it is no way out of a lethal dose. After leaving a seat the key rests for ten seconds. If every dominator in reach is taken, you take over from a team-mate who has had theirs for a minute. You are thrown out if the dominator is destroyed. In Siege only the defenders can do this: a gate the attackers have taken is out of the game and cannot be controlled. In Assault both sides can, in any dominator their team holds (Green in its sanctuary too, while it stands; a fallen sanctuary cannot be controlled). In Mothership mode the same key puts you in your team's Mothership, which you can also steer; when you leave it your tank comes back beside it.
- **Bots.** Bots head for a level-45 class chosen when they spawn and spend their points on one of ten preset builds that suits it (rammer, sniper, drone commander, trapper and so on). They sidestep incoming bullets, turn round to flee when they have rear thrusters, allow for the weave of Desmos-line bullets, and play each mode's objective. `--bot-level easy`, `normal` (the default), `hard` or `mixed` sets how well they do it: easy bots do not dodge or plan, hard bots aim better, react to every shot and pick on wounded tanks. A bot that has worked on a polygon for ten seconds without getting anywhere (it is behind a corner, say) leaves it and goes somewhere else. In Assault, where a wall stands right behind most dominators, a bot goes round a dominator on the side that is open instead of wedging itself in behind it.
- **Keep the tank.** Reloading the page, closing it by mistake or losing the connection (a phone
  switching networks) no longer costs the game. Each browser tab has a random secret token of its own,
  and while that tab is away its tank waits for a minute: it stands still, does not fire, and can be
  shot at and destroyed like any other tank. The same tab coming back to the same slot in that time
  (a reload goes back to the slot it was in) is put straight back into play in it. After the minute
  the tank is removed as before. What a destroyed tank carries over to the next life is kept for the
  tab for five minutes: after the minute, after the tank is destroyed while its player is away, or
  when the player leaves from the start screen or the death screen. A waiting tank keeps its place
  (it counts against `--max-players`), does not hold the hill in King of the Hill and drops a flag it
  carries; a player in a dominator or the Mothership is put back in their own tank first. Players are
  told apart by the tab, never by their address, so two people behind one router are two players. A
  copy of a tab makes a token of its own; if it cannot (an old browser), the tank goes to the newest
  connection and the other tab is sent to the start screen, so two tabs never share a tank. A new game
  forgets everything. One address has at most `--max-per-ip` tanks in the whole server, waiting ones
  included: a tab that closes while its address is at that limit takes its tank with it, as before, so
  nobody can fill an arena by opening tabs, spawning and closing them. A player who is kicked or banned loses the
  tank with everything kept for it. Closing the tab is no way out
  of a fight either: a tank that goes with its connection while another team's tank has hit it in the
  last ten seconds (or while its Poison, Burn or Leech is still working) counts as destroyed by that
  tank, with the kill, the bounty and, in Tag, the change of team.
- **Invite links.** The address of a slot is the site's address plus `#` and the slot's number, for
  example `http://localhost:3000/#3` (with `?server=ID` in front of the `#` when a server was picked from the
  server list). **Copy invite link** on the start screen copies it (where the
  browser will not copy, on a plain `http://` address other than localhost, it shows the link to copy
  by hand). A slot can change mode when its game ends, so a link names a slot, not a mode.
- **Idle players.** A player who touches no key or button for three minutes is warned half a minute before (never before half the time is up), and is then sent back to the start screen: the tank is removed and its place on the team (and among the bots) is free again. On the death screen it takes a minute and a half, and only pressing Play counts as doing something there. Pressing Play brings them back. `--idle-seconds` changes the time or switches this off.
- **Arena closers.** When a round ends they sweep the map; they cannot be damaged and pass through walls. Afterwards the arena restarts with scores at zero.

It is multiplayer: everyone who opens the server's address in a browser plays in the same arenas.
Bots fill each arena when it is quiet and step aside one-for-one as real players join (in Boss Rush, for
players who take part).

## Run it

You run **one program** (the server) on one computer. Players need nothing but a web browser.

### Windows

*No compiler:* once the repository has a release (see DEVELOPING.md), download
`polyrift-windows-x64.zip` from the repository's **Releases** page, unzip it, double-click
`polyrift.exe`, and open **http://localhost:3000**. Windows may warn that the program is from an
unknown publisher (it is not code-signed): choose *More info → Run anyway*.

*Build it yourself:* install [Visual Studio Community](https://visualstudio.microsoft.com/) with the
"Desktop development with C++" workload and [Git](https://git-scm.com/). Then, in the
"Developer PowerShell for VS" window:

```
git clone https://github.com/YOUR-NAME/polyrift.git
cd polyrift
cmake -S . -B build
cmake --build build --config Release
build\Release\polyrift.exe
```

### macOS

```
xcode-select --install        # one time: installs the compiler and git
git clone https://github.com/YOUR-NAME/polyrift.git
cd polyrift
make
./polyrift
```

### Linux (including a rented server or a Raspberry Pi)

```
sudo apt install build-essential git     # Debian / Ubuntu; use your distro's equivalent
git clone https://github.com/YOUR-NAME/polyrift.git
cd polyrift
make
./polyrift
```

Then open **http://localhost:3000**. Other people on your network can join at `http://YOUR-IP:3000`.

### Phones, tablets, Chromebooks

These are for *playing*, not hosting: open the address of a running server in the browser.
Touch controls are built in (left thumb moves, right thumb aims and shoots), with buttons for
autofire, autospin, override, reverse, the dominator key, self-destruct and full screen.

### What has actually been tested

| Platform | Status |
| --- | --- |
| Linux x64, g++ 13, Make and CMake | Built and tested, including long simulated matches under memory-error checking |
| Linux, clang | Compiles cleanly; not run |
| Linux on ARM (Raspberry Pi and similar) | Nothing platform-specific in the code, so it should build the same way; not tested |
| Desktop Chrome | Tested (headless) |
| Phone layout + touch | Tested in Chrome's phone emulation only (landscape, portrait and tablet sizes, driving the Mothership with the touch buttons open), not on a real device |
| Windows, macOS | The first version built and passed its self-test on GitHub's Windows, macOS and Linux machines. Every later change is only proven there once it is pushed and the Actions run turns green |
| Browser packet reader (`public/net.js`) | Checked in Node 22 against the real server (`make test-client`); GitHub runs it on Linux |
| Docker image | Dockerfile written; not built |

## Options

```
--port N           port to listen on (default 3000, or the PORT environment variable)
--bind ADDR        0.0.0.0 = reachable by everyone (default), 127.0.0.1 = this machine only
                   (an IPv4 address and nothing after it: the port goes with --port)
--public DIR       folder with the web client (default ./public)
--bots N           bots per arena when it is empty; they make room as players join
--bot-level LEVEL  how well the bots play: easy, normal (default), hard, or mixed (every bot rolls its own)
--max-players N    players allowed in one arena (default 40)
--max-per-ip N     connections (and tanks, waiting ones included) allowed from one address, 0 = unlimited (default 6)
--trust-proxy      read player addresses from X-Forwarded-For (only behind your own reverse proxy; the
                   header is only read from connections from this machine, 127.x)
--proxy-address ADDR  your proxy connects from this address or network too (10.0.0.5, 172.17.0.0/16):
                   X-Forwarded-For is read from it as well. May be given more than once; implies
                   --trust-proxy. Name only your own proxy: anyone connecting from it can claim any address
--start-level N    sandbox: every tank spawns at this level (1-45)
--free-level N     holding N raises a tank to this level for free; 0 = off (default 45)
--boss-minutes N   minutes between boss visits; 0 = no bosses (default 6)
--mutations N      how common mutated polygons are: a multiplier on the base odds (1 in 50,000 for shiny).
                   Default 100 = 1 shiny in 500; 0 = none; 20000 = see them all within minutes
--arena-minutes N  FFA, Maze, Teams and Tag arenas close and restart after this many minutes; 0 = never
                   (default 45 while any slot has more than one mode)
--slots LIST       arenas to run: slots separated by commas, a slot's modes separated by /.
                   maze and/or portal in front of a name gives its other versions (portalmaze2tdm)
                   modes: ffa maze 2tdm 4tdm dom mazedom rush endless mother siege assault ctf tag br koth sandbox
                   (default: the eight slots in the table above)
--no-chat          players cannot chat (by default they can: Enter, one line of up to 80 characters)
--idle-seconds N   a player who touches no key or button for this long is sent back to the start screen
                   (half as long on the death screen); 0 = never (default 180)
--dev-code CODE    code that unlocks the Developer tank, 8 to 64 characters. Without this option (or
                   with "off") nobody can. Five wrong codes lock out the address they came from
--mod-token TOKEN  a moderator's token, 8 to 64 characters, typed into the same box as the developer code
                   (may be given more than once); --admin-token TOKEN the same for an admin
--role-file FILE   more tokens, one a line: "admin TOKEN" or "moderator TOKEN" (# starts
                   a comment at the beginning of a line or after a space; a token may have a # in it)
--ban-file FILE    where permanent bans are kept (default bans.txt, made with the first one). You may edit it:
                   one address a line, then a name; # starts a comment, and your comments are kept
--word-filter FILE more words for the chat and name filter, one a line; "off" switches the filter off
--log-dir DIR      where chat reports and the staff log go (default logs, made when first needed)
--join-token TOKEN a private server: only pages that connect with ?join=TOKEN get in (12 to 64 letters,
                   digits, - or _; an empty one stops the server from starting); /status still answers and
                   says the server is private. Ten wrong tokens shut an address out for ten minutes
--allow-origin SITE  a web site whose pages may connect besides this server's own and the servers in
                   public/servers.json, e.g. https://yourgame.example (may be given more than once; "*" =
                   every site). Once given, only those: use it behind a proxy that does not pass the Host
                   header on, or pages of other sites cannot be told apart
--snapshot-rate N  snapshots a second to each player: 30 (default), 15 or 10
--quiet-polygons N a polygon that sits still is sent at least once in N snapshots (1 to 10, default 3;
                   1 sends every polygon every time)
--no-sleep         simulate still polygons every tick (by default they rest until something touches them)
--threads N        arenas tick on N threads (default 1, at most one a slot); for busy servers with several cores
--selftest TICKS   simulate every mode without networking and print statistics
--sim MODE MINUTES bots only, no network, at full speed: prints each game's result as it happens, then
                   kills and deaths by class. For balance work. --seed N gives a different run
--help             print this list and exit
```

Useful URLs on a running server: `/#3` opens slot 3 (an invite link), `/#gallery` shows every tank class,
`/status` returns player counts as JSON (`away`: tanks waiting for a player who left; also `protocol` and
`private`; any page may read it, for server lists; uptime checkers may ask with `HEAD`, which every page answers), `/changes.md` is the headings of `CHANGES.md` for
the start screen's What's new (the `#` and `##` lines of the latest eight updates; any page may read it
too), and `/?server=ID` picks a server from `public/servers.json`. Plain HTTP has an allowance per
address (4 MB at once, refilled at 512 KB a second; past it, 429), and a request head longer than 16 KB
is refused (431).

## Developer tank

On the start screen, click the small **server owner** link under Play, type the server's developer
code into the **Developer code or staff token** box that opens and click
**Unlock** (the box tells you whether the code was accepted), then press Play. You spawn
at level 45 as the **Developer** tank; press **T** and click any class to become it, including the
dominators, the Base Protector, the Arena Closer, every boss and the developer-only
**Anti-Tank Machine Gun**. Protector, closer and Anti-Tank Machine Gun cannot be damaged while you
drive them.

A developer also has the Sandbox's operator tools in **every** arena: a **Developer tools** button under
the leaderboard opens Teleport, Remove, Wall, Vanish, Size −/+, a stat setter, Repair and No damage.
Teleport, Remove and Wall wait for a click on the map (Esc cancels), or on a touch screen for a tap (a
**Cancel** button takes the place of Esc). Without a keyboard, **More** has a **Classes** button instead of T. Remove never takes a player's tank
or what the mode is played for (dominators, sanctuaries, protectors, Motherships); Siege, Assault and the
portal maps keep their walls.

The Anti-Tank Machine Gun has no barrel of its own. Sixteen auto-turrets stand in a ring round its
body, each a small three-barrelled machine gun, and they pick their own targets: enemy tanks first,
polygons when there is nothing else. Hold fire and the turrets that can turn far enough (seven of
the sixteen, for a point straight ahead) shoot where you point instead. **R** (override) makes all
of them wait for your command. It is the size of a Base Protector, and it has a job of its own: in
Boss Rush and Endless Boss Rush four of them, driven by the computer, guard the corners where the
bosses arrive.

The code is set when the server starts: `--dev-code YOURCODE`. There is **no default code**: a
server started without `--dev-code` has no Developer tank at all, and the start screen says so
when somebody tries. The code must be 8 to 64 characters long; the server refuses to start with a
shorter one, because a short code can be guessed.

Wrong codes are counted **per address**, so somebody guessing locks out only themselves:

- Five wrong codes from one address within ten minutes lock that address out for ten minutes.
  While it is locked, not even the right code is accepted from it. Everybody else is unaffected:
  you still get in from your own connection.
- Every further lock-out of the same address is twice as long (20 minutes, 40, ... up to six
  hours). A day without a wrong code, or one right code, wipes the slate.
- One connection may try one code a second.

Codes are only looked at when they come from **this server's own page**, and a page counts as that
only when the site it came from is an address written as numbers (`http://192.168.1.20:3000`),
`localhost`, a site named with `--allow-origin`, or a server in `public/servers.json`. A page of any
other site may still play, but the codes it sends are neither tried nor counted, and the box says
"Codes are only accepted on this server's own page": otherwise any page you visit could send five wrong
codes from your address and lock you out. A site name alone is not enough, because another site can
point its own name at your server (DNS rebinding). So a server reached by a domain name needs
`--allow-origin https://yourgame.example` (or that address in `servers.json`) before codes typed on it
are accepted; the server says so once in its output. Picking another server in the server list empties the box, so a code never goes to the wrong
server.

Behind a reverse proxy, start the server with `--trust-proxy` and `--allow-origin` with your site's
address (see [docs/HOSTING.md](docs/HOSTING.md)). Without `--trust-proxy` every player appears to come
from the proxy's address, so five wrong codes from any of them would lock out all of them, you
included. Without `--allow-origin` the server cannot tell your own site's pages from other sites', so
it accepts no code at all.

## Moderation

Staff are people the server owner gives a **token**: `--mod-token TOKEN` for a moderator,
`--admin-token TOKEN` for an admin (either may be given several times), or a `--role-file` with lines
such as `admin s3cret-token-1`. A token is 8 to 64 characters with no spaces. Staff type it into the
same box as the developer code (under the same guard against guessing) and press Play; the role lasts
as long as that connection. One tab can be a developer and staff: send one code, then the other. Then they type commands into the chat box:

| Who | Commands |
| --- | --- |
| Everyone | `$help` (what you may use), `$role`, `$report [why]` (saves the arena's last ten minutes of chat for the staff) |
| Moderators | `$players` (numbers, names and addresses), `$kick who [why]`, `$ban who [minutes]` (a whole number of minutes; an hour if no time is given, a day at most), `$unban address`, `$bans`, `$broadcast text` (a banner in every arena) |
| Admins | everything above, bans of up to a year, `$permban who`, `$close [seconds]` (close the arena now or after that many seconds), `$level who\|me level`, `$team who\|me team` |

`who` is a name, the start of exactly one name, or a `#number` from `$players` (digits only). Names may have spaces:
`$kick John Smith being rude` finds John Smith and passes the reason on. When the words could mean two
players (one called John, one called John Smith) nothing is done to either; the answer gives their numbers,
so use `#number`, or put the name in quotes (`$kick "John Smith" being rude`). What stands in quotes is always a name, even `"#5"` or `"me"`. A name two players
share (in any mix of capitals) acts on nobody either: the answer lists their numbers. Nobody can kick or ban staff
of their own rank or above, ban their own address, or ban an address that staff of their rank or above
play from (kick the player instead). Bans are by address and refuse new connections (403); an IPv6 address, which only reaches the
server through a proxy, counts by its /64 network, as `$players` and `$bans` show it; temporary
ones end when the server restarts, permanent ones are written to `--ban-file` (default `bans.txt`) and
read back at the next start. A ban is never shortened, and a permanent one never becomes temporary.
An IPv6 address may be written any way you like, with or without `/64`, in the ban file and after `$unban`.
The ban file is yours to edit: one address a line, then a name if you like, and `#` starts a comment. A new or
lifted ban changes only its own line; your comments, blank lines and the addresses you added while the server ran
stay as they are (such an address is refused from the next start on). The new text is written beside the file
(`bans.txt.new`) and then takes its place, so a full disk costs none of the bans kept before; the server prints
a warning when it could not save one. A ban file, role file or word list that is there but cannot be read stops
the server from starting, so nobody who was banned slips in unnoticed. (A byte order mark at the start of one, as Notepad
can write, does no harm.) A kicked or banned player is told why, their
tank leaves the game at once with the score kept for them, and their page does not reconnect by itself.
`$close 30` closes the arena after 30 seconds and the game goes on until then; anything but a whole number
(`$close soon`) closes nothing, and the answer says so. A tank that `$team` moves to another team appears on its
new team's ground with its drones, and drops the flag it carries; the shots and traps it has out change side with it, and the
status effects on it are gone. Sign-ins, and every staff command that does something (`$kick`, `$ban`, `$permban`, `$unban`, `$broadcast`, `$close`,
`$level`, `$team`), go into `logs/operators.log` (and the server's output), as does a line for each report;
the report itself is a file of its own in `logs/` (`--log-dir`). Reports are limited to one a minute a player,
one every three minutes an address and 30 an hour for the server.

Chat lines, names and broadcasts go through a **word filter**: a short built-in list, more words with
`--word-filter FILE` (one a line), none with `--word-filter off`. It stars a listed word wherever a
word starts with it, through capitals and stand-ins such as `0` for `o` or `$` for `s`, and also when it
is disguised: signs between the letters (`s.h.i.t`), letters spaced out one by one (`s h i t`), accents,
full-width letters, or Cyrillic and Greek letters that look like Latin ones. A letter held down counts once
(`fuuuck`), from three in a row on. It leaves words that only
contain one ("class", "Scunthorpe"), a few ordinary words that start like one ("pussycat", "retardant",
"shiitake") and ordinary lines ("push it") alone; a word that only ends in one is found when it is on the list
itself, as the usual compounds are. If you do want one of those ordinary words hidden, put it in your own list. A name made only of characters
that look blank counts as no name ("Unnamed"). Players can also hide swear words on their
own screen in Settings.

## Several servers

`public/servers.json` is the list the start screen's **Server** picker shows. Each entry has a `name`,
a `url` (empty for the page's own server), a `region` and `location`, and may be `featured` (listed
first), `hidden` (only reachable with `?server=ID` in the page's address, `id` being the entry's
`id`) or `private`:

```json
[
  {"id": "eu", "name": "Europe", "url": "https://eu.yourgame.example", "region": "EU", "location": "Frankfurt", "featured": true},
  {"id": "us", "name": "America", "url": "https://us.yourgame.example", "region": "US", "location": "Virginia"},
  {"id": "test", "name": "Test server", "url": "https://test.yourgame.example", "hidden": true, "private": true}
]
```

With two or more entries the picker appears above the arenas and shows each server's players and
ping. A server started with `--join-token TOKEN` is private: the picker asks for the token once a
session (again after the server refused it), and pages without it are refused. Ten wrong tokens from
one address within ten minutes shut that address out for ten minutes (429), the right token included.
The pages of the servers in this server's own list may open its arenas: the list counts as
`--allow-origin` for them. A private server is meant to be reached through a list:
the page only sends the token for a server picked in the picker, so a private server's own page needs
a `servers.json` with at least two entries (its own one marked `private`), or nobody gets in from it. Such a
page asks for its token as soon as it opens.
The list shipped names only the page's own server, so the picker stays hidden.

## Controls

| Input | Action |
| --- | --- |
| WASD / arrows | Move |
| Mouse | Aim |
| Left click / Space | Shoot (drone classes: drones fly to the cursor) |
| Right click / Shift | Drone classes: push drones away from the cursor, as in arras. It works while the fire button or autofire is on too: repel wins |
| Right click / Shift | Falcon, Eagle, Vulture and Phoenix: fire the front barrel (a secondary gun). Click / Space fires only their thrusters, and autofire never fires a secondary gun |
| E | Toggle autofire |
| C | Toggle autospin |
| R | Toggle override: auto-turrets and drones stop acting on their own and only follow your aim and fire |
| V | Reverse tank: the body faces away from the cursor (drones and turrets still follow it) |
| B | Reverse mouse: the left and right buttons swap jobs |
| 1 – 9, 0 | Spend a skill point (or click the + next to a skill) |
| Hold M + a number | Put every point that fits into that stat |
| Y U I H J K | Pick upgrade 1 to 6 (or click a class box) |
| Hold N | Level up for free (to level 45 by default) |
| Hold T | Show the class tree |
| Right click / Shift | Hunter classes: zoom towards where you aim. Desmos classes: mirror the wave |
| F | Domination, Siege and Assault: stand beside one of your team's dominators and press F to control it, or to leave it (in Siege only the defenders have any: a captured gate cannot be controlled; in Assault both sides can, and Green can sit in its sanctuary while it stands). Mothership: beside your team's Mothership, drive it, or leave it. This used to be H, which is also the fourth upgrade key: with four or more upgrade boxes showing, H picked a class instead |
| T | Sandbox: open or close the picker and click any class (on a touch screen: **More**, then **Classes**) |
| F / G | Sandbox: spawn the polygon / the boss chosen on the panel, under the cursor (F is the dominator key everywhere else: the Sandbox has no dominators) |
| Hold O | Self-destruct, only while still spawn-protected. Protection lasts three seconds, or up to twenty while you neither move nor fire; firing ends it at once, and so does ordering drones about with right-click or Shift. While it lasts, a drone class's drones are launched but stay beside the tank: they attack nothing and cannot hurt or be hurt |
| P | Show or hide the kill bar |
| L | Show latency |
| Q / Z | Save a screenshot / start and stop a video recording |
| Enter | Play / respawn. While playing: open the chat box, Enter again sends the line, Esc cancels. In the box, Tab switches between everyone and your team (team modes), a line starting with `/t ` goes to your team, and one starting with `$` is a command |
| Click the leaderboard's title | Next view: every tank, players only, bosses, the whole server |
| Click the boss's name on the Sandbox panel | Show every boss at once; a click chooses one for the panel, and a click beside them or Esc closes the list |
| Esc | Close the list of bosses, or cancel an operator tool that is waiting for a click on the map |
| X | Hide or show chat (hidden: you see nobody's lines and cannot send any) |
| Touch | Left half of the screen: move. Right half: aim and shoot. Tap +, class boxes and the Level up button. Beside the map: a button for the second action (right-click) of the class, named after what it does (**Barrel**, **Zoom**, **Mirror**, **Repel** or, for satellites, **Draw in**; classes without one have no button), **Chat**, and **More**, which folds out **Autofire**, **Autospin**, **Override**, **Reverse**, **Classes** (the class picker, in the Sandbox and for a developer), the dominator key (**Control**, **Drive** or **Leave**, only beside something your team can control), **Destruct** (while spawn-protected; tap twice) and **Full screen** (where the browser has it) |

Every key above except moving, shooting and the numbers can be changed: open **Controls** on the start
screen, click a key and press the new one. The choice is remembered by the browser. How the game
looks is under **Settings** on the start screen.

## Project layout

```
src/
  main.cpp       entry point: the server loop, wiring between network and arenas, the --threads pool
  cli.*          the command-line options (parseOptions, parseSlots, parseMode, applyModeration) and the usage text
  tests.*        --selftest (every rule check, malformed packets, the command line, then every mode)
                 and --sim (bot-only balance runs)
  tests_net.cpp  the network part of --selftest: a real server on a free local port, and test sockets
  net.*          HTTP + WebSocket server on raw sockets, with connection limits and timeouts, which
                 pages may connect (and which count as its own), the addresses it believes behind a
                 proxy, the HTTP allowance per address, and the join token's guard against guessing
  defs.*         DATA: skills, food polygons and mutations, colours, the TankDef / GunDef types
  defs_build.hpp the gun builder and reusable gun templates the class lists are written in
  defs_tanks.cpp the 175 playable classes and the upgrade tree
  defs_bosses.cpp dominators, protectors, closers, bosses (the Polygon Kings among them) and the other
                 computer-controlled classes
  room.hpp       one arena (class Room), the entity, client and constants it uses
  room.cpp       the arena itself: setup for a mode, the entity list, the tick loop, closing and restart
  map.cpp        maze and Siege maps, the four parts of a portal map, where each mode's pieces stand,
                 walls (collision and line of sight), teams, bases, dominators
  combat.cpp     spatial grid, tank / projectile / drone ticks, guns, turrets, collisions, damage, movement
  status.cpp     status effects: applying them (stacking, the two-effect limit, resistances), damage over time,
                 Leech tethers, toxic clouds, Wildfire's jump, Meteor's sparks
  spawning.cpp   tanks, levels, score and stats, polygons and their growth, bot and polygon populations,
                 the rewards for destroying a tank
  rush.cpp       the bosses that visit every arena, sanctuaries, and which bosses the waves of Boss Rush and
                 Endless Boss Rush bring
  sandbox.cpp    the Sandbox panel's commands, the operator tools (also a developer's anywhere), its host, pruning
  moderation.*   staff tokens and roles, bans and the ban file, the word filter, chat reports and the staff
                 log; chat lines and team chat, the $ commands, the whole-server leaderboard
  session.cpp    players joining and leaving, their packets (onMessage), the dominator key, idle players,
                 the developer-code guard, keeping a tank for a tab that comes back
  room_internal.hpp  the few tables those room files share (bot names, the boss table)
  modes.cpp      the bounty on the leader and the rules of Tag, Battle Royale, Mothership, King of the Hill,
                 Siege and Capture the Flag
  assault.cpp    Assault (D-Day): its two hand-drawn maps, the fortress door, captures, the clock, the sanctuary
  portal.cpp     the Portal versions: the four parts, wormholes opening, closing and sending tanks through,
                 and how bots find their way through them
  ai.cpp         bots (plans and builds, targeting, kiting, dodging, maze pathfinding, mode objectives),
                 dominators, base protectors, arena closers, bosses
  proto.cpp      wire protocol: JSON for rare events, a binary snapshot every tick
  util.hpp       Vec2, RNG, byte reader/writer
public/          the browser client (no game rules), six scripts sharing one scope, loaded in this order:
  game.js        shared state, and starting everything once the page has loaded
  settings.js    the player's settings (kept in the browser) and the Settings panel
  net.js         the WebSocket connection and decoding the packets
  render.js      colour helpers, the colour themes, drawing primitives, frame(), movement prediction
  hud.js         minimap, the leaderboard's views, upgrade bar, class picker, skill panel, banners,
                 the Sandbox panel and the operator tools
  input.js       keyboard, mouse and touch, key bindings, the start screen, the Controls panel, team chat,
                 the server picker and What's new
  servers.json   the server picker's list (only this page's own server as shipped)
  index.html, style.css
tests/net_sync.js                   optional: public/net.js against the real server in Node (make test-client)
.github/workflows/build.yml         builds and self-tests on Linux, macOS, Windows; publishes releases
Dockerfile                          container image for hosting
```

The server ticks each arena 30 times a second: input and AI, collisions on a spatial grid, movement,
deaths, then a binary snapshot to each player of what is inside their field of view (`--snapshot-rate`
can send one every second or third tick instead; polygons that sit still are left out of most of them).
The client interpolates and draws, and predicts only where your own tank is about to be. Arenas with
nobody connected are frozen, so an idle server uses no CPU (one where a tank still waits for its player, or
a Sandbox that has yet to go back to how it started, runs on until that is done); with `--threads` busy arenas tick side by side.

## Known limits

- Movement prediction covers only your own tank's movement. Shots, hits and everything else still wait
  for the server, so a far server still feels slower than a near one.
- No accounts or anti-cheat beyond the server validating every input. Moderation is by address: people
  behind one router (or one IPv6 /64) share a ban, and behind a reverse proxy it needs `--trust-proxy`. Temporary bans
  and staff sign-ins end when the server restarts.
- Staff type `$` commands into the chat box, which the browser only opens while their tank is in play
  and chat is on: on a server started with `--no-chat` the commands cannot be typed.
- The server picker reads every other server's `/status` and `/changes.md` from the page, so on an
  HTTPS page every server in `servers.json` needs an `https://` address. Servers in one list should run
  the same version of the game.
- Touch controls are basic (though they now cover every key a phone does not have).
- Balance was tuned from bot-versus-bot simulations, not from human play. The 77 classes added in the
  second version have had far less tuning than the first 43. `./polyrift --sim ffa 180` prints kills and
  deaths by class; in such runs the Necromancer line is still far behind every other class, and the
  classes that fire in all directions (Quadruplex, Cyclone, Bent Double) lose most of their fights.
- The numbers of the newer modes (Mothership health, the health of Siege's gates and Citadel, the
  hill's points, the Battle Royale timings) were set from bot-only games. Among bots the Siege
  attackers win about half the games (docs/CHANGES_ARCHIVE.md has the figures), and about two Mothership games
  in three are decided on time rather than by a kill.
- The class list follows the Arras-style tree as I know it. It is not a guaranteed
  match for the live game, which changes often. Some mechanics are simplified:
  classes with a second weapon fire everything together instead of using a separate alt-fire key.
- The status effects, the 24 elemental classes and the bosses added with them (the six elemental bosses,
  the other celestials, Amun, the new terrestrials, mysticals, nest bosses, Delta elites, Legions, Sentries
  and Nemesis) were designed from a written plan and tuned only against bots (`--sim`): among bots most
  elemental classes land in the middle of the table; Miasma is the weakest, partly because bots step round
  its toxic clouds by design.
  Like the rest of the game, this update's code was written by hand; some of its ideas were suggested by AI
  (see workflow_and_ai_declaration.md).
- The bosses added in the third version (the five extra elites, Elite Skimmer, the rogues, the nesters,
  the mysticals, the terrestrials, Theia, Nyx, the rogue celestials, Ragnarok, the Legionary Crasher
  and Bob) share their names and general idea with Arras, but their weapons, health and rewards were
  designed here and tuned only against bots.
- **A team of bots wins most of its games of Boss Rush.** Twelve bots alone won 13 of 18 games (`--sim rush
  120`, six seeds; 31 to 47 minutes a win) and lost the other five in waves 16 to 19; the version before won 16 of 18, the one with the Polygon Kings, three updates ago, 10.
  In Endless Boss Rush the first game of each seed lasted 31 to 47 waves (34 to 42 in the version before). The kings were checked by the self-test but not tuned one by one.
- Engine Acceleration raises a Smasher's acceleration and, because of how movement works here, its
  top speed with it.
- The Whirlwind line, the twelve new level-45 classes, Odin and the Riftwarden were checked by the
  self-test but not tuned. In one two-hour bot-only FFA (`--sim ffa 120`, one seed) the twelve new
  main-tree classes sat mostly above the median K/D of 0.57 (Nimrod 2.9, Revolver 2.2), while the
  Whirlwind line's level-45 classes managed 10 kills for 75 deaths between them (6 to 10 kills for 46 to 55
  deaths in three such runs of this version); bots do not yet play
  satellites well, and the classes may need buffs. Run several seeds before trusting either figure.
- One process handles roughly 600 connections (see HOSTING.md for what to do beyond that).
