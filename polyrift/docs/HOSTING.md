# Hosting Polyrift

The game is already multiplayer: one server program, any number of browsers. What changes between
"me and a friend" and "a public game" is only where that program runs and what sits in front of it.

## 1. Playing with friends

**Same Wi-Fi / LAN.** Start the server and give people `http://YOUR-LOCAL-IP:3000`
(find the IP with `ipconfig` on Windows, `ipconfig getifaddr en0` on macOS, `hostname -I` on Linux).
The first time, Windows asks whether to allow the program through the firewall: allow it on private networks.

**Over the internet from your own PC.** Possible (forward port 3000 on your router to your PC and
share your public IP), but it exposes your home address and stops when your PC sleeps. A rented
server is the better route for anything beyond a quick test.

## 2. A public server

GitHub cannot run the game: GitHub Pages and similar static hosts only serve files, and this game
needs a program that stays running and holds WebSocket connections open. You need either

- a small **Linux virtual server (VPS)** from any provider, or
- a **container host** that runs a Dockerfile and allows long-lived WebSocket connections.

The steps below are the VPS route on Ubuntu or Debian. Replace `yourgame.example` with a domain you own.

### Install and build

```
sudo apt update && sudo apt install -y build-essential git
sudo useradd --system --create-home --home-dir /opt/polyrift polyrift
sudo -u polyrift git clone https://github.com/YOUR-NAME/polyrift.git /opt/polyrift/app
cd /opt/polyrift/app && sudo -u polyrift make
```

(A private repository needs a deploy key or token for `git clone`; a public one does not.)

### Keep it running

Create `/etc/systemd/system/polyrift.service`:

```
[Unit]
Description=Polyrift game server
After=network.target

[Service]
User=polyrift
WorkingDirectory=/opt/polyrift/app
ExecStart=/opt/polyrift/app/polyrift --port 3000 --bind 127.0.0.1 --trust-proxy --allow-origin https://yourgame.example
Restart=always
RestartSec=2

[Install]
WantedBy=multi-user.target
```

```
sudo systemctl enable --now polyrift
journalctl -u polyrift -f        # live log
```

`Restart=always` brings the game back after a crash or reboot. `--bind 127.0.0.1` means only the
proxy below can reach the game directly (give `--bind` an IPv4 address and nothing after it: the port goes with `--port`). Put your own domain after `--allow-origin` (see "About
`--allow-origin` and the `Host` line" below).

### HTTPS and your domain

Point the domain's DNS A record at the server, then put a reverse proxy in front. Caddy is the least
work because it obtains and renews the HTTPS certificate by itself and forwards WebSockets without
extra settings. Install Caddy, then `/etc/caddy/Caddyfile` is just:

```
yourgame.example {
    reverse_proxy 127.0.0.1:3000
}
```

`sudo systemctl reload caddy`, open ports 80 and 443 in the firewall, and the game is live at
`https://yourgame.example`. The client switches to secure WebSockets (`wss://`) automatically on an
HTTPS page.

If you use nginx instead, the proxy block must pass the upgrade headers:

```
location / {
    proxy_pass http://127.0.0.1:3000;
    proxy_http_version 1.1;
    proxy_set_header Upgrade $http_upgrade;
    proxy_set_header Connection "upgrade";
    proxy_set_header Host $host;
    proxy_set_header X-Forwarded-For $proxy_add_x_forwarded_for;
    proxy_read_timeout 300s;
}
```

**About `--allow-origin` and the `Host` line.** The server only accepts developer codes and staff
tokens from pages it knows as its own. It knows a page by the site it came from, and trusts a site's
name only when you have given it: with `--allow-origin https://yourgame.example`, or as a server in
`public/servers.json`. (An address written as numbers and `localhost` need nothing.) A name alone is
not enough because another site can point its own name at your server (DNS rebinding), and the browser
would then send that name as the site it asked for. Without `--allow-origin`, pages of your domain
still play, but every code typed into them is refused, yours included, and the server prints once
`[origin] a page of yourgame.example is not known to be this server's own ... start it with
--allow-origin yourgame.example`. With it, pages of that site are known and pages of every other site
are refused.

Keep the `proxy_set_header Host $host;` line too (Caddy passes the header on by itself). nginx passes
its own address (`127.0.0.1:3000`) on unless told otherwise; then, until `--allow-origin` is given, the
server cannot tell its own pages from other sites' at all, lets them all in and prints
`[origin] let in a page from ...` once.

**About `--trust-proxy`.** Behind a proxy every connection appears to come from 127.0.0.1, so the
per-address limit would lump all players together. `--trust-proxy` makes the server read the real
address from the `X-Forwarded-For` header the proxy adds (its right-most entry, the one your proxy
wrote). The header is only read from connections that come from this machine (127.x); anyone else is
known by the address they connect from, whatever the header says. If your proxy runs on another
machine or in a container, name the address or network it connects from with `--proxy-address`
(for example `--proxy-address 10.0.0.5` or `--proxy-address 172.17.0.0/16`; it may be given more than
once and implies `--trust-proxy`). Name only your own proxy: anyone who connects from such an address
can claim any address. Still use it together with `--bind 127.0.0.1` (or a firewall that blocks port
3000), so that players reach the game only through the proxy. The server prints at start-up which
connections it reads the header from. An IPv6 address the proxy reports counts by its /64 network
(`2001:db8:aa:bb::/64`) for bans and limits, because one subscriber is usually given a whole /64.
`--trust-proxy` also makes the allowance for plain HTTP (section 5) per visitor; without it every
visitor shares the proxy's. If you add a CDN in front of your proxy as well, the address the server sees is
the CDN's unless you configure the proxy to pass the visitor's address through; until then run with
`--max-per-ip 0`.

### Updating the live game

```
cd /opt/polyrift/app
sudo -u polyrift git pull
sudo -u polyrift make
sudo systemctl restart polyrift
```

On restart the server tells everyone it is restarting, players' browsers reconnect by themselves
within a couple of seconds (one that is refused while the server is coming back tries once more), and if the protocol version changed they reload the new client.
Everyone's tank and score are lost on restart (nothing is saved to disk, and the minute a tank waits
for its player does not reach across a restart), so update at a quiet time. So are temporary bans and
staff sign-ins; permanent bans are in the ban file and come back.

