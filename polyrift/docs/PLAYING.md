# Polyrift: complete guide to downloading and playing

This guide takes you from the GitHub page to playing, step by step. It is written for people who
have never used GitHub or built a program before.

Wherever you see `YOUR-NAME/polyrift`, use the address of the GitHub repository you are on.

**Contents**

1. [What you are getting](#1-what-you-are-getting)
2. [Open the GitHub page and choose a download](#2-open-the-github-page-and-choose-a-download)
3. [Get it running: Windows](#3-get-it-running-windows) · [macOS](#3-get-it-running-macos) · [Linux](#3-get-it-running-linux)
4. [Open the game in your browser](#4-open-the-game-in-your-browser)
5. [How to play](#5-how-to-play)
6. [Play with other people](#6-play-with-other-people)
7. [Change the settings](#7-change-the-settings)
8. [Stop, update, remove](#8-stop-update-remove)
9. [If something goes wrong](#9-if-something-goes-wrong)
10. [Common questions](#10-common-questions)

---

## 1. What you are getting

Polyrift has two parts:

- **The server**: one small program (`polyrift.exe` on Windows, `polyrift` elsewhere). It runs the whole game.
- **The game screen**: an ordinary web page that the server hands to your browser.

So playing always means the same two actions: **start the server, then open a web address in your browser.**
On your own computer that address is **http://localhost:3000**. "localhost" just means "this computer".

Nothing is installed into your system, you do not need a GitHub account, and bots fill the arenas so
you can play alone. You only need the internet to download it.

If someone else is already running a server and gave you an address, you do not need any of this:
type their address into your browser and skip to [step 5](#5-how-to-play).

---

## 2. Open the GitHub page and choose a download

Open the repository page (`https://github.com/YOUR-NAME/polyrift`). You will see a list of files and
folders (`src`, `public`, `docs`, `README.md` …). There are two things on that page you can download:

| | **Way A: the ready-made program** | **Way B: the source code** |
| --- | --- | --- |
| Where | **Releases**, in the right-hand column (on a phone: below the file list) | The green **Code** button above the file list → **Download ZIP** |
| What you get | The program already built, plus the `public` folder | The code only; you build the program yourself |
| Effort | Unzip and run | Install a free compiler once, then two or three commands |
| Choose it when | You just want to play | Releases is empty or says "No releases published", your computer is not listed there, or you want to change the game |

Files under Releases are named by system:

| Your computer | File to download |
| --- | --- |
| Windows (64-bit) | `polyrift-windows-x64.zip` |
| Mac with Apple Silicon (M1 or newer) | `polyrift-macos-arm64.tar.gz` |
| Linux, 64-bit Intel/AMD | `polyrift-linux-x64.tar.gz` |
| Intel Mac, Raspberry Pi, anything else | No ready-made file: use Way B |

Now follow the section for your system.

---

## 3. Get it running: Windows

### Way A: ready-made program

1. On the repository page click **Releases**, open the newest one, and under **Assets** click **`polyrift-windows-x64.zip`**.
2. Open your Downloads folder, right-click the zip → **Extract All** → **Extract**.
3. Open the extracted `polyrift` folder. It contains `polyrift.exe` and a `public` folder. **Keep these two together.**
4. Double-click **`polyrift.exe`**.
   - A blue box "Windows protected your PC" may appear, because the program is not signed by a company. Click **More info**, then **Run anyway**.
   - Windows Firewall may ask about network access. Tick **Private networks** and click **Allow** if friends will join; if you play alone you can click Cancel.
5. A black window opens and prints `Polyrift server running`. **Leave this window open while you play.**

Continue at [step 4](#4-open-the-game-in-your-browser).

### Way B: build from the source code

Do this once:

1. Install **Visual Studio Community** (free) from visualstudio.microsoft.com. When the installer shows a list of "workloads", tick **Desktop development with C++** and install. It is a large download.
2. On the repository page click the green **Code** button → **Download ZIP**.
3. Right-click the downloaded zip → **Extract All**. You get a folder called `polyrift-main`.

Build and start:

1. Open the Start menu, type **Developer PowerShell for VS**, and open it.
2. Go into the folder. Adjust the path if you extracted it somewhere else:

   ```
   cd $HOME\Downloads\polyrift-main\polyrift-main
   ```

   (Extract All usually makes a folder inside a folder with the same name. If the command fails, try with `polyrift-main` only once. You are in the right place when `dir` lists `README.md`, `src` and `public`.)
3. Build the program. The first line prepares, the second compiles; together they take a minute or two:

   ```
   cmake -S . -B build
   cmake --build build --config Release
   ```

4. Start the server:

   ```
   build\Release\polyrift.exe
   ```

It prints `Polyrift server running`. Leave the window open and continue at [step 4](#4-open-the-game-in-your-browser).
Next time you only need to start `build\Release\polyrift.exe` (double-clicking it works too).

---

## 3. Get it running: macOS

### Way A: ready-made program (Apple Silicon only)

1. On the repository page click **Releases**, open the newest one, and download **`polyrift-macos-arm64.tar.gz`**.
2. In Downloads, double-click the file. A `polyrift` folder appears.
3. Open **Terminal** (press Cmd+Space, type `Terminal`, press Return) and run these three lines:

   ```
   cd ~/Downloads/polyrift
   xattr -dr com.apple.quarantine .
   ./polyrift
   ```

   The second line tells macOS to stop blocking a program that came from the internet and is not
   signed by a registered developer. If macOS still refuses, use Way B.

It prints `Polyrift server running`. Leave Terminal open and continue at [step 4](#4-open-the-game-in-your-browser).

### Way B: build from the source code (any Mac)

Open **Terminal** and run these lines one at a time:

```
xcode-select --install
```

A box appears offering to install the command line developer tools. Click **Install** and wait for
it to finish (only needed once). Then:

```
cd ~/Downloads
git clone https://github.com/YOUR-NAME/polyrift.git
cd polyrift
make
./polyrift
```

(If you used **Code → Download ZIP** instead of `git clone`, double-click the zip and use
`cd ~/Downloads/polyrift-main` before `make`.)

It prints `Polyrift server running`. Leave Terminal open and continue at [step 4](#4-open-the-game-in-your-browser).

---

## 3. Get it running: Linux

### Way A: ready-made program (64-bit Intel/AMD)

Download **`polyrift-linux-x64.tar.gz`** from **Releases**, then in a terminal:

```
cd ~/Downloads
tar xzf polyrift-linux-x64.tar.gz
cd polyrift
./polyrift
```

The file is built on Ubuntu 24.04. On an older distribution it can fail with a `GLIBC` version
error; if so, use Way B.

### Way B: build from the source code (any Linux, including Raspberry Pi)

Install the compiler once:

| Distribution | Command |
| --- | --- |
| Ubuntu, Debian, Mint, Raspberry Pi OS | `sudo apt install build-essential git` |
| Fedora | `sudo dnf install gcc-c++ make git` |
| Arch, Manjaro | `sudo pacman -S base-devel git` |

Then:

```
git clone https://github.com/YOUR-NAME/polyrift.git
cd polyrift
make
./polyrift
```

It prints `Polyrift server running`. Leave the terminal open and continue below.

---

## 4. Open the game in your browser

1. With the server window still open, start your web browser.
2. In the address bar type **`http://localhost:3000`** and press Enter.
3. The menu appears with a live game running behind it. Type a name, pick a mode, press **Play**.
   (If the person running the server has listed several servers, a **Server** list sits above the
   modes, with how many people play on each and how quick it is to reach: the lowest "ms" feels best.)

If the page does not load, see [step 9](#9-if-something-goes-wrong).

---

## 5. How to play

- **Goal:** shoot polygons and other tanks to earn score. Score raises your level, up to 45.
- **Level up fast:** hold **N** and your tank levels up for free, to level 45. On a touch screen, tap **Level up**.
- **Skill points:** levelling up gives points to spend on ten skills (bottom-left), 42 in total at level 45. Press the number shown next to a skill, or click its **+**. Hold **M** and press the number to fill a skill in one go. The Smasher classes have only five skills, but each takes 10 points instead of 9.
- **Classes:** at levels 15, 30 and 45, boxes appear top-left. Click one to turn your tank into that class. There are 175 classes; hold **T** to see them all and which ones you can still reach.
- **Satellites:** the Whirlwind (from Basic at level 15) and its upgrades have no barrel. Balls of energy circle the tank and hurt whatever they touch: drive into your enemies. Hold the fire button to widen the circle, right click or Shift (the **Draw in** button on a phone) to pull it in. The balls always spread out evenly round their circle.
- **Status effects:** the Alchemist line (from Basic at level 15) fires elemental rounds: Poison, Burn, Frost, Shock, Acid and Leech. Each shows on the tank it hits (bubbles, embers, a cyan ring, sparks, a lime haze, a crimson tether), and the effects on your own tank are named at the top of the screen. A tank carries at most two at once. A Healer's repair shot takes half a second off Poison and Burn.
- **Sentries:** small turret bosses that guard the pentagon nest in the middle of the map, two at most. They come back now and then (not in Boss Rush, where a few open wave 1 instead). A green one is **shiny**: tougher, and worth ten times as much.
- **Drones:** a drone class keeps its drones when it upgrades. The Necromancer classes, which make drones out of the squares they destroy, start with three or four.
- **Health and shield:** health comes back slowly, and three times faster once you have gone ten seconds without being hit. Your shield (the thin light-blue bar) starts to refill 3 seconds after the last hit; points in Shield Regeneration shorten the wait and speed both up.
- **The leader:** the tank that has earned the most score has a **bounty** on it. A gold star shows it on everyone's minimap, a crown sits on its name, and an arrow at the edge of your screen points towards it (but not while it is invisible). Destroy the leader and you are paid a quarter of its earned score on top of the usual reward (shared with whoever helped).
- **Free levels are worth nothing to others:** levels from the level-up key (and the levels you are given in the Sandbox) are free. Destroying a tank pays half of the score it *earned*, so a tank that only held the level-up key, bots included, pays very little.
- **Bosses:** every few minutes big computer-controlled bosses arrive, one at a time or two or three together. A diamond in the boss's colour on the minimap shows where each one is. Its reward (30,000 or more) is shared between everyone who damaged it. A triangle-shaped boss can be hit on the tips of its corners too.
- **Polygon Kings:** bosses that look like the polygons, from the Egg King to the Present King, each in five tiers (the number in the name). A 1 is about as strong as an elite crasher, a 5 stronger than most celestials. You meet them in Boss Rush and Endless Boss Rush, and can call one in the Sandbox.
- **Score and assists:** a polygon, a tank or a boss pays everyone who damaged it, by how much damage they did. The last hit gets the kill (two tanks that destroy each other at the same moment both get theirs); others who did a real part get an assist. The red bar beside your score counts kills, assists and boss kills (**P** hides it).
- **Polygons:** besides squares, triangles and pentagons there are hexagons, and every shape also comes in Beta, Alpha and Omega sizes. Pink **crashers** chase and ram you. A glowing polygon is a rare mutation worth a great deal: shoot it. Rarer still are heptagons, octagons and nonagons (most often in the nest), and small gems, jewels, cubes, tesseracts and presents that are worth far more than their size. Sometimes small shapes come in a ring of four to seven.
- **Base protectors:** in team modes, each base has protectors that cannot be hurt. Their drones barely hurt but knock enemies far away from the base. In Boss Rush the four corners belong to the bosses, and the protector there is an Anti-Tank Machine Gun: it shoots to kill.
- **Dominators:** the Gunner cannot see far but shreds anything close; the Destroyer sees twice as far and kills with one slow shot; the Trapper lays traps all the time; the Bastion, the one with a dashed ring round it, takes only a tenth of the damage from shots fired by a tank outside that ring, and its heavy shell reaches far. Attack a Gunner from long range, keep moving against a Destroyer, and against a Bastion get inside the ring and circle it: its barrel turns too slowly to follow you.
- **Mazes:** every maze game rolls a new wall layout, named on the "NEW GAME" banner.
- **Arena closers:** when a round ends, yellow arena closers hunt down everyone left. They cannot be hurt. After that a new round starts and all scores go back to zero.
- **Leaderboard:** click its title to switch between every tank, real players only, the bosses in the arena (with their health) and the best players of the whole server (the Sandbox and developers are left out of that one).
- **Chat:** press Enter, type, Enter again. In team modes, **Tab** in the chat box sends to your team only (or start the line with `/t `). If someone breaks the rules, type `$report` and a reason: the last ten minutes of chat are saved for the server's staff. `$help` lists the commands you can use. The chat hides swear words, also when they are written in a disguised way or with a letter held down. All the tabs of one network share an allowance of lines, so a busy household may have to wait a moment now and then.
- **Dying:** you respawn with part of your score. Press Enter.

The start screen lists eight **slots** in a box you can scroll up and down. Each slot switches between modes:

| Slot | Plays |
| --- | --- |
| 1 | FFA, Maze, Portal FFA, Portal Maze |
| 2 | 2 Teams, 4 Teams, and their Maze, Portal and Portal Maze versions |
| 3 | Domination, Maze Domination, Portal Domination, Portal Maze Domination |
| 4 | Mothership and Capture the Flag, and their Maze, Portal and Portal Maze versions |
| 5 | Siege, Assault, Portal Assault |
| 6 | Boss Rush and Endless Boss Rush, and their Maze, Portal and Portal Maze versions |
| 7 | Tag, Battle Royale, King of the Hill, Maze Tag, Maze Battle Royale, Maze King of the Hill, and the Portal and Portal Maze versions of Battle Royale and King of the Hill |
| 8 | Sandbox |

Each row shows the slot's number, what it is playing now and how many people are playing there. A slot picks again at random when its game ends (FFA, Maze, Teams and Tag restart every 45 minutes; the Sandbox never ends).

| Mode | Rules |
| --- | --- |
| FFA | Everyone against everyone. The centre has the most valuable polygons. |
| Maze | FFA inside a random maze. Walls stop bullets. |
| 2 Teams / 4 Teams | Shoot the other colours. Enemy bases hurt you, so stay out. |
| Maze Domination | Domination, but inside a maze. |
| Boss Rush | Everyone is on the same team. Bosses come in 20 waves and walk towards your four sanctuaries (the blue squares on the minimap). Destroy every boss to start the next wave. The bosses arrive in the four corners, and nobody can attack them there. Keep off the pink ground: the dark square burns you and swallows your shots, and on the paler ground round it a gun that cannot be destroyed opens fire on you. A tank that stays there is gone within three seconds. Wait outside for the bosses to walk out. Every game brings different bosses. Wave 1 has a few small Sentries, and each wave has lesser bosses, Polygon Kings among them. From wave 5 on every second or third wave also has a giant special boss: a terrestrial or a celestial at first, from wave 12 perhaps the Legionary Crasher or a rogue celestial, sometimes two giants at once, and in wave 20 always one of the four eternals (Kronos, Amun, Odin or Ragnarok). Late waves may bring the Riftwarden uninvited. You win by clearing wave 20. A destroyed sanctuary turns yellow and stops working, and its traps vanish; shoot the yellow sanctuary until it breaks to get it back. If all four are yellow, nobody can respawn and a 30-second countdown starts: restore one in time or the game is lost, even if the last boss of the wave falls meanwhile. You respawn beside a blue sanctuary, and standing near one heals you. The Healer classes can repair team-mates and sanctuaries. |
| Domination | Two teams. Destroy a yellow dominator turret to capture it (its old traps vanish); a captured one must be knocked back to yellow before the other team can take it. The team that holds all four wins the game; the arena then closes and a new game starts. |
| Mothership | Two teams and no bases: you spawn beside your team's **Mothership**, a big tank with twenty drones. Destroy the other team's to win. Stand beside yours and press **F** to drive it (move, aim, and click to send its drones); F again gives it back to the computer and puts your tank beside it. It stays within reach of its starting place whoever drives it, and a team-mate who presses F beside it takes over once you have had it for a minute. It never repairs itself, but Healers can mend it. After 15 minutes the Mothership in better shape wins. Two that are level then, or that fall at the same moment, make a draw. |
| Siege | Blue attacks, Green defends. The map is always the same: three walls from edge to edge, each with one gap, and a **gate** (a big dominator) standing in the gap. Behind the last wall is the **Citadel**. Blue has to destroy gate 1, then gate 2, then gate 3, then the Citadel; anything that wears a ring cannot be hurt yet. Green's tanks drive straight through their own gates, Blue's cannot pass until the gate is destroyed. A destroyed gate shrinks, stops firing and lets everyone through. The clock starts at 4:00, and every gate adds 2:30 (but the clock never shows more than 5:00 after a capture). If it reaches 0:00 while Blue is still hitting the gate or the Citadel, the game goes on in **overtime**: Blue must keep hitting it, because five seconds without a hit ends the game and Green wins. You respawn near the fighting: Blue behind the last gate it took, Green behind the gate being attacked. Above the minimap you see a box for every gate (filled once it is taken), the clock, and what to do; an arrow at the edge of the screen points to the gate or Citadel to fight over. |
| Maze versions | The mode's own rules inside a random maze. Walls stop tanks and bullets. In the maze Boss Rush the bosses float over the walls; their shots do not. |
| Portal versions | The map is four parts with walls between them, mirror images of each other. The only way into another part is a **wormhole**: a swirling hole that opens at a random place, four at a time (one in each part), stays open for half a minute or so, then closes and opens somewhere else. Drive into one and you come out of the one with the **same colour** in another part, still moving the same way, with your drones. A dashed rim means it is opening or closing: nothing goes through yet. After a trip you wait two and a half seconds before the next. They show on the minimap too. In Portal King of the Hill the hill moves to another part every 45 seconds (the screen counts down the last ten); in Portal Battle Royale each part has its own circle; in Portal Mothership and Capture the Flag the two teams' Motherships and flags are in opposite parts. |
| Assault | D-Day. Blue comes from the top; Green holds the fortress in the bottom half (it is tinted green on the map). Six dominators guard it, and in the middle of Green's spawn stands the **sanctuary** behind a **door** (the green bars). Green drives through its own door; Blue cannot. Destroy a dominator to capture it (Green can win it back the same way); walls between neighbouring dominators mean you cannot do it from inside another one. When Blue holds all six, the door opens and the sanctuary can be destroyed: that wins for Blue. Green wins when its ten-minute clock runs out, but the clock **stops** while Blue holds at least three dominators. Blue usually has more players than Green. Portal Assault has two fortresses, each with its own door and sanctuary, in the bottom two parts: Blue must destroy both. |
| Capture the Flag | Two teams. Drive over the enemy flag to pick it up, then carry it to the circle where your own flag stands. Carrying a flag makes you 15% slower and shows you on everyone's map. If the carrier is destroyed the flag lies there: an enemy can pick it up, a team-mate touching it sends it home, and after 20 seconds it goes home by itself. First team to 3 captures wins; after 15 minutes the higher score wins, and a level score plays on until the next capture. |
| Endless Boss Rush | Boss Rush that never ends. The first 20 waves have their big bosses on fixed waves: a celestial on 5, 10 and 15, terrestrials on 8 and 14, the Legionary Crasher on 12, a rogue celestial on 17, an eternal on 19 and Ragnarok on 20. From wave 21 **anything goes**: any boss in the game can come, in any company, even the same one twice. Wave 21 starts gently (a few bosses with about a fifth of their health); after that there are slowly more of them, up to eight, and their health doubles every 20 waves. There is no victory: see how many waves you clear before the sanctuaries fall. The server keeps the record. |
| Tag | Four teams, no bases. When another team destroys you, you **join that team**. The team that has collected everyone wins, or the biggest one when the 45 minutes are up (a draw if the biggest teams are level). |
| Battle Royale | Free-for-all with no respawns. First about 40 seconds in which nobody can hurt anybody: use them to level up (hold **N**) and pick a class. A message tells you when ten seconds are left. If you are alone there the battle waits, and begins ten seconds after a second tank arrives. Then a circle appears and shrinks for four minutes. Outside it you burn, and arena closers hunt you. The last tank alive wins. If you join after the battle has begun you watch it and play the next one. |
| King of the Hill | Two teams. The circle in the middle is the hill. While only your team is on it, your team scores a point every second. First to 150 wins. |
| Sandbox | A place to try things. Hold **N** to level up, press **T** and click any class, and use the panel under the leaderboard to spawn polygons and bosses, clear them away, set your level, add bots or switch damage to your tank off. Click the boss's name on the panel to see every boss at once and pick one. Its tools also teleport your tank with its drones (choose **Teleport**, then click on the map), remove what you click on, build or knock down walls, make you vanish from the other teams, make your tank bigger or smaller, and set any skill. Esc cancels a tool that waits for a click, and closes the list of bosses. On a phone, tap the map instead of clicking, or tap **Cancel**. A vanished tank stays hidden even when it is hit. While you cannot be damaged, have vanished or are bigger than normal, you and other players pass through each other and cannot hurt each other. **F** spawns the chosen polygon under the cursor, **G** the chosen boss. If other people are in the Sandbox too, you can only send away the bosses and bots you added yourself, and only the **host** (the player who has been there longest: the panel shows "Sandbox · host") can clear the map, change the bots' skill, remove things or build walls. When everybody has left, the Sandbox tidies itself up after 30 seconds: walls, bosses and bots are gone and the polygons are back. |

| Input | Action |
| --- | --- |
| WASD or arrow keys | Move |
| Mouse | Aim |
| Left click or Space | Shoot |
| Right click or Shift | Drone classes: push drones away from the cursor |
| Right click or Shift | Falcon, Eagle, Vulture and Phoenix: fire the front barrel. For these four, left click or Space fires only the thrusters at the back, and autofire (E) does not fire the front barrel |
| E | Autofire on/off |
| C | Autospin on/off |
| R | Override on/off: with it on, auto-turrets and drones do nothing by themselves and only shoot where you aim while you fire |
| V | Reverse tank: your tank faces away from the cursor |
| B | Reverse mouse: the right button shoots, the left one is the second action |
| 1 to 9, 0 | Spend a skill point |
| Hold M and press a number | Fill that skill with every point that fits |
| Y, U, I, H, J, K | Pick the first to sixth upgrade box |
| Hold N | Level up for free |
| Hold T | Show the class tree |
| Right click or Shift | Hunter, Predator and the other Hunter classes: zoom towards where you aim. Desmos, Helix and their upgrades: mirror the wave. Whirlwind and its upgrades: pull the satellites in (holding the fire button pushes them out) |
| F | Domination, Siege and Assault: stand beside one of your team's dominators and press F to take control of it; press again to leave. Your tank comes back where you left it, with the health it had (it is not repaired) and no spawn protection, and the key then rests for ten seconds. Kills you make from the seat count as yours, and so do the traps and shots your own tank still has out. The key does not work just after you were hit, or while you are poisoned, burning or leeched. (In Siege this is for the defenders only: a gate the attackers have destroyed cannot be controlled. In Assault both sides can, and Green can sit in its sanctuary while it stands.) Mothership: stand beside your team's Mothership and press F to drive it; press again to leave. (In the Sandbox, where there is nothing to sit in, F spawns a polygon instead.) |
| T, F, G | Sandbox: T opens the class picker (click any class; on a phone, tap **More**, then **Classes**), F spawns the polygon chosen on the panel under the cursor, G the boss |
| Hold O | Self-destruct and spawn again. Only works while you are still spawn-protected: your tank blinks for three seconds after spawning, or for up to twenty if you do not move or fire. Firing ends it at once, and so does sending drones somewhere with right click or Shift. Until then your drones wait beside you and cannot hurt anything |
| P | Kill bar on/off |
| L | Show latency |
| Q, Z | Save a screenshot; start or stop recording a video |
| Enter | Play / respawn. In the game: open the chat box, type one line (up to 80 characters), Enter sends it, Esc cancels. Your tank does not move while the box is open. Tab in the box: team chat on or off (team modes) |
| Click the leaderboard's title | Show another list: everyone, players, bosses, the whole server |
| Click the boss's name on the Sandbox panel | Show every boss at once; click one to choose it |
| Esc | Close the list of bosses, or cancel a Sandbox tool that is waiting for a click on the map |
| X | Hide or show chat |
| Touch screen | Left thumb moves, right thumb aims and shoots, tap **+** and class boxes. Buttons beside the map: the class's second action (Barrel, Zoom, Mirror, Repel or Draw in, and no button for a class without one; tap to switch it on, tap again to switch it off), **Chat**, and **More**. More folds out a row: **Autofire**, **Autospin**, **Override** and **Reverse** (the same switches as E, C, R and V), **Classes** (in the Sandbox, and for a developer: pick any class), the dominator key (**Control**, **Drive** or **Leave**; it shows only beside a dominator or Mothership your team holds), **Destruct** (only while spawn-protected; tap it, then tap **Sure?**) and **Full screen** (not on every phone). **Less** folds it away |

To change a key, click **Controls** on the start screen, click the key and press the new one.

**Settings**, beside Controls, changes how the game looks and feels, and your browser remembers it:

- **Look:** 14 colour themes (Dark, Night, Neon, High contrast, Greyscale and more), outlines, sharp corners, the grid (or a hexagonal one), a coloured nest, the shield in a bar of its own, health bars in the tank's colour, and the shape of traps.
- **Screen:** hide the leaderboard, minimap, names, scores, health bars or upgrade boxes (handy for recording videos), turn on a crosshair, and make the whole HUD smaller or larger.
- **Performance:** on a slow phone or Chromebook choose **Low** resolution and switch off glows and swirls.
- **Network:** "Predict my movement" makes your own tank react at once even on a far-away server (on by default); "Smooth movement" and "Smooth camera" trade a little delay for smoothness.
- **Chat:** hide swear words in other players' lines.

**What's new**, beside Settings, lists what changed in the latest updates of the game.

---

## 6. Play with other people

Only **one** person runs the server (the "host"). Everyone else just opens the host's address in a
browser, on a computer, phone or tablet, and lands in the same arenas.

### On the same Wi-Fi or network

1. The host starts the server as above.
2. The host finds the computer's local address:

   | Host system | How |
   | --- | --- |
   | Windows | Open Command Prompt, run `ipconfig`, read **IPv4 Address** (looks like `192.168.1.23`) |
   | macOS | In Terminal: `ipconfig getifaddr en0` |
   | Linux | In a terminal: `hostname -I` (use the first address) |

3. Everyone else types `http://THAT-ADDRESS:3000`, for example `http://192.168.1.23:3000`.

`localhost` only works on the host's own computer. Everyone else must use the host's address.

If it does not load for the others:

- **Windows host:** the firewall must allow the program on Private networks. To fix it afterwards: Windows Security → Firewall & network protection → Allow an app through firewall → tick `polyrift`.
- **Linux host with a firewall:** `sudo ufw allow 3000/tcp` (Ubuntu) or `sudo firewall-cmd --add-port=3000/tcp` (Fedora).
- **macOS host:** if asked whether to accept incoming connections, choose **Allow**.
- Some school, hotel and guest networks stop devices from reaching each other. Nothing in the game can change that.

### With friends somewhere else

They cannot reach a home computer unless the host sets up port forwarding on the router, which
exposes the home internet address. To play across the internet, run the server on a rented machine
instead; **[HOSTING.md](HOSTING.md)** explains how.

### On phones and tablets

Open the host's address in the phone's browser and turn the phone sideways.

---

## 7. Change the settings

Settings are words typed after the program name when you start the server.

- **Windows:** open the folder that contains `polyrift.exe`, click the address bar at the top of the window, type `cmd` and press Enter. Type the command in the black window that opens.
- **macOS / Linux:** type the command in the terminal, in the project folder.

| You want | Windows | macOS / Linux |
| --- | --- | --- |
| Everyone starts at max level, to try any class at once | `polyrift.exe --start-level 45` | `./polyrift --start-level 45` |
| No bots, just you and friends | `polyrift.exe --bots 0` | `./polyrift --bots 0` |
| More bots | `polyrift.exe --bots 25` | `./polyrift --bots 25` |
| Easier or harder bots (`easy`, `normal`, `hard`, or `mixed` for some of each) | `polyrift.exe --bot-level hard` | `./polyrift --bot-level hard` |
| Turn off the free level-up key | `polyrift.exe --free-level 0` | `./polyrift --free-level 0` |
| No bosses (or more often: use a small number of minutes) | `polyrift.exe --boss-minutes 0` | `./polyrift --boss-minutes 0` |
| See the rare mutated polygons often (0 turns them off) | `polyrift.exe --mutations 20000` | `./polyrift --mutations 20000` |
| FFA, Maze, Teams and Tag restart (and re-roll their mode) every hour instead of every 45 minutes | `polyrift.exe --arena-minutes 60` | `./polyrift --arena-minutes 60` |
| Choose the modes yourself, with no random switching | `polyrift.exe --slots ffa,2tdm,dom,rush,ctf,sandbox` | `./polyrift --slots ffa,2tdm,dom,rush,ctf,sandbox` |
| Only one arena, always Boss Rush | `polyrift.exe --slots rush` | `./polyrift --slots rush` |
| Practise alone against hard bots in a Battle Royale | `polyrift.exe --slots br --bot-level hard` | `./polyrift --slots br --bot-level hard` |
| A different port (then browse to `http://localhost:8080`) | `polyrift.exe --port 8080` | `./polyrift --port 8080` |
| Give yourself admin powers (kick, ban, close arenas; type the token into the code box under **server owner**, then `$help` in chat) | `polyrift.exe --admin-token pick-a-long-token` | `./polyrift --admin-token pick-a-long-token` |
| A friend as moderator (kick, bans of up to a day) | `polyrift.exe --mod-token another-long-token` | `./polyrift --mod-token another-long-token` |
| Your own list of words to hide in chat and names (one word a line in a text file) | `polyrift.exe --word-filter words.txt` | `./polyrift --word-filter words.txt` |
| Use less internet: 15 updates a second instead of 30 | `polyrift.exe --snapshot-rate 15` | `./polyrift --snapshot-rate 15` |
| No chat between players | `polyrift.exe --no-chat` | `./polyrift --no-chat` |
| Never send idle players back to the start screen (the default is after 3 minutes) | `polyrift.exe --idle-seconds 0` | `./polyrift --idle-seconds 0` |
| More than 6 devices from one network | `polyrift.exe --max-per-ip 0` | `./polyrift --max-per-ip 0` |
| Only this computer may connect | `polyrift.exe --bind 127.0.0.1` | `./polyrift --bind 127.0.0.1` |
| List every setting | `polyrift.exe --help` | `./polyrift --help` |

The mode names for `--slots` are `ffa maze 2tdm 4tdm dom mazedom mother siege assault ctf rush endless tag br koth sandbox`.
Put `maze` and/or `portal` in front of a name for its other versions (`maze2tdm`, `portalffa`, `portalmazedom`);
Siege and the Sandbox have one version only, and Assault no maze version.
A comma starts a new slot; a `/` between two modes makes one slot switch between them at random.

Settings can be combined: `polyrift.exe --bots 0 --start-level 45`.

**Windows shortcut:** in the folder with `polyrift.exe`, create a text file, put one line in it such
as `polyrift.exe --bots 25`, and save it as `start.bat`. Double-click `start.bat` to start with those settings.

While the server runs, `http://localhost:3000/#gallery` shows every tank class on one page.

---

## 8. Stop, update, remove

**Stop:** close the server window, or click it and press Ctrl+C. The browser tab shows
"Connection lost" until you start the server again.

**Start again later:** repeat only the last action of step 3 (double-click `polyrift.exe`, or run
`./polyrift` in the folder), then open `http://localhost:3000`.

**Update to a newer version:**

| How you got it | How to update |
| --- | --- |
| Ready-made program | Download the newest release and replace the old folder |
| `git clone` | In the project folder run `git pull`, then build again (`make`, or the two `cmake` lines on Windows) |
| Download ZIP | Download the ZIP again and build it again |

Stop the old server first: two servers cannot use the same port.

**Remove:** delete the folder. The game writes nothing outside it (inside it, a server with staff
writes `bans.txt` and a `logs` folder). Your browser remembers the name you typed and your settings;
clearing that site's data removes them. (Visual Studio, if you installed it only for this,
is removed from Windows Settings → Apps.)

---

## 9. If something goes wrong

| What you see | What it means and what to do |
| --- | --- |
| "You were away for a while, so your tank was removed" | You touched no key or button for three minutes, so your place was given up. On the death screen it takes a minute and a half, and there only pressing **Play** counts. Press **Play** to rejoin. The person running the server can change this with `--idle-seconds`. |
| "You were removed from the game by a moderator" or "Your address is banned from this server" | A member of the server's staff removed you. Your tank and the score kept for it are gone. The page does not reconnect by itself: after a kick, press **Play** or pick an arena to come back. A ban ends after the time it gives, or never if it gives none. |
| "You are sending messages too fast" | You may send three lines in a row, then one every two seconds, and everyone on your network shares an allowance too. Wait a moment. If you have said nothing for 15 seconds, one line always goes through. |
| "That could mean ... or ... Nothing was done" after a `$` command | The name you typed fits two players. Use the number the message gives (`$kick #12`), or put the name in quotes (`$kick "John Smith"`). |
| "Team chat is for the team modes" | Tab or `/t` only works where there are teams. Send the line without it. |
| "... is for moderators" (or "for admins") after a `$` command | That command needs a staff token. `$help` lists what you can use. |
| "This server has no list of changes" under What's new | The server has no `CHANGES.md` beside its `public` folder, or (on a server picked from the list) it runs an older version that does not share its list. Nothing is wrong with the game. |
| "Codes are only accepted on this server's own page, not on a page of another site" | The developer code or staff token was typed into a page the server does not know as its own: a page of another site, or a page reached by a name the server was not told is its own (a domain, or a computer's name on your network). Open the server by its number address (`http://192.168.1.20:3000`) or `localhost`. If you run it behind a domain, start it with `--allow-origin` and that address; see "About `--allow-origin` and the `Host` line" in docs/HOSTING.md. |
| "Get closer to one of your team's dominators" (or "to your Mothership") after pressing F | The F key only works beside the dominator or Mothership, about a third of the screen away at most. |
| Browser: "This site can't be reached" at `localhost:3000` | The server is not running. Start it and read what it prints. |
| `could not listen on ... port 3000` | Another program, or a second copy of Polyrift, is using the port. Close the other copy, or start with `--port 8080`. |
| `warning: public/index.html not found`, and the browser shows "404 Not Found" | The `public` folder is not next to the program. Keep the program and `public` in the same folder. |
| The black window flashes and closes (Windows) | Open `cmd` in that folder (see step 7) and run `polyrift.exe` there so the message stays on screen. |
| "Windows protected your PC" | Click **More info → Run anyway**. |
| Antivirus warns about `polyrift.exe` | Unsigned programs are sometimes flagged. If you prefer not to trust a ready-made file, build it yourself (Way B). |
| macOS: "cannot be opened because the developer cannot be verified" | Run `xattr -dr com.apple.quarantine .` in the folder, or use Way B. |
| Linux: `Permission denied` | Run `chmod +x polyrift`, then `./polyrift`. |
| Linux: `GLIBC_... not found` | The ready-made file is too new for your system. Use Way B. |
| `cmake` "is not recognized" (Windows) | You are in an ordinary PowerShell. Use **Developer PowerShell for VS**, and check that the C++ workload was installed. |
| `make: command not found` / `git: command not found` | The tools from the "install once" line are missing. Run that line. |
| `cmake` says it cannot find `CMakeLists.txt` | You are in the wrong folder. Go into the folder where `dir` or `ls` shows `README.md`, `src` and `public`. |
| Menu shows "Connection lost. Reconnecting…" | The server stopped or restarted. The page reconnects by itself when it is back. |
| "Cannot reach the server. Trying again…" | The page could not connect at all: the server is down or restarting. The page keeps trying by itself, a little less often each time (at most every 30 seconds). |
| "This page is on https://, so it cannot play on a server whose address is http://" | Browsers do not let a secure page connect to an address that is not secure. Pick another server in the list, or open that server's own address. If you run the servers, give each an `https://` address. |
| "You cannot take control of a dominator while poisoned, burning or leeched" (or "while under fire") | The F key is no way out of a fight. Wait until the effect has worn off, or until you have gone five seconds without a hit. |
| "The server did not let this tab in: this address may be banned, or has too many connections open" | The server is there but refused this tab, so the page stops trying (after one more try, if the server had let it in before). Close some of the game's tabs on this network (one address may hold 6 by default) and pick an arena again; if you were banned, wait for the ban to end. |
| "This server is private and did not accept the join token" | The token typed for a private server in the list is wrong. Pick an arena and type it again. After ten wrong tokens an address has to wait ten minutes. |
| "This arena is full" | That mode has reached its player limit (40 by default). Pick another mode. |
| A seventh tab or device from the same network cannot join | One address may hold 6 connections by default. Start the server with `--max-per-ip 0`. |
| Many tabs opened at once from the same network say "The server did not let this tab in" | One address may open 12 connections in a row, then one every 3 seconds. Wait a few seconds and pick an arena again; `--max-per-ip 0` turns this off too. |
| Friends on the same Wi-Fi cannot open the address | See the firewall notes in step 6. Check they typed `http://` (not `https://`) and the `:3000`. |
| Movement feels delayed for someone far away | Check that **Settings → Predict my movement** is on: then their own tank reacts at once. Shots and hits still need the round trip to the server, so distance adds some delay. |
| My tank jumps back a little now and then | Prediction guessed wrong (a wall, a push, a slow) and is catching up with the server. On a very unsteady connection, switching prediction off in Settings may feel calmer. |
| The game is slow on a phone or Chromebook | Settings → Resolution **Low**, and switch off **Glows and swirls**. |
| "This page is out of date. Please refresh." | The server was updated while the tab was open. Refresh the page. |
| Fewer bots than usual in Boss Rush, or the bots stay although I joined | In Boss Rush a player counts as one of the team only while they hit or heal something now and then (within the last minute). Until you do, a bot keeps your place. |

Still stuck? On the repository page open **Issues → New issue** and include your operating system
and the exact text the server window printed.

---

## 10. Common questions

**Do I need a GitHub account?** Not to download from a public repository. You need one only to report an issue.

**Does it cost anything?** No.

**Do I need the internet to play?** Only to download (and to install the compiler for Way B). After that it runs on your computer with no connection.

**What is the "server owner" link on the start screen?** Leave it alone unless you run the server or help moderate it. It opens a box for the developer code (the person running the server can use it to try any tank) or a staff token (moderators and admins type theirs there, then use `$` commands in chat).

**How do I get a friend into my game?** Click **Copy invite link** on the start screen and send them the link. It ends in `#` and the number of your slot (for example `#3`), so it opens the same arena for them. On a plain `http://` address other than `localhost` the browser will not copy by itself: the link is shown under the button, ready to copy by hand.

**I reloaded the page (or my phone lost its connection). Is my tank gone?** No, if you come back within a minute: your tank waits for you, and the page puts you straight back into it. Meanwhile it stands still and can be shot, so be quick. After a minute it is removed, and you start again with the score a destroyed tank carries over. (If the server's staff removed you, nothing is kept.) If it was destroyed meanwhile, the start screen says by whom. This works per browser tab: another tab, or another browser, is another player. One network (one address) can have at most 6 tanks at a time, waiting ones included (the server's `--max-per-ip`): when it already has 6, a tab that closes takes its tank with it.

**Is my progress saved?** No. Score and level last until you leave or the server stops. Your name, key bindings and Settings are kept by your browser.

**Which browser?** Any current browser should work. It has been tested in Chrome.

**Can a phone or tablet run the server?** No. They can only join a server running on a computer.

**Can I play without running a server at all?** Only if someone else runs one and gives you its address.

**Which systems has this actually been tried on?** See the table in the [README](../README.md#what-has-actually-been-tested).

**Can I change the game?** Yes, with Way B. See [DEVELOPING.md](DEVELOPING.md).
