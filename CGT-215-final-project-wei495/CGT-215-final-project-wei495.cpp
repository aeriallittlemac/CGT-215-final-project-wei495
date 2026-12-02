// CGT-215-final-project-wei495.cpp
// Breakout (Atari 2600 recreation) + Multi-Ball Split
//
// Built on the same SFML + SFPhysics patterns as Lab 08 (Duck Hunter):
//   - PhysicsSprite / PhysicsRectangle / PhysicsShapeList / World
//   - onCollision lambdas that only flag / queue work
//   - deferred add + remove after world.UpdatePhysics() each frame
//   - HUD text positioned with GetTextSize()
//
// Build plan coverage (Days 1-10):
//   Days 1-2  Core skeleton: window, World, paddle + MovePaddle, ball, walls
//   Days 3-5  Brick grid (6 rows x 10 cols) + deferred brick removal
//   Days 6-7  HUD (score / lives), lives-based loop, GAME OVER / YOU WIN
//   Days 8-10 Multi-Ball Split: split bricks, SplitBall(), per-ball
//             collision + removal, a life ends only when every ball is gone
// Sound: Atari 2600 tones generated in code (no sound files), see MakeTone.
//
// Controls: Left / Right to move, Space to serve (and to close at the end).

#include <iostream>
#include <SFML/Graphics.hpp>
#include <SFML/Audio.hpp>
#include <SFPhysics.h>
#include <vector>
#include <unordered_map>
#include <cmath>
#include <string>

using namespace std;
using namespace sf;
using namespace sfp;

// --- window ----------------------------------------------------------------
const int   WINDOW_W = 800;
const int   WINDOW_H = 600;

// --- walls -------------------------------------------------------------------
const float WALL_THICKNESS = 16.0f;
const Color WALL_GRAY(142, 142, 142);      // sampled from the sprite sheet

// --- paddle ------------------------------------------------------------------
const float PADDLE_SPEED = 0.5f;           // px per ms (Lab 8's KB_SPEED idea)
const float PADDLE_Y = WINDOW_H - 70.0f;   // leaves the bottom strip for the HUD

// --- ball --------------------------------------------------------------------
const float BASE_BALL_SPEED = 0.30f;       // px per ms
const float BALL_SPEED_STEP = 0.025f;      // added every BRICKS_PER_SPEEDUP
const int   BRICKS_PER_SPEEDUP = 8;
const float MAX_BOUNCE_DEG = 60.0f;        // paddle-edge hit = 60 deg off vertical
const float SERVE_DEG = 20.0f;             // serve heads up and a little right
const float SPLIT_FAN_DEG = 25.0f;         // split balls leave +/- 25 deg
const long  MAX_STEP_MS = 5;               // physics sub-step (see main loop)
const float PI_F = 3.14159265f;

// --- bricks ------------------------------------------------------------------
const int   BRICK_ROWS = 6;
const int   BRICK_COLS = 10;
const float BRICK_W = 70.0f;               // must match the brick PNGs
const float BRICK_H = 24.0f;
const float BRICK_GAP = 6.0f;
const float BRICK_TOP = 70.0f;             // y of the first row's top edge
// farther from the paddle = worth more (top row first)
const int   ROW_POINTS[BRICK_ROWS] = { 7, 7, 5, 5, 3, 1 };
const int   SPLIT_EVERY = 7;               // about 1 brick in 7 is a split brick

// --- game --------------------------------------------------------------------
const int   START_LIVES = 3;

// --- sound (Atari 2600 TIA, one channel) -----------------------------------
// The original sets AUDC0 = $0C (div 6, pure tone) and AUDV0 = $0F for every
// sound and only changes the pitch register AUDF0. Each note holds 6 frames.
const float TIA_CLOCK_HZ = 31399.5f;       // NTSC audio clock: 3579545 / 114
const unsigned SAMPLE_RATE = 44100;
const int   NOTE_MS = 100;                 // 6 frames at 60 fps
const float TONE_VOLUME = 0.3f;            // $0F is full scale; softened for speakers
// tone slots: 0-5 = brick rows (top row first), then paddle / side / top wall
const int   TONE_PADDLE = 6;
const int   TONE_SIDE_WALL = 7;
const int   TONE_TOP_WALL = 8;
const int   TONE_COUNT = 9;
// AUDF0 values: bricks $0A..$1C (top row = highest pitch), then $08, $04, $02
const int   TONE_AUDF[TONE_COUNT] = { 0x0A, 0x0C, 0x10, 0x12, 0x16, 0x1C,
                                      0x08, 0x04, 0x02 };