Run the server from its own folder (the `WorkingDirectory` above): the ban file (`bans.txt`) and the
`logs` folder are made there unless `--ban-file` and `--log-dir` say otherwise, so the `polyrift` user
must be able to write there. You may edit the ban file by hand (one address a line, a name after it, `#` for
a comment): the server keeps your comments and changes only the lines of the bans it makes or lifts, and an
address you add counts from the next start. If the file is there but cannot be read, the server does not
start, and says so. The start screen's **What's new** reads the `CHANGES.md` beside the
`public` folder.

### Docker instead

```
docker build -t polyrift .
docker run -d --restart=always -p 3000:3000 polyrift
```

The server in the image runs as the `polyrift` user, who cannot write to `/app`. Bans and kicks still
work, but a permanent ban is not saved (the server prints a warning) and no reports or staff log are
written. To keep them, mount a folder that user can write and point the server at it (a folder, not only
the ban file: a changed ban file is written beside the old one first, then takes its place); the command
after the image name replaces the image's own, so name the program too:

```
docker run -d --restart=always -p 3000:3000 -v /srv/polyrift:/data polyrift \
  ./polyrift --ban-file /data/bans.txt --log-dir /data/logs --admin-token YOUR-TOKEN
```

(`/srv/polyrift` on the host must be writable by the container's `polyrift` user; `docker run --rm
polyrift id` prints its number.)

Behind a proxy of your own, give the container `--trust-proxy` and `--proxy-address` with the address
the proxy's connections arrive from (with a proxy on the host, often the bridge's gateway: `docker
network inspect bridge` shows it, and `$players` shows the addresses the server sees), plus
`--allow-origin` with your domain. `--trust-proxy` on its own believes only connections from inside the
container, so it does nothing there. Publish the port on this machine only (`-p 127.0.0.1:3000:3000`),
so that players cannot reach the container directly: a player who did could arrive from that same
address and claim any address with `X-Forwarded-For`.

The Dockerfile is included but has not been built or run yet; treat the first build as its test.
The server also honours a `PORT` environment variable, which many container hosts set.

## 3. What it costs to run

Measured with bots on the development machine; treat as estimates.

- **CPU:** about 0.03 to 0.1 ms per tick per arena with ~15 tanks, i.e. about 2% of one core
  for all eight arenas. Cost grows with players and projectiles. Polygons that sit still rest (entity
  sleep; `--no-sleep` turns it off). By default the server uses one core; `--threads N` ticks the arenas
  on up to N cores (at most one a slot), which only helps a server busy enough to fill one.
- **Memory:** a few megabytes.
- **Bandwidth is the real cost:** roughly 9 to 20 KB/s sent to each player in an arena of bots, 13 on
  average (`--selftest 6000` prints the figure for every mode; it depends on where the player happens to
  be, and the versions before gave 8 to 22, 7 to 19 and 11 to 23). Joining an arena costs about 98 KB once, for
  the map and the class list. The figures for 38 players below were measured
  with protocol 10, before status effects added about an eighth and quiet polygons took some away, so
  treat them as a rough guide. With 38 people playing in one arena it depends
  on how close together they are. In Free For All, where they spread out, it was 22 to 28 KB/s on
  average (12 to 42 for a single player). In a team mode with everyone crowded round the bases and
  firing it was about 70 KB/s (38 to 92): 71 in Domination, 74 in 2 Teams. That is the worst case,
  about 20 Mbit/s for one full arena. A visitor who is still on the start screen costs 4 to 7 KB/s.
  At 20 KB/s, one player connected around the clock is about 1.7 GB a day; 50 players at once is on
  the order of 2.5 TB a month, and up to three times that if they spend it in crowded team fights.
  Check your host's traffic allowance and overage price before you grow.
  This is after the snapshot was made smaller (protocol 10, see CHANGES.md): before, the same
  measurements gave 23 to 56 KB/s among bots and 76 KB/s in the full Free For All arena. To cut it
  further: `--snapshot-rate 15` sends half as many snapshots (players feel it a little; the client
  smooths the gaps), and `--quiet-polygons` 4 to 10 leaves still polygons out longer (3 by default, 1
  sends every polygon every time).
- **Connections:** 600 per process by default (`maxConns` in `net.hpp`), with a hard ceiling near
  1000 because the network loop uses `select()`. Beyond that, either replace the loop with
  epoll/kqueue or run several server processes (next section).

## 4. Growing beyond one server

Each server process is independent and shares nothing. To add capacity or regions, run more copies
(different machines, or different ports behind different subdomains such as `eu.yourgame.example`
and `us.yourgame.example`) and list them in `public/servers.json` (see the README, "Several servers"):
the start screen then shows a **Server** picker with each one's region, players and ping, read from
its `GET /status` (any page may read it; so may `/changes.md`, which What's new shows for the server
picked). Put the same list, and the same version of the game, on every server: a server lets in the
pages of the servers in its own list, and refuses pages of other sites. On an HTTPS page every address in the list must be `https://`, or the browser will not read it.
A server for testing can be `hidden` (reached only with `?server=ID`) and private: start it with
`--join-token TOKEN` (12 to 64 letters, digits, `-` or `_`; with an empty one, such as an unset variable in a
start script, the server does not start) and only pages that bring the token get in;
ten wrong tokens from one address within ten minutes shut it out for ten minutes. The page brings it only for a server
picked from a list, so open the private server through another server's page (or give its own
`servers.json` a second entry); opened on its own with a one-line list, it refuses everyone.

