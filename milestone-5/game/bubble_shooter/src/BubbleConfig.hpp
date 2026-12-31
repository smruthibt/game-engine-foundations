#pragma once

// Every tuning number and capacity of Bubble Shooter, in one place.
//
// Coordinates: the engine's 1920x1080 design space (Engine::GetBaseWidth/
// Height). Gameplay, collision, aiming, the grid and descent all use these
// world units; the engine's Scaling factor and a Camera map them to the window
// only when drawing.

#include <cstddef>

namespace bubble {

// --- the board -------------------------------------------------------------------
constexpr float BUBBLE_RADIUS = 32.0f;
constexpr float BUBBLE_DIAMETER = 2.0f * BUBBLE_RADIUS;
constexpr float ROW_HEIGHT = BUBBLE_DIAMETER * 0.8660254f;   // sqrt(3)/2: rows of a hex packing

constexpr int GRID_COLS = 12;   // even rows hold 12, odd rows (shifted right by a radius) hold 11
constexpr int GRID_ROWS = 18;   // more rows than can ever sit above the danger line

constexpr float BOARD_WIDTH = GRID_COLS * BUBBLE_DIAMETER;   // 768
constexpr float BOARD_LEFT = (1920.0f - BOARD_WIDTH) * 0.5f;  // 576
constexpr float BOARD_RIGHT = BOARD_LEFT + BOARD_WIDTH;       // 1344
constexpr float BOARD_TOP = 100.0f;                           // the ceiling before any descent
constexpr float BOARD_BOTTOM = 1060.0f;
constexpr float DANGER_Y = 880.0f;                            // an attached bubble touching this loses

// --- the launcher ----------------------------------------------------------------
constexpr float LAUNCHER_X = 960.0f;
constexpr float LAUNCHER_Y = 975.0f;
constexpr float MAX_AIM_DEGREES = 78.0f;           // from straight up, either side
constexpr float AIM_SPEED_MIN_DEG = 55.0f;         // a tap turns slowly, for fine aim...
constexpr float AIM_SPEED_MAX_DEG = 150.0f;        // ...and holding ramps up to this
constexpr float AIM_RAMP_SECONDS = 0.35f;
constexpr float SHOT_SPEED = 1500.0f;              // world units per second

// The projectile touches a bubble when the centres are this close. A little
// under a diameter, so a shot can slip through a gap exactly one bubble wide.
constexpr float CONTACT_DISTANCE = BUBBLE_DIAMETER * 0.85f;

// --- the aiming guide (same sweep as the projectile) -------------------------------
constexpr float GUIDE_LENGTH = 650.0f;
constexpr int GUIDE_BOUNCES = 1;
constexpr float PRECISION_GUIDE_LENGTH = 3200.0f;
constexpr int PRECISION_GUIDE_BOUNCES = 3;

// --- descent -----------------------------------------------------------------------
constexpr float DESCENT_PERIOD = 15.0f;        // seconds until the first descent
constexpr float DESCENT_PERIOD_STEP = 0.75f;   // each descent shortens the next...
constexpr float DESCENT_PERIOD_MIN = 8.0f;     // ...down to this
constexpr float DESCENT_ANIM_SECONDS = 0.35f;  // the board slides one row in this long

// --- precision mode (the LEFT+RIGHT chord) --------------------------------------------
constexpr double CHORD_WINDOW_SECONDS = 0.15;
constexpr float PRECISION_DURATION = 6.0f;
constexpr float PRECISION_COOLDOWN = 12.0f;    // counted from when the duration ends
constexpr float PRECISION_DESCENT_RATE = 0.35f; // the countdown runs at this rate while active

// --- scoring (see README: "Scoring and combo") ---------------------------------------
constexpr int POINTS_POP = 10;        // each bubble of a matched group
constexpr int POINTS_BLAST = 15;      // each bubble a bomb blast removes (the bombs too)
constexpr int POINTS_SHATTER = 40;    // an armored bubble broken to 0 armor
constexpr int POINTS_DROP = 20;       // each bubble cut off from the ceiling
constexpr int COMBO_MULTIPLIER_CAP = 5;
constexpr int CLEAR_BONUS = 500;
constexpr int MATCH_SIZE = 3;
constexpr int ARMOR_HP = 2;
constexpr int COLOR_COUNT = 4;

// --- memory budget -----------------------------------------------------------------
// The most cells the grid can hold: 9 even rows of 12 and 9 odd rows of 11.
constexpr std::size_t MAX_CELLS = (GRID_ROWS / 2) * GRID_COLS + (GRID_ROWS / 2) * (GRID_COLS - 1);   // 207
// Board objects that always exist: board background, the launcher zone below
// the danger line, two walls, the ceiling bar, the danger line, the launcher.
constexpr std::size_t STATIC_BOARD_OBJECTS = 7;
constexpr std::size_t MAX_PROJECTILES = 1;   // one shot in flight at a time
// Hard limit (no heap overflow): every cell full, the projectile and the
// static pieces fit, with a little slack.
constexpr std::size_t BOARD_OBJECT_CAPACITY = 224;
static_assert(BOARD_OBJECT_CAPACITY >= MAX_CELLS + MAX_PROJECTILES + STATIC_BOARD_OBJECTS,
              "the board pool must hold a full grid");
// Transient effects (pop rings, shards, falling bubbles). Optional: when this
// hard-limited pool is full, an effect is skipped and the game goes on.
constexpr std::size_t FX_OBJECT_CAPACITY = 192;

// Component pools are process-wide TypePools. The engine always lets these
// fall back to new when full, so they are sized to the object pools above
// and the HUD reports any heap fallback.
constexpr std::size_t TRANSFORM_POOL = BOARD_OBJECT_CAPACITY + FX_OBJECT_CAPACITY;
constexpr std::size_t RENDERABLE_POOL = BOARD_OBJECT_CAPACITY + FX_OBJECT_CAPACITY;
constexpr std::size_t BUBBLE_POOL = MAX_CELLS + MAX_PROJECTILES + 8;
constexpr std::size_t PROJECTILE_POOL = 4;
constexpr std::size_t FX_POOL = FX_OBJECT_CAPACITY;
constexpr std::size_t RIGIDBODY_POOL = FX_OBJECT_CAPACITY;
constexpr std::size_t LAUNCHER_POOL = 2;
constexpr std::size_t INPUTSTATE_POOL = 2;

} // namespace bubble