// Everything a ball's collision handler needs to reach, bundled so the SAME
// handler can be attached to the first ball and to every split ball.
struct GameRefs {
    World& world;
    PhysicsShapeList<PhysicsSprite>& balls;
    PhysicsShapeList<PhysicsSprite>& bricks;
    PhysicsSprite& paddle;
    PhysicsRectangle& topWall;
    PhysicsRectangle& leftWall;
    PhysicsRectangle& rightWall;
    PhysicsRectangle& bottomSensor;
    Texture& ballTex;
    unordered_map<PhysicsSprite*, int>& brickPoints;
    unordered_map<PhysicsSprite*, bool>& brickIsSplit;
    vector<PhysicsSprite*>& bricksToRemove;
    vector<PhysicsSprite*>& ballsToRemove;
    vector<PhysicsSprite*>& ballsToSplit;
    float& ballSpeed;
    int& ballsAlive;
    int& pendingTone;                      // which tone to play this frame, -1 = none
};

void LoadTex(Texture& tex, string filename) {
    if (!tex.loadFromFile(filename)) {
        cout << "Could not load " << filename << endl;
    }
}

// ---------------------------------------------------------------------------
// MovePaddle  (MoveCrossbow from Lab 8, renamed + kept between the walls)
//   if right arrow held, move paddle right by speed * elapsed time
//   if left arrow held, move paddle left by speed * elapsed time
//   clamp so the paddle never slides into a wall
// ---------------------------------------------------------------------------
void MovePaddle(PhysicsSprite& paddle, int elapsedMS) {
    Vector2f newPos(paddle.getCenter());
    if (Keyboard::isKeyPressed(Keyboard::Right)) {
        newPos.x = newPos.x + (PADDLE_SPEED * elapsedMS);
    }
    if (Keyboard::isKeyPressed(Keyboard::Left)) {
        newPos.x = newPos.x - (PADDLE_SPEED * elapsedMS);
    }
    float half = paddle.getSize().x / 2;
    float minX = WALL_THICKNESS + half;
    float maxX = WINDOW_W - WALL_THICKNESS - half;
    if (newPos.x < minX) newPos.x = minX;
    if (newPos.x > maxX) newPos.x = maxX;
    paddle.setCenter(newPos);
}

// ---------------------------------------------------------------------------
// GetTextSize  (unchanged from Lab 8)
// ---------------------------------------------------------------------------
Vector2f GetTextSize(Text text) {
    FloatRect r = text.getGlobalBounds();
    return Vector2f(r.width, r.height);
}

// ---------------------------------------------------------------------------
// QueueUnique  (QueueDuckRemoval from Lab 8, generalized)
//   add `p` to `list` ONLY if it isn't already there, so one object can't be
//   processed twice in a frame (e.g. a ball touching the same brick on two
//   physics sub-steps)
// ---------------------------------------------------------------------------
//   returns true if it was newly added
bool QueueUnique(PhysicsSprite* p, vector<PhysicsSprite*>& list) {
    for (PhysicsSprite* existing : list) {
        if (existing == p) {
            return false;
        }
    }
    list.push_back(p);
    return true;
}

// ---------------------------------------------------------------------------
// FindHitBrick
//   Lab 8 compared against ONE known object with ==. A ball can hit any of
//   60 bricks, so walk the brick list and compare with == against each one.
//   Still identity comparison, no casts.
//   returns the brick that was hit, or nullptr if `other` isn't a brick
// ---------------------------------------------------------------------------
PhysicsSprite* FindHitBrick(PhysicsBody& other, PhysicsShapeList<PhysicsSprite>& bricks) {
    for (PhysicsSprite& brick : bricks) {
        if (other == brick) {
            return &brick;
        }
    }
    return nullptr;
}

// ---------------------------------------------------------------------------
// VelocityAtAngle
//   0 deg = straight up, positive = toward the right. Up is negative y.
// ---------------------------------------------------------------------------
Vector2f VelocityAtAngle(float degrees, float speed) {
    float rad = degrees * PI_F / 180.0f;
    return Vector2f(speed * sin(rad), -speed * cos(rad));
}