Your own tank's movement is predicted in the browser, so steering feels the same on a far server, but
shots and hits still wait for the round trip; a server per region still helps more than anything else.

## 5. Abuse protection

Built in:

| Protection | Default | Where |
| --- | --- | --- |
| Players per address | 6 (`--max-per-ip`) | `net.cpp` |
| New players per address | 12 connections in a row, then one every 3 seconds (20 a minute); a reload or a change of slot is one. Off with `--max-per-ip 0`. Behind a proxy this needs `--trust-proxy`, like the line above | `net.cpp` |
| Sockets of any kind per address | 32: four times `--max-per-ip` plus eight. No limit with `--max-per-ip 0`. With `--trust-proxy` no limit for the proxy's own address (every connection through it is the proxy's, so the proxy has to limit them); a connection from anywhere else is held to it as usual | `net.cpp` |
| Pages of other sites | a WebSocket from a page of another site is refused (403); this server's own pages, the servers in `public/servers.json`, `--allow-origin` and programs that send no `Origin` get in. Behind a proxy that hides the site (its `Host` names this machine), pages are let in until `--allow-origin` is given. A page counts as this server's own only by an address written as numbers, `localhost`, `--allow-origin` or `servers.json`, never by a name alone (DNS rebinding), nor by a name that only begins like this machine's address (`127.something.example`). Codes from a page not known to be this server's own are neither tried nor counted | `net.cpp`, `session.cpp` |
| Total connections | 600 | `net.hpp` |
| Players per arena | 40 (`--max-players`) | `session.cpp` |
| Message flood | connection dropped above 200 messages/second | `net.cpp` |
| Chat flood | three lines in a row a player, then one every two seconds, and no line twice within ten seconds; all the tabs of one address in an arena share six in a row, then one every two seconds. Whoever has said nothing for 15 seconds can still say one line, so one person's tabs cannot silence the others at their address. Behind a proxy it needs `--trust-proxy`, or all players share one allowance | `moderation.cpp`, `room.hpp` |
| Slow connections | a WebSocket that does not take what it is sent is dropped once more than 512 KB wait for it (`maxQueued`), so a client that never reads cannot fill the server's memory | `net.cpp`, `net.hpp` |
| Silent connections | dropped after 45 s without a message (the client pings every 10 s, from a tab in the background too) | `net.cpp` |
| Idle players | sent back to the start screen after 180 s without a key or button (`--idle-seconds`; 90 s on the death screen, where only Play counts as doing something, whatever else the page sends), warned 30 s before but never before half the time is up. They stay connected as spectators, so they no longer hold a place on a team, keep a bot out or stall a game of Tag | `session.cpp` |
| Parked tabs in Boss Rush | a player counts as one of the team only while they have hit or healed something in the last 60 seconds: open tabs that do nothing neither keep bots out nor make the waves stronger | `spawning.cpp`, `modes.cpp` |
| The dominator key (F) | only beside the seat, ten seconds apart, and the tank comes back as it left (no repair, no trip home, no spawn protection). A Mothership stays within 850 units of its post whoever drives it, and a team-mate can take the seat over after a minute | `session.cpp`, `modes.cpp` |
| Sandbox commands | announced to everyone at most once in five seconds a player; clearing the map, the natural polygons and the bots' skill are the host's alone; players remove only the bosses and bots they added; the host's switches for everybody work once in ten seconds; spawned polygons are shared out between the players. 30 seconds after the last player has gone the Sandbox goes back to how it started, so nobody finds it walled in or emptied, and in a slot that goes on to another mode the bots and their skill stay behind | `sandbox.cpp` |
| Operator tools | everyone in the Sandbox, and a developer anywhere; outside the Sandbox nobody else. Remove and Wall are the host's in the Sandbox; Remove never takes a player's tank or a mode's objective, and pays nobody; no walls on Siege, Assault or portal maps, or on an objective; teleport stays on the map and out of enemy bases; size 50% to 300%, stats within the class's limits. In the Sandbox, a player with damage off, vanished or bigger than normal passes through other players' tanks and shots, and theirs through that player's, so the tools are no weapon against each other; nothing built with Wall can push a tank off the map, and a tank made wider than a maze's corridors never ends up inside a wall | `sandbox.cpp` |
| Staff tokens | off unless given; 8 to 64 characters; typed into the developer code's box under the same guard (five wrong codes lock out the address). A name two players share, or words that could mean two players (John, or John Smith), are no target for a command: staff are given their numbers. A `#number` is digits only, and what stands in quotes is always a name, so a player who calls themselves `#5` or `me` cannot turn a command on somebody else | `moderation.cpp`, `session.cpp` |
| Kicks and bans | the player is told why, their tank leaves the game at once, and nothing is kept for them to come back to, for another tab with the same token neither. Bans are by address, checked when a WebSocket opens (403); moderators up to a day, admins up to a year; a whole number of minutes; never shortened, and a permanent one never becomes temporary; refused when staff of the banner's rank or above play from that address; permanent ones in `--ban-file`, where an IPv6 address you add by hand counts for its /64 however it is written; your own comments and lines stay when the server changes it; it is written beside the old file first, so a full disk costs none of the bans kept before, and the server warns; a ban file that cannot be read stops the server from starting | `moderation.cpp`, `net.cpp` |
| Word filter | chat lines, names and broadcasts; built-in list plus `--word-filter FILE`; also words in disguise (signs or spaces between the letters, accents, look-alike letters of other alphabets) and with a letter held down. A dozen ordinary words that start like a listed one are left alone unless your own list has them | `moderation.cpp` |
| Chat reports | one a minute a player, one every three minutes an address, 30 an hour for the whole server, so they cannot fill the disk; at most the last 2,000 lines of an arena | `moderation.cpp` |
| Private server | `--join-token` (12 to 64 characters): a WebSocket without `?join=TOKEN` is refused (403). Ten wrong tokens from one address within ten minutes shut it out for ten minutes (429, the right token included); at most 8,192 addresses are remembered | `net.cpp` |
| Developer code | off unless `--dev-code` is given, and then 8 to 64 characters. Five wrong codes within ten minutes lock out the address they came from for ten minutes, doubling each time up to six hours; nobody else is affected. One code a second per connection. At most 4,096 addresses are remembered. Only codes from this server's own pages are looked at | `session.cpp` |
| Tag teams | a player who leaves a Tag game is remembered by address for five minutes and comes back on the same team, so reloading the page does not undo a tag (a tab that comes back with its token is recognised by that first) | `modes.cpp` |
| The dominator key in a fight | refused within five seconds of a hit and while poison, burn or a leech is at work, so the seat is no way out of either. Whoever damaged the tank before it was put away keeps their part in it, also when its player closes the tab from the seat | `session.cpp` |
| Leaving a fight | a tank that goes with its connection while another team's tank has hit it in the last ten seconds (or its damage over time is still working) is destroyed by that tank: kill, bounty and Tag as usual | `session.cpp` |
| Free score | the level-up key's levels (bots' too), `--start-level`, a developer's level 45 and set levels pay nothing when the tank is destroyed: a kill pays half of the earned score only (at least 20), and the bounty goes by earned score, so a second tab that levels up for free cannot be farmed | `spawning.cpp`, `modes.cpp` |
| Hidden tanks | an invisible or vanished leader's place is left out of the bounty marker, and a victim's camera stops following a hidden killer | `proto.cpp` |
| Keep the tank | a tab's token is 16 random bytes, sent once per connection, never logged and never in an address. A tank waits 60 s for its tab, still and open to damage, and counts against `--max-players`; an address has at most `--max-per-ip` tanks in the whole server, waiting ones included (past that a closed tab's tank goes with it, and nothing is kept for its token); a score is kept for 5 minutes; at most 256 records an arena. One token is in one connection at a time: the newest gets the tank | `session.cpp` |
| Slow HTTP requests | a request must arrive within 10 s (`httpTimeoutMs`); its answer may take longer on a slow phone, as long as the client takes a part of it at least every 10 s, and two minutes at most (`httpMaxMs`); one request per connection; a request head longer than 16 KB is answered 431 and closed (`maxHead`), and only the bytes that arrived since the last look are searched; after an answer the server shuts its side and drops what still comes for up to 1 s (`lingerMs`), so the client reads the answer before the socket closes; when every slot is taken the oldest connection that is not a player makes way for a new one | `net.cpp` |
| Plain HTTP per address | files, `/status` and `/changes.md` cost their size from an allowance of 4 MB that refills at 512 KB a second (each answer at least 2 KB); past it the answer is 429 with `Retry-After: 2`. A whole page load is about 300 KB. Off with `--max-per-ip 0`; behind a proxy it needs `--trust-proxy`, or every visitor shares one allowance. `/changes.md` is only the headings What's new shows, a few KB | `net.cpp`, `net.hpp` |
| Addresses behind a proxy | `X-Forwarded-For` only from this machine and `--proxy-address`; its right-most entry; an IPv6 address counts by its /64, so a new address in the same network is the same player for bans and limits | `net.cpp` |
| Oversized messages | connection dropped above 64 KB, a message sent in pieces counted as a whole | `net.cpp` |
| Input validation | every message bounds-checked; names (18 characters) and chat cut at the first byte that is not well-formed UTF-8, and checked once more on the way out; hidden characters are dropped and everything that looks like a space becomes one, so nobody plays under a blank name | `session.cpp`, `util.hpp` |
| Path traversal | only plain file names inside `public/` are served, and only ordinary files (a folder gets a 404) | `net.cpp` |
| Server authority | movement, shooting, score, upgrades all decided by the server | everywhere |

