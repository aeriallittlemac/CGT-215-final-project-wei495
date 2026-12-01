# CGT-215 Final Project – Breakout + Multi-Ball Split (wei495)

Atari 2600 Breakout recreation in SFML + SFPhysics, built on the Lab 08 patterns.
Added feature: **Multi-Ball Split**. Bricks with a white diamond split the ball into three, and you only lose a life when every ball is gone.

## Setup (Visual Studio)
1. Open `CGT-215-final-project-wei495.slnx`.
2. Tools > NuGet Package Manager > Manage NuGet Packages for Solution > Browse:
   install **SFML_VS2019** (1.0.0). **SFPhysics** 2.3.2 is already referenced; restore it if prompted.
3. Copy `arial.ttf` (e.g. from `C:\Windows\Fonts`) into the `CGT-215-final-project-wei495/` project folder, next to the `.cpp` and `images/`.
4. Build and run (Ctrl+F5).

## Controls
Left / Right to move the paddle · Space to serve · Space to close after GAME OVER / YOU WIN.

## Rules
- 6 rows × 10 bricks; rows are worth 7, 7, 5, 5, 3, 1 points from the top down.
- The ball speeds up every 8 bricks.
- Where the ball hits the paddle sets its angle (center = straight up, edges = 60°).
- 3 lives. Win by clearing every brick.

## Sound
No sound files: the Atari 2600's tones are generated in code (`MakeTone`) from the original's
register values (AUDC0 = $0C pure tone, 100 ms notes, one channel so a new hit cuts off the last).
Bricks play $0A (top row, highest) down to $1C (bottom row); paddle $08, side walls $04, top wall $02.
Uses SFML's audio module (`SFML/Audio.hpp`), which the `SFML_VS2019` package includes, as in Balloon Buster.

Sprite colors from "Breakout (Atari 2600)" sprites by Electrus.
