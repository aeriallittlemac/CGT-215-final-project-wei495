# CGT 215 – Final Project: Breakout + Multi-Ball Split

A recreation of Atari 2600 *Breakout* in SFML + SFPhysics: a paddle
bounces a ball into a wall of colored bricks, scoring by row and
speeding up as bricks clear. The added feature, **Multi-Ball Split**,
turns one ball into three when it breaks a special brick.

## What It Does

1. Opens an `800x600` window titled **"Breakout"** with zero gravity
   (`World(Vector2f(0, 0))`), so every ball moves purely by its
   assigned velocity.
2. **Paddle:** a static `PhysicsSprite` near the bottom of the screen,
   moved left/right with the arrow keys (`MovePaddle`, speed-scaled by
   frame time and clamped between the walls). Where the ball hits the
   paddle sets its new angle: the center sends it straight up, the
   edges send it up to 60° off vertical (`MAX_BOUNCE_DEG`).
3. **Walls:** static `PhysicsRectangle`s on the top, left and right,
   drawn as a grey border to match the arcade screen. The bottom is
   open; a `bottomSensor` just below the screen catches missed balls.
4. **Bricks:** a 6-row × 10-column grid built once by `BuildBricks()`
   and stored in a `PhysicsShapeList<PhysicsSprite>`. Row colors come
   from the Atari 2600 sprite sheet. Rows are worth **7, 7, 5, 5, 3, 1**
   points from the top down (`ROW_POINTS`).
5. **Balls:** stored in their own `PhysicsShapeList` and created by
   `SpawnBall()`. Every ball shares one collision handler
   (`AttachBallCollision`): it bounces off walls and bricks, re-aims off
   the paddle, and queues itself for removal when it reaches the bottom
   sensor. Balls pass through each other.
6. **Multi-Ball Split:** about 1 brick in 7 (`SPLIT_EVERY`) carries a
   white diamond. When a ball breaks one, `SplitBall()` spawns two new
   balls at its position, fanned ±25° around its heading
   (`SPLIT_FAN_DEG`), so 1 ball becomes 3.
7. **Lives:** 3 to start (`START_LIVES`). A life is lost only when
   **every** ball is gone, so dropping 2 of 3 split balls costs nothing.
   After a lost life the player presses **Space** to serve again.
8. **Speed-up:** ball speed rises by `0.025` px/ms every 8 bricks
   (`BRICKS_PER_SPEEDUP`).
9. **Deferred work pattern:** collisions only bounce the ball or queue
   work during the physics step. Spawning split balls, removing bricks
   and removing balls all happen after `world.UpdatePhysics()` finishes.
   A `QueueUnique` helper (Lab 08's `QueueDuckRemoval`, generalized)
   keeps one object from being processed twice in a frame.
10. **Physics sub-steps:** each frame is stepped in 5 ms slices
    (`MAX_STEP_MS`) so a fast ball can't skip past a brick.
11. **Sound:** no sound files. `MakeTone()` generates the Atari 2600
    tones from the original's register values (AUDC0 = `$0C` pure tone,
    100 ms notes) on one channel, so a new hit cuts off the last note.
    Each brick row has its own pitch, from `$0A` on the top row down to
    `$1C` on the bottom. The paddle plays `$08`, the side walls `$04`
    and the top wall `$02`.
12. **HUD:** `LIVES` drawn bottom-left and `SCORE` bottom-right, using
    `arial.ttf`.
13. **Game loop condition:** runs while lives remain **and** bricks
    remain **and** the window is open.