Not built, and you will want them once strangers arrive:

- **Aim bots and scripts.** The client only gets what is inside its field of view, which prevents
  map hacks, but nothing detects automated aiming or movement.
- **A mute.** Staff can kick and ban (see the README, "Moderation"), and the word filter catches the
  listed words, but nobody can be silenced while they stay in the game, and a filter of words never
  catches everything. Chat reports are files in `logs/` that somebody has to read.
- **Bans that follow a person.** Bans are by address: a player with a new address is back, and
  everyone behind one router (or one IPv6 /64) shares a ban.
- **Multi-tab teaming** beyond the per-address limit.
- **Large floods (DDoS).** The limits above stop casual abuse, not a real attack. That is handled
  by your hosting provider's protection or a proxy service in front of the server.

## 6. Before you open it to the public

- **Decide about the developer code.** There is no default code any more: started without
  `--dev-code`, the server has no Developer tank and nothing to guess, which is the safe choice for
  a public server you do not need to test on. If you want it, start the server with `--dev-code`
  followed by a private code of 8 to 64 characters (in the systemd file or Docker command, not in
  the repository); shorter codes are refused. Anyone who can read that start command can read the
  code.
- **Behind a proxy, use `--trust-proxy`.** Wrong developer codes are counted per address: five lock
  out the address they came from for ten minutes (then 20, 40, ... up to six hours), and nobody
  else. Without `--trust-proxy` every player has the proxy's address, so a stranger typing five
  wrong codes would lock you out together with everyone else. The systemd example above already
  uses it, with `--allow-origin` and your domain, without which the server takes no code from your
  own site at all (see "About `--allow-origin` and the `Host` line").