// ---------------------------------------------------------------------------
// Reflect
//   bounce velocity `v` off a surface whose normal `n` points from the ball
//   toward what it hit. Only bounces if the ball is moving INTO the surface,
//   so touching the same wall on two sub-steps can't flip it back.
// ---------------------------------------------------------------------------
Vector2f Reflect(Vector2f v, Vector2f n) {
    float into = v.x * n.x + v.y * n.y;
    if (into <= 0) {
        return v;
    }
    return Vector2f(v.x - 2 * into * n.x, v.y - 2 * into * n.y);
}

// ---------------------------------------------------------------------------
// BrickRow  -- which row (0 = top) a brick is in, from its position
// ---------------------------------------------------------------------------
int BrickRow(PhysicsSprite* brick) {
    int row = (int)((brick->getCenter().y - BRICK_TOP) / (BRICK_H + BRICK_GAP));
    if (row < 0) row = 0;
    if (row >= BRICK_ROWS) row = BRICK_ROWS - 1;
    return row;
}

// ---------------------------------------------------------------------------
// MakeTone
//   fill `buf` with one Atari note: a square wave at the pitch the TIA chip
//   makes for this AUDF0 value with AUDC0 = $0C (clock / 6 / (AUDF0 + 1)),
//   held for NOTE_MS. Same SoundBuffer class Balloon Buster loads from an
//   .ogg file; here the samples are computed instead of read from disk.
// ---------------------------------------------------------------------------
void MakeTone(SoundBuffer& buf, int audf) {
    float freq = TIA_CLOCK_HZ / (6.0f * (audf + 1));
    unsigned count = SAMPLE_RATE * NOTE_MS / 1000;
    Int16 amp = (Int16)(32767 * TONE_VOLUME);
    vector<Int16> samples(count);
    for (unsigned i = 0; i < count; i++) {
        float cycles = i * freq / SAMPLE_RATE;
        float phase = cycles - floor(cycles);
        samples[i] = (phase < 0.5f) ? amp : (Int16)-amp;
    }
    if (!buf.loadFromSamples(samples.data(), count, 1, SAMPLE_RATE)) {
        cout << "Could not build tone " << audf << endl;
    }
}

// ---------------------------------------------------------------------------
// AttachBallCollision
//   every ball (the first one AND every split ball) runs this same logic.
//   The ball does its OWN bouncing (see SpawnBall), which is what lets
//   balls pass through each other:
//     - paddle: re-aim based on WHERE it hit (center = straight up,
//       edges = up to MAX_BOUNCE_DEG). Classic Breakout control.
//     - bottom sensor: queue THIS ball for removal (it got past the paddle)
//     - wall: reflect
//     - brick: reflect, queue the brick for removal; split brick -> also
//       queue THIS ball to split
//     - another ball: nothing, they pass through each other
//   Changing velocity is safe right here. Adding / removing bodies is NOT,
//   so those only go into queues that main() handles after UpdatePhysics.
//   Sounds are also just flagged (pendingTone) and played after physics,
//   and only on a REAL bounce: physics runs in sub-steps, so the same
//   contact can be reported twice and must not beep twice.
// ---------------------------------------------------------------------------
void AttachBallCollision(PhysicsSprite& ball, GameRefs& g) {
    PhysicsSprite* self = &ball;
    GameRefs* gp = &g;
    ball.onCollision = [self, gp](PhysicsBodyCollisionResult result) {
        GameRefs& game = *gp;

        // the ball is usually object1, but check so either side works;
        // `n` always points from this ball toward the thing it touched
        bool selfIsFirst = (result.object1 == *self);
        PhysicsBody& other = selfIsFirst ? result.object2 : result.object1;
        Vector2f n = selfIsFirst ? result.normal : -result.normal;

        if (other == game.paddle) {
            if (self->getVelocity().y <= 0) {
                return;                     // already heading up: same contact again
            }
            float half = game.paddle.getSize().x / 2;
            float offset = (self->getCenter().x - game.paddle.getCenter().x) / half;
            if (offset < -1) offset = -1;
            if (offset > 1) offset = 1;
            self->setVelocity(VelocityAtAngle(offset * MAX_BOUNCE_DEG, game.ballSpeed));
            game.pendingTone = TONE_PADDLE;
            return;
        }
        if (other == game.bottomSensor) {
            QueueUnique(self, game.ballsToRemove);
            return;
        }
        if (other == game.topWall || other == game.leftWall || other == game.rightWall) {
            Vector2f before = self->getVelocity();
            Vector2f after = Reflect(before, n);
            if (after != before) {
                self->setVelocity(after);
                game.pendingTone = (other == game.topWall) ? TONE_TOP_WALL : TONE_SIDE_WALL;
            }
            return;
        }
        PhysicsSprite* brick = FindHitBrick(other, game.bricks);
        if (brick != nullptr) {
            self->setVelocity(Reflect(self->getVelocity(), n));
            if (QueueUnique(brick, game.bricksToRemove)) {
                game.pendingTone = BrickRow(brick);
            }
            auto split = game.brickIsSplit.find(brick);
            if (split != game.brickIsSplit.end() && split->second) {
                QueueUnique(self, game.ballsToSplit);
            }
        }
        // anything else is another ball: ignore it
        };
}