14. **Game over / win:** the last frame is redrawn with **"GAME OVER"**
    or **"YOU WIN"** centered on top; the program waits for **Space**
    (or the window's close button) before exiting.

## Assignment Context

Per the Final Project Proposal, this project recreates **Atari
Breakout** without changing its core ideas, then adds one feature.
Original-game features proposed:
- **Paddle control:** left/right movement to bounce the ball back up.
- **Ball and paddle physics:** wall rebounds, and a paddle angle that
  depends on where the ball makes contact.
- **Brick wall layout:** rows of bricks near the top, each row a
  different color.
- **Row-based scoring:** rows farther from the paddle are worth more.
- **Progressive ball speed:** the ball speeds up as bricks are cleared.

Additional feature proposed: **Multi-Ball Split**. A special brick
splits the ball into three balls at slightly different angles; balls
pass through each other, and the turn ends only once every ball has
dropped past the paddle.

The proposal described an 8-row wall; the build uses **6 rows** to
match the Atari 2600 sprite sheet used as reference.

The build plan covers 14 days in six phases. Days 1–10 are done: core
skeleton, brick grid and removal, HUD and game loop, and Multi-Ball
Split. Sound was added on top. Days 11–14 (polish, testing, packaging)
remain.

## Requirements

- **SFML** (`SFML/Graphics.hpp`, `SFML/Audio.hpp`) via the
  `SFML_VS2019` 1.0.0 NuGet package, and **SFPhysics** (`SFPhysics.h`)
  via `SFPhysics` 2.3.2. Both are listed in `packages.config`, and
  Visual Studio restores them on the first build (internet needed).
- Visual Studio, building **Debug | x64** (see Known Quirks for
  Release).
- Asset files, all in the repo:
  - `images/paddle.png`, `images/ball.png`
  - `images/brick0.png` – `images/brick5.png` (one per row)
  - `images/brick0_split.png` – `images/brick5_split.png` (split bricks)
  - `arial.ttf` (falls back to `C:/Windows/Fonts/arial.ttf` if missing)

## Usage

1. Open `CGT-215-final-project-wei495.slnx` in Visual Studio.
2. Select **Debug** and **x64**, then **Build > Rebuild Solution**.
   The exe, its DLLs and a copy of `images/` land in the repo folder.
3. Run with **Ctrl+F5**, or double-click
   `CGT-215-final-project-wei495.exe` in the repo folder.
4. Press **Space** to serve.
5. Use **Left/Right arrow keys** to move the paddle.
6. Break bricks to score; hit a diamond brick to split the ball.
7. Clear every brick for **YOU WIN**, or lose all 3 lives for
   **GAME OVER**. Press **Space** again to close.

## Files

| File | Description |
|------|--------------|
| `CGT-215-final-project-wei495/CGT-215-final-project-wei495.cpp` | Main source file: paddle movement, brick grid, ball spawning/splitting via `PhysicsShapeList`, the shared ball collision handler, deferred removal, tone generation, HUD, and the game over / win screens. |
| `CGT-215-final-project-wei495/images/` | Paddle, ball and brick textures (6 row colors, plus a split variant of each). |
| `CGT-215-final-project-wei495/arial.ttf` | Font for the HUD and end-screen text. |
| `CGT-215-final-project-wei495/CGT-215-final-project-wei495.vcxproj` | Project settings: builds into the repo folder and copies `images/` next to the exe after each build. |
| `CGT-215-final-project-wei495/packages.config` | NuGet packages: `SFML_VS2019` and `SFPhysics`. |
| `CGT-215-final-project-wei495.slnx` | Visual Studio solution. |

## Known Quirks / Possible Improvements

- **Release build doesn't link:** SFPhysics' prebuilt Release library
  was built with whole-program optimization by a different compiler
  version, which fails with C1047. Build in **Debug**.
- **Debug and Release share one output folder** (the repo folder), so
  the exe there is whichever configuration was built last.
- **No cap on the number of balls:** splits can chain (up to 8 balls
  were seen in testing). A maximum would keep late-game chaos in check.
- **Split bricks follow a fixed pattern** (`SPLIT_EVERY`), so the
  layout is the same every game.
- **Speed-up applies only to new directions:** the faster speed takes
  effect when a ball leaves the paddle, is served, or splits; a ball
  bouncing between bricks keeps its old speed until the next paddle hit.
- **The ball does its own bouncing:** balls use restitution `-1`, which
  cancels SFPhysics' built-in bounce so balls can pass through each
  other. This relies on how SFPhysics resolves collisions internally.
- **Wall and paddle tones were assigned by choice:** the sound notes
  this is based on list `$02`, `$04` and `$08` for the top wall, side
  walls and paddle but don't say which is which.
- **`arial.ttf` is committed to a public repo:** Arial is licensed by
  Microsoft. The code already falls back to Windows' own copy, so the
  file could be removed.
- **Not yet done:** the polish and testing phases (days 11–14) of the
  build plan.

Brick colors from "Breakout (Atari 2600)" sprites by Electrus.
