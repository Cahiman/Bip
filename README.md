# Bip

A tiny pixel-art pet that lives on the Touch Bar, whatever app is in the
foreground. You feed it, play with it, it sleeps, it grows up… and it gets
happy every time you commit.

Written in C (engine, rendering, save file) with a thin Objective-C layer.
Tested on a 13" MacBook Pro M1 (2020), macOS 27.2.1.

## Install

All you need is Apple's Command Line Tools (`xcode-select --install` if they
are missing).

```sh
make          # builds and signs Bip.app
make test     # engine and hook tests
```

In System Settings → Keyboard → Touch Bar Settings, show App Controls and
turn on the Control Strip. Quit MTMR, Pock or BetterTouchTool if they are
running: they want the same spot.

## Run

```sh
open Bip.app  # or make run: Bip runs in the terminal, Ctrl+C to quit
```

Bip shows up in the Control Strip and in the menu bar ("Show Bip",
"Quit"). No Dock icon. To start it at every login, add `Bip.app` to your
Login Items (System Settings → General).

## Play

- **Control Strip icon**: opens or closes the world (the ✕ button closes it
  too). A "!" on it means Bip needs you.
- **Egg**: tap it 5 times to hatch it.
- **Apple**: feeds. **Ball**: plays (a bit tiring). **Lamp**: puts Bip to
  sleep or wakes it up. **Tap Bip**: a pat. **Tap the poop**: cleans it.
- **Gauges**: hunger, happiness, energy. Bip only gets energy back by
  sleeping, and falls asleep on its own when exhausted.
- **Growing up**: baby, then adult after 3 days and 100 XP. Apple, ball and
  pats give 1 XP, a commit 10; each gain pops up ("+1xp") and lights up
  the 4th, purple gauge: level on the left, XP toward the next step on the
  right.
- **Levels**: 0 before adulthood (the bar leads to adulthood), then one
  level every 100 XP (10 commits): the bar starts over, the number blinks
  and Bip sparkles.
- Time keeps passing while Bip is closed or the Mac sleeps; while you are
  away, no gauge drops below 10.
- **Sky**: the real sun and the real weather (see below).

Its save file is `~/.bip/save` (plain text).

## Sky and weather

The sun rises and sets at the real times for where you are: Bip computes
its position from the date, so it comes up from the ground on the left and
sets on the right, and the sky goes through indigo, pink, orange and golden
light on the way. The moon and the stars take over at night.

The weather is the real one too. Every 30 minutes Bip asks
[Open-Meteo](https://open-meteo.com) (free, no account, no key) for the
current weather: a sunny sky is a deeper blue; clouds, fog, drizzle, rain,
snow (the ground turns white) and thunderstorms show up as they happen.
Bip's menu in the menu bar shows the last forecast. Offline, the sky keeps
a couple of clouds.

**Where you are**: by default, the main city of your Mac's time zone (Paris
for Europe/Paris, from `/usr/share/zoneinfo/zone.tab`): no Location
Services needed. For a closer match, write your coordinates in
`~/.bip/location`, then restart Bip:

```sh
echo "45.76 4.84" > ~/.bip/location   # Lyon; "45.76, 4.84" works too
```

Only these coordinates, rounded to two decimals (about a kilometer), are
sent to Open-Meteo.

## Hook up git

```sh
make hook REPO=~/path/to/repo
```

Appends one line to that repo's `post-commit` hook (an existing hook is
extended, never overwritten, and the line is never added twice). From then
on, every commit gives Bip +15 happiness and +10 XP: hearts, "+10xp" and
fireworks (at most 10 rewarded commits per hour). After 48 h without a
commit, its happiness drops twice as fast.

## Change a sprite

The drawings live in `src/sprites.h`, as ASCII art: each letter is a pixel
whose color is in `g_palette`, and `.` is transparent.

```c
static const char *const	ADULT_IDLE[] = {
	"..........AA....",
	"..........AA....",
	".........k......",
	...
```

1. Edit the letters (all rows of a sprite keep the same length; keep the
   same size as the other poses too).
2. `make preview`, then `open preview`: enlarged images of every situation
   and weather, a whole day of sky, the icon, the fireworks frame by frame
   and every sprite.
3. `make test` checks that sprites are rectangular and only use letters
   from the palette.
4. `make`, then quit and restart Bip.

## Uninstall

1. Menu bar → Bip → "Quit" (and remove it from Login Items if you
   added it).
2. In every hooked repo, remove Bip's two lines from the hook:
   ```sh
   sed -i '' '/\.bip\/commits"$/d; /^# Bip.*hook\.sh)$/d' ~/path/to/repo/.git/hooks/post-commit
   ```
3. `make fclean`, then delete the project folder.
4. `rm -rf ~/.bip` erases Bip for good (its save file lives there).

## Troubleshooting

- **Frozen Touch Bar**: `sudo pkill TouchBarServer` (it restarts on its own).
- **Icon gone** from the Control Strip: menu bar → "Show Bip" brings
  it back. The Control Strip only has one slot for this kind of icon: Now
  Playing or FaceTime can take it.
- **"Weather: unavailable"** in the menu: no network, or Open-Meteo did
  not answer. Bip tries again every 5 minutes and meanwhile shows a sky
  with a couple of clouds.
- **Corrupted save file**: Bip moves it aside to `~/.bip/save.old` and
  starts again from an egg.
- **Private APIs**: staying on screen requires Apple's private APIs (the
  ones MTMR and Pock use), and coming back after the screen is locked
  relies on two undocumented notifications. A macOS update can break them:
  at launch, Bip checks the APIs and tells you which one is missing instead
  of crashing.