// ---------------------------------------------------------------------------
// SpawnBall  (SpawnDuck from Lab 8, same shape)
//   create a ball in the balls list, give it the ball texture, place it,
//   give it a velocity, attach the shared collision handler, add to world.
//   Restitution -1 makes SFPhysics' own bounce impulse (1 + e) * ... come
//   out to zero, so the engine never bounces a ball by itself; every bounce
//   happens in AttachBallCollision. That's what lets balls overlap freely.
// ---------------------------------------------------------------------------
void SpawnBall(GameRefs& g, Vector2f center, Vector2f velocity) {
    PhysicsSprite& ball = g.balls.Create();
    ball.setTexture(g.ballTex);
    ball.setCenter(center);
    ball.setRestitution(-1.0f);
    ball.setVelocity(velocity);
    AttachBallCollision(ball, g);
    g.world.AddPhysicsBody(ball);
    g.ballsAlive++;
}

// ---------------------------------------------------------------------------
// ServeBall
//   a fresh ball just above the paddle, heading up and a little right
// ---------------------------------------------------------------------------
void ServeBall(GameRefs& g) {
    Vector2f c = g.paddle.getCenter();
    c.y = c.y - 24;
    SpawnBall(g, c, VelocityAtAngle(SERVE_DEG, g.ballSpeed));
}

// ---------------------------------------------------------------------------
// SplitBall  -- the Multi-Ball Split feature
//   the original ball keeps going; two new balls appear where it is and fan
//   out +/- SPLIT_FAN_DEG around its current heading, so 1 ball becomes 3.
//   called only AFTER UpdatePhysics, never from inside onCollision
// ---------------------------------------------------------------------------
void SplitBall(PhysicsSprite& original, GameRefs& g) {
    Vector2f c = original.getCenter();
    Vector2f v = original.getVelocity();
    // current heading in our "0 = straight up" degrees
    float heading = atan2(v.x, -v.y) * 180.0f / PI_F;
    SpawnBall(g, c, VelocityAtAngle(heading - SPLIT_FAN_DEG, g.ballSpeed));
    SpawnBall(g, c, VelocityAtAngle(heading + SPLIT_FAN_DEG, g.ballSpeed));
}

// ---------------------------------------------------------------------------
// BuildBricks
//   6 rows x 10 columns, built once (instead of SpawnDuck's timer)
//   each brick: row texture, static, point value by row
//   about 1 in SPLIT_EVERY bricks is a split brick (white diamond texture)
//   returns how many bricks were built
// ---------------------------------------------------------------------------
int BuildBricks(PhysicsShapeList<PhysicsSprite>& bricks, World& world,
    Texture rowTex[], Texture splitTex[],
    unordered_map<PhysicsSprite*, int>& brickPoints,
    unordered_map<PhysicsSprite*, bool>& brickIsSplit) {

    float rowWidth = BRICK_COLS * BRICK_W + (BRICK_COLS - 1) * BRICK_GAP;
    float left = (WINDOW_W - rowWidth) / 2;
    int count = 0;

    for (int row = 0; row < BRICK_ROWS; row++) {
        for (int col = 0; col < BRICK_COLS; col++) {
            bool isSplit = ((row * BRICK_COLS + col) % SPLIT_EVERY == 3);

            PhysicsSprite& brick = bricks.Create();
            brick.setTexture(isSplit ? splitTex[row] : rowTex[row]);
            float cx = left + col * (BRICK_W + BRICK_GAP) + BRICK_W / 2;
            float cy = BRICK_TOP + row * (BRICK_H + BRICK_GAP) + BRICK_H / 2;
            brick.setCenter(Vector2f(cx, cy));
            brick.setStatic(true);
            world.AddPhysicsBody(brick);

            brickPoints[&brick] = ROW_POINTS[row];
            brickIsSplit[&brick] = isSplit;
            count++;
        }
    }
    return count;
}

