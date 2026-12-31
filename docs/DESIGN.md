# Raven Keep: design notes

Raven Keep is an original two-level pinball game for the Game Boy Color. It is
a homage to the style of Williams' *Black Knight* (1980, designed by Steve
Ritchie). The name, table layout, art, music and text here are original. No
assets from the machine are used.

## 1. The reference machine

These notes are summarised from community rule sheets and databases, found by
web search. The pages themselves could not be opened from the build
environment, and the operator's manual was not read. Treat exact values as
approximate.

**Layout**

- Two levels. The upper playfield cannot lose a ball; a ball that gets past the
  upper flippers falls to the lower playfield. Ramps lead back up.
- Two flippers on each level, worked by the same two buttons.
- Four banks of three drop targets: two per level.
- Lower level: inlanes and outlanes, two slingshots, a "turnaround" hook lane,
  an eject hole, and a spinner at a ramp.
- Upper level: a three-ball lock.
- A magnet on each side above the inlane ("Magna-Save"), fired by its own
  button.

**Rules**

- Each drop bank is timed. Once one target falls, the other two must follow in
  about 9 seconds (adjustable 6 to 15) or the bank resets.
- Completing a bank lights one magnetic save (right side first). A save holds
  the ball for about 5 seconds (adjustable 3 to 9) and is then used up.
- Locks are lit by drop bank or turnaround progress.
- Multiball starts with three balls locked, or with one or two locked and then a
  shot to the lower eject hole. All scoring is multiplied by the number of balls
  in play.
- The turnaround raises the end-of-ball bonus multiplier, up to 5X.
- Bank completions lead to extra balls.
- On the last ball, "last chance" lets an outlane release locked balls.
- Multiplayer only: the top scorer earns a timed bonus ball.

Sources: the [GameFAQs rule sheet](https://gamefaqs.gamespot.com/pinball/916407-black-knight/faqs/1342),
[Pinball Primer](https://pinballprimer.org/blackknight_GrO7w.html),
[Wikipedia](https://en.wikipedia.org/wiki/Black_Knight_(pinball)),
[Kineticist](https://www.kineticist.com/games/pinball/black-knight-1980),
[Pinside](https://pinside.com/pinball/machine/black-knight) and
[Silverball Rules](https://rules.silverballmania.com/rules/GrO7w-M9R03).

**Where sources disagreed:** what exactly lights the locks, the spinner value
(2,500 or 5,000 a spin) and the extra ball conditions. Raven Keep picks one
reading of each, listed below.

## 2. Raven Keep

### Table

160 x 256 pixels, scrolling vertically. The **Keep** (upper level) is the top
120 rows and the **Yard** (lower level) is the bottom 136, one full view.

| Raven Keep            | Plays the role of        |
|-----------------------|--------------------------|
| West and East Stairs  | ramps to the upper level |
| Barbican loop         | turnaround               |
| The Well              | lower eject hole         |
| Windmill              | spinner                  |
| Four shield banks     | four drop target banks   |
| Dungeon (three cells) | three-ball lock          |
| Rune wards            | magnetic save            |
| Warhorn               | pop bumper               |
| Siege                 | multiball                |

The two Yard banks stand upright against the side walls, and the two Keep banks
sit top centre and upper left. The stairs are the outermost mouths at the top of
the Yard, the Barbican mouths are inside them, and The Well is below the
Barbican. The Dungeon is top right of the Keep.

### Rules

- Three balls a game.
- Shield: 1,000. A full bank: 10,000, one ward charge (right, then left) and
  one step towards an extra ball. Banks reset 9 seconds after their first hit.
- Completing a Keep bank or taking the Barbican loop lights the Dungeon.
- Barbican loop: 5,000 and +1 bonus multiplier, up to 5X.
- Dungeon, when lit: locks the ball. A new ball is served.
- Third lock, or the Well with one or two balls locked: Siege. Every score is
  multiplied by the number of balls in play.
- Windmill: 100 a spin, or 2,500 while lit by the right inlane.
- Ward: hold its button to grip a ball near that side, for up to 4 seconds. The
  charge is spent once used.
- Extra ball: complete all four banks once, then collect at the West Stair.
  Complete all four three times for a second one at the Barbican.
- Last chance: on the final ball, an outlane releases any locked balls, with no
  Siege multiplier.
- End of ball: bonus (1,000 per switch hit, up to 49,000) times the multiplier.
  A tilt forfeits it.
- Left out: the multiplayer bonus ball, and replays or specials.