- **Decide about chat and staff.** Chat is on by default, with the word filter. If you keep it, give
  yourself and anyone who helps a token (`--admin-token`, `--mod-token` or a `--role-file` that is not
  in the repository) so somebody can kick, ban and read the reports, and add your own words with
  `--word-filter`. `--no-chat` turns chat off, and with it the `$` commands, which are typed in the chat
  box. Behind a proxy, bans need `--trust-proxy` too, or a ban would shut out everyone.
- **Watch the first GitHub build** and fix anything red on Windows or macOS.
- **Play it with real people** on a real connection before announcing it. Balance so far comes from
  bots only, and lag has only been felt on localhost.
- **Name and identity.** Launch under your own name, artwork and domain. Check that the name is not
  already used by another game or registered as a trademark ("Polyrift" has not been checked).
  Do not use another game's name, logo or assets.
- **Licence.** There is no LICENSE file, which means nobody else is allowed to copy or reuse the code
  even if the repository is public. That is a fine default. If you want contributors or want others
  to host their own servers, pick a licence deliberately; it is hard to take back.
- **Privacy.** The server prints player IP addresses to its log, and writes them into chat reports,
  the staff log (`logs/`) and the ban file. A public site should say what it logs and why, how long it
  keeps it, and rules get stricter if you add analytics, ads or accounts, or if much of your
  audience is children. Laws differ by country and this is not legal advice; check what applies to you.
- **Backups.** Nothing about the game is stored on the server. Keep a copy of the ban file and the
  `logs` folder if you need them; the code is already on GitHub.
- **Monitoring.** Point any uptime checker at `https://yourgame.example/status` (`GET` or `HEAD`). Each arena reports
  `players` (tanks in play, the waiting ones included), `away` (tanks waiting for a player who left)
  and `watching`; the whole server also reports `protocol` and `private`.
- **Invite links need HTTPS to copy.** Browsers only let a page copy to the clipboard over HTTPS (or
  on localhost). Over plain `http://` the Copy invite link button shows the link instead.
- **Unsigned downloads.** The Windows and macOS builds from the Releases page are not code-signed,
  so Windows SmartScreen and macOS Gatekeeper will warn people who download them. That only matters
  for people running their own server; players in a browser never see it.

## 7. What a mature game of this kind has that this one does not yet

Roughly in the order players would notice: sound, polished touch controls, prediction of more than
your own tank's movement, a mute and bans that follow a person rather than an address, saved accounts
or progress, and anti-cheat. (Prediction for your own tank, smaller packets, more classes and
polygons, a server picker, bans and a word filter arrived with protocol 12.) None of these needs a rewrite; the
structure in DEVELOPING.md is where each would go.