// ---------------------------------------------------------------------------
// MakeWall  -- a static PhysicsRectangle, same as Lab 8's top / rightWall
// ---------------------------------------------------------------------------
void MakeWall(PhysicsRectangle& wall, World& world, Vector2f size, Vector2f center) {
    wall.setSize(size);
    wall.setCenter(center);
    wall.setStatic(true);
    world.AddPhysicsBody(wall);
}

// ---------------------------------------------------------------------------
// PollWindow  -- Lessons Learned fix: Lab 8 never polled events, so the
//   window's close button did nothing. Returns false once it's closed.
// ---------------------------------------------------------------------------
bool PollWindow(RenderWindow& window) {
    Event event;
    while (window.pollEvent(event)) {
        if (event.type == Event::Closed) {
            window.close();
        }
    }
    return window.isOpen();
}

// ---------------------------------------------------------------------------
// DrawCentered  -- one line of text centered at (x, y)
// ---------------------------------------------------------------------------
void DrawCentered(RenderWindow& window, Font& fnt, string words, float x, float y) {
    Text text;
    text.setString(words);
    text.setFont(fnt);
    Vector2f sz = GetTextSize(text);
    text.setPosition(x - (sz.x / 2), y - (sz.y / 2));
    window.draw(text);
}

int main()
{
    RenderWindow window(VideoMode(WINDOW_W, WINDOW_H), "Breakout");
    World world(Vector2f(0, 0));            // no gravity, velocity only
    int score(0);
    int lives(START_LIVES);
    float ballSpeed(BASE_BALL_SPEED);
    int bricksDestroyed(0);
    int ballsAlive(0);
    int pendingTone(-1);
    bool waitingToServe(true);

    // --- textures --------------------------------------------------------
    Texture paddleTex, ballTex;
    LoadTex(paddleTex, "images/paddle.png");
    LoadTex(ballTex, "images/ball.png");
    Texture rowTex[BRICK_ROWS];
    Texture splitTex[BRICK_ROWS];
    for (int i = 0; i < BRICK_ROWS; i++) {
        LoadTex(rowTex[i], "images/brick" + to_string(i) + ".png");
        LoadTex(splitTex[i], "images/brick" + to_string(i) + "_split.png");
    }

    // --- paddle ------------------------------------------------------------
    // static = the ball can't shove it; MovePaddle moves it with setCenter
    PhysicsSprite paddle;
    paddle.setTexture(paddleTex);
    paddle.setCenter(Vector2f(WINDOW_W / 2.0f, PADDLE_Y));
    paddle.setStatic(true);
    world.AddPhysicsBody(paddle);

    // --- walls -------------------------------------------------------------
    // top, left, right bounce the ball. The bottom is left OPEN (like Lab 8's
    // missing left wall); a sensor just below the screen catches missed balls
    // the same way Lab 8's rightWall caught ducks.
    PhysicsRectangle topWall, leftWall, rightWall, bottomSensor;
    MakeWall(topWall, world, Vector2f(WINDOW_W, WALL_THICKNESS),
        Vector2f(WINDOW_W / 2.0f, WALL_THICKNESS / 2));
    MakeWall(leftWall, world, Vector2f(WALL_THICKNESS, WINDOW_H),
        Vector2f(WALL_THICKNESS / 2, WINDOW_H / 2.0f));
    MakeWall(rightWall, world, Vector2f(WALL_THICKNESS, WINDOW_H),
        Vector2f(WINDOW_W - WALL_THICKNESS / 2, WINDOW_H / 2.0f));
    MakeWall(bottomSensor, world, Vector2f(WINDOW_W, 40),
        Vector2f(WINDOW_W / 2.0f, WINDOW_H + 30));

    // the grey border you see (drawing only; the PhysicsRectangles above
    // do the actual bouncing)
    RectangleShape topVis(Vector2f(WINDOW_W, WALL_THICKNESS));
    RectangleShape leftVis(Vector2f(WALL_THICKNESS, WINDOW_H));
    RectangleShape rightVis(Vector2f(WALL_THICKNESS, WINDOW_H));
    topVis.setFillColor(WALL_GRAY);
    leftVis.setFillColor(WALL_GRAY);
    rightVis.setFillColor(WALL_GRAY);
    rightVis.setPosition(WINDOW_W - WALL_THICKNESS, 0);

    // --- bricks ------------------------------------------------------------
    PhysicsShapeList<PhysicsSprite> bricks;
    unordered_map<PhysicsSprite*, int> brickPoints;
    unordered_map<PhysicsSprite*, bool> brickIsSplit;
    int bricksRemaining = BuildBricks(bricks, world, rowTex, splitTex,
        brickPoints, brickIsSplit);

    // --- balls + deferred work queues -------------------------------------
    PhysicsShapeList<PhysicsSprite> balls;
    vector<PhysicsSprite*> bricksToRemove;
    vector<PhysicsSprite*> ballsToRemove;
    vector<PhysicsSprite*> ballsToSplit;

    GameRefs g{ world, balls, bricks, paddle, topWall, leftWall, rightWall,
        bottomSensor, ballTex, brickPoints, brickIsSplit,
        bricksToRemove, ballsToRemove, ballsToSplit, ballSpeed, ballsAlive,
        pendingTone };

    // --- sound: one SoundBuffer per tone, ONE Sound = one channel ----------
    // like the 2600, a new note cuts off the one still playing, so a
    // multi-ball burst is a quick run of blips, not a pile-up
    SoundBuffer tones[TONE_COUNT];
    for (int i = 0; i < TONE_COUNT; i++) {
        MakeTone(tones[i], TONE_AUDF[i]);
    }
    Sound beeper;

    // --- font --------------------------------------------------------------
    // arial.ttf next to the project if it's there, otherwise Windows' own
    // copy, so a fresh clone runs without copying the font in by hand
    Font fnt;
    if (!fnt.loadFromFile("arial.ttf") &&
        !fnt.loadFromFile("C:/Windows/Fonts/arial.ttf")) {
        cout << "Could not load font (arial.ttf)." << endl;
        exit(3);
    }

    // --- drawing (used every frame AND for the final GAME OVER frame) -----
    auto drawScene = [&]() {
        window.clear();
        for (PhysicsSprite& brick : bricks) {
            window.draw(brick);
        }
        for (PhysicsSprite& ball : balls) {
            window.draw(ball);
        }
        window.draw(paddle);
        window.draw(topVis);
        window.draw(leftVis);
        window.draw(rightVis);

        // score: bottom-right corner
        Text scoreText;
        scoreText.setString("SCORE " + to_string(score));
        scoreText.setFont(fnt);
        scoreText.setCharacterSize(24);
        Vector2f scoreSz = GetTextSize(scoreText);
        scoreText.setPosition(Vector2f(WINDOW_W - WALL_THICKNESS - 10 - scoreSz.x,
            WINDOW_H - 16 - scoreSz.y));
        window.draw(scoreText);

        // lives: bottom-left corner
        Text livesText;
        livesText.setString("LIVES " + to_string(lives));
        livesText.setFont(fnt);
        livesText.setCharacterSize(24);
        Vector2f livesSz = GetTextSize(livesText);
        livesText.setPosition(Vector2f(WALL_THICKNESS + 10, WINDOW_H - 16 - livesSz.y));
        window.draw(livesText);
        };

    Clock clock;
    Time lastTime(clock.getElapsedTime());
    Time currentTime(lastTime);

    // =======================================================================
    // MAIN GAME LOOP
    //   while lives remain AND bricks remain AND the window is open:
    //     step physics in small sub-steps (onCollision only bounces/queues)
    //     resolve deferred work, in this order:
    //       1. splits  -- spawn 2 new balls per queued ball
    //       2. bricks  -- score, count, remove, maybe speed up
    //       3. balls   -- remove any that got past the paddle (sensor OR a
    //                     plain off-screen check, Lessons Learned fix)
    //       4. no balls left? lose a life, wait for Space to serve again
    //     move the paddle; serve on Space if waiting
    //     draw everything
    // =======================================================================
    while (lives > 0 && bricksRemaining > 0 && PollWindow(window)) {
        currentTime = clock.getElapsedTime();
        Time deltaTime = currentTime - lastTime;
        long deltaMS = deltaTime.asMilliseconds();

        if (deltaMS > 9) {
            lastTime = currentTime;
            if (deltaMS > 100) {
                deltaMS = 100;              // e.g. window was dragged; don't jump
            }

            // Sub-steps: a fast ball can move further in one big step than
            // a brick is tall and skip right past it. Small steps prevent that.
            long remaining = deltaMS;
            while (remaining > 0) {
                long step = (remaining > MAX_STEP_MS) ? MAX_STEP_MS : remaining;
                world.UpdatePhysics(step);
                remaining -= step;
            }

            // --- 1. splits (before removals, so a ball that splits and falls
            //        in the same frame still produces its two new balls) ---
            for (PhysicsSprite* b : ballsToSplit) {
                SplitBall(*b, g);
            }
            ballsToSplit.clear();

            // --- 2. bricks ---
            for (PhysicsSprite* brick : bricksToRemove) {
                score += brickPoints[brick];
                bricksRemaining--;
                bricksDestroyed++;
                if (bricksDestroyed % BRICKS_PER_SPEEDUP == 0) {
                    ballSpeed += BALL_SPEED_STEP;
                }
                brickPoints.erase(brick);
                brickIsSplit.erase(brick);
                world.RemovePhysicsBody(*brick);
                bricks.QueueRemove(*brick);
            }
            bricksToRemove.clear();

            // --- 3. balls that got past the paddle ---
            for (PhysicsSprite& ball : balls) {
                Vector2f c = ball.getCenter();
                if (c.y > WINDOW_H + 60 || c.x < -60 || c.x > WINDOW_W + 60) {
                    QueueUnique(&ball, ballsToRemove);
                }
            }
            for (PhysicsSprite* b : ballsToRemove) {
                world.RemovePhysicsBody(*b);
                balls.QueueRemove(*b);
                ballsAlive--;
            }
            ballsToRemove.clear();
            bricks.DoRemovals();
            balls.DoRemovals();

            // --- 4. a life ends only when EVERY ball is gone ---
            if (!waitingToServe && ballsAlive <= 0) {
                lives--;
                waitingToServe = true;
            }

            // --- sound: the last hit this frame wins the single channel ---
            if (pendingTone >= 0) {
                beeper.setBuffer(tones[pendingTone]);   // stops the old note
                beeper.play();
                pendingTone = -1;
            }

            // --- input ---
            MovePaddle(paddle, deltaMS);
            if (waitingToServe && lives > 0 && Keyboard::isKeyPressed(Keyboard::Space)) {
                ServeBall(g);
                waitingToServe = false;
            }

            // --- draw ---
            drawScene();
            if (waitingToServe && lives > 0) {
                DrawCentered(window, fnt, "Press SPACE to serve",
                    WINDOW_W / 2.0f, PADDLE_Y - 120);
            }
            window.display();
        }
    }

    if (!window.isOpen()) {
        return 0;
    }

    // --- game over / win ---------------------------------------------------
    // redraw the last frame, then the result on top
    drawScene();
    DrawCentered(window, fnt, bricksRemaining == 0 ? "YOU WIN" : "GAME OVER",
        WINDOW_W / 2.0f, WINDOW_H / 2.0f);
    window.display();

    // Hold until Space is pressed again (or the window is closed). Lessons
    // Learned fix: poll events and sleep briefly instead of spinning a CPU
    // core like Lab 8's wait loop. Wait for Space to be let go first, in
    // case it's still held from serving.
    while (PollWindow(window) && Keyboard::isKeyPressed(Keyboard::Space)) {
        sf::sleep(milliseconds(10));
    }
    while (PollWindow(window)) {
        if (Keyboard::isKeyPressed(Keyboard::Space)) {
            break;
        }
        sf::sleep(milliseconds(10));
    }

    return 0;
}
