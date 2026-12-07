# main.cpp config block — DRAFT (nothing applied yet)

## Plan

1. Add one `CONFIGURATION` section right after the `#pragma comment` lines.
   Everything you'd want to tweak goes there, grouped by topic.
2. Replace each hard-coded number in the code with its config name.
   The **"Replaces"** column below says where each one is used now.
3. Leave the **runtime state** (`rotX`, `camZ`, `g_pose`, `isRunning` ...) where it is.
   It isn't config, it's what changes while the program runs.
4. Leave the **animation data** in place: joint limits, `KEYS_SLASH/SWEEP/PUNCH/CAST`,
   `ULT_KEYS`, ult camera shots, cloth deform maths, weapon geometry, the shader.
   Those are big tables that belong with the code that uses them. At the top of
   the file they'd bury the real knobs. (I can move the material table too if you want.)

Values below are exactly what the code uses today, so applying this changes **no behaviour**.

### Duplicates this cleanup fixes (same value typed in more than one place)
| Value | Where it's typed now |
|---|---|
| Highlight timer `2.0f` | lines 322, 3195, 3225, 3230 |
| Default zoom `10.0f` | lines 103, 3189 |
| Camera eye/target `(0,-0.5,camZ)` / `(0,-1.1,0)` | lines 2558, 3425-3426 |
| Wireframe green `(0.2,0.9,0.4)` | lines 2862, 3443 |
| Highlight yellow `(1,0.85,0.1)` | lines 2000, 2845 |
| Window size `1000x700` | lines 114-115, 3532 |
| Thigh/shin length `1.26 / 1.78` | lines 1407-1408, 1644 |
| Ult darkening envelope `(0.3, 4.7, 0.6)` | lines 2049, 2439, 2723 |
| Ice colour `(0.62,0.90,1.0)` | `ICE_COL` (2027) **and** retyped at line 1795 |

---

## Proposed block

```cpp
//====================================================================
//  CONFIGURATION - tweak values here
//  Colours are RGB 0..1 (RGBA where a 4th value is listed)
//====================================================================
const float PI = 3.14159265f;

// ---------------- Window ----------------
const char  WINDOW_TITLE[]   = "Samurai";
const int   WINDOW_W         = 1000;
const int   WINDOW_H         = 700;
const float MAX_FRAME_DT     = 0.05f;    // clamp dt so a hitch doesn't teleport anything

// ---------------- Camera ----------------
const float CAM_START_Z      = 10.0f;    // default zoom distance (also used by 'C' reset)
const float CAM_MIN_Z        = 4.0f;     // closest zoom
const float CAM_MAX_Z        = 25.0f;    // furthest zoom (max zoom depth)
const float CAM_ZOOM_STEP    = 0.5f;     // per I/O key or wheel notch
const float CAM_KEY_STEP     = 5.0f;     // degrees per numpad press
const float MOUSE_SENS       = 0.4f;     // degrees per pixel (right-drag)
const float CAM_EYE_Y        = -0.5f;    // camera height
const float CAM_TARGET_Y     = -1.1f;    // look-at height
const double FOV_Y           = 45.0;
const double NEAR_PLANE      = 0.1;
const double FAR_PLANE       = 100.0;

// ---------------- Textures ----------------
const char* const OUTFIT_TEXTURE_FILES[4] = {
	"textures/fire.png", "textures/lighting.png", "textures/earth.png", "textures/ice.png"
};
enum SkyFace { SKY_RIGHT, SKY_LEFT, SKY_TOP, SKY_BOTTOM, SKY_FRONT, SKY_BACK, SKY_FACE_COUNT };
const char* const SKYBOX_TEXTURE_FILES[SKY_FACE_COUNT] = { /* unchanged */ };
const char* const FLOOR_TEXTURE_FILE = "textures/floor.png";

// ---------------- Environment ----------------
const float SKY_HALF         = 50.0f;    // cube half-size; corner (~87) must stay inside FAR_PLANE
const float FLOOR_HALF       = 30.0f;    // floor extends +-30 units
const float FLOOR_TILE       = 2.0f;     // world units per texture repeat
const int   FLOOR_DIVS       = 40;       // subdivisions (smoother per-vertex lighting)
const float FLOOR_SINK       = 0.01f;    // floor sits this far under the lowest vertex
const float FLOOR_AMBIENT    = 0.6f;
const float FLOOR_DIFFUSE    = 0.9f;
const float FLOOR_WIRE_COL[3]    = { 0.15f, 0.45f, 0.25f };
const float SKY_TINT_OFF         = 0.55f;                     // sky brightness in "Off" mode
const float SKY_TINT_NIGHT[3]    = { 0.22f, 0.27f, 0.45f };
const float SKY_FALLBACK_ZENITH[3]  = { 0.28f, 0.45f, 0.72f };  // built-in sky (no files)
const float SKY_FALLBACK_HORIZON[3] = { 0.78f, 0.80f, 0.82f };
const float SKY_FALLBACK_GROUND[3]  = { 0.30f, 0.29f, 0.27f };

// ---------------- Lights (directional, w = 0) ----------------
const GLfloat KEY_LIGHT_POS[4]  = {  4.0f, 8.0f, -6.0f, 0.0f };
const GLfloat FILL_LIGHT_POS[4] = { -6.0f, 2.0f, -4.0f, 0.0f };
const GLfloat RIM_LIGHT_POS[4]  = {  0.0f, 5.0f,  8.0f, 0.0f };
// (Per-mode light colours stay in applyLightingMode() - see "optional" at the bottom.)

// ---------------- Wireframe / joint selection ----------------
const float WIRE_COL[3]          = { 0.2f, 0.9f, 0.4f };     // wireframe model colour
const float HIGHLIGHT_COL[3]     = { 1.0f, 0.85f, 0.1f };    // selected joint (wireframe + marker)
const float HIGHLIGHT_EMISSION[3]= { 0.35f, 0.28f, 0.02f };  // glow on the selected joint's meshes (solid)
const float JOINT_MARKER_ALPHA   = 0.85f;
const float JOINT_MARKER_RADIUS  = 0.045f;
const float HIGHLIGHT_DURATION   = 2.0f;   // seconds the highlight stays after a key press
const float JOINT_SPEED          = 90.0f;  // degrees/sec when holding Left/Right
const int   START_AXIS           = 1;      // 0 = pitch, 1 = yaw, 2 = roll

// ---------------- Animation speeds ----------------
const float RUN_SPEED            = 8.5f;   // run cycle radians/sec
const float BREATHE_SPEED        = 1.6f;   // idle breathing
const float HAND_EASE            = 12.0f;  // how fast hands blend between shapes
const float SHOWCASE_STAGE_TIME  = 4.0f;   // seconds per showcase stage
const float THIGH_LEN            = 1.26f;  // hip pivot -> knee pivot (squat / ult crouch)
const float SHIN_LEN             = 1.78f;  // knee pivot -> ankle pivot

// ---------------- Weapon trail ----------------
const float TRAIL_LIFE           = 0.25f;  // seconds each trail sample lives
const float TRAIL_ALPHA          = 0.55f;
const float TRAIL_START_U        = 0.30f;  // portion of the swing that records a trail
const float TRAIL_END_U          = 0.75f;
const float TRAIL_STAFF_COL[3]   = { 1.0f, 0.8f, 0.35f };    // staff trail with default outfit
// Trail colour per outfit: Default, Fire, Lightning, Earth, Ice
const float ELEMENT_COL[5][3] = {
	{ 0.85f, 0.90f, 1.00f }, { 1.00f, 0.45f, 0.10f }, { 0.40f, 0.70f, 1.00f },
	{ 0.75f, 0.55f, 0.25f }, { 0.70f, 0.95f, 1.00f }
};

// ---------------- Projectiles (staff cast, E) ----------------
const int   MAX_PROJECTILES      = 40;     // amount alive at once
const float PROJ_GRAVITY         = 9.8f;   // only the earth boulder falls
const float PROJ_FADE_TIME       = 0.3f;   // fade-out at end of life
const float CAST_FIRE_POINT      = 0.5f;   // fraction of the cast anim when it launches
//                       speed   life   upward kick
struct ProjTuning { float speed, life, up; };
const ProjTuning PROJ_TUNING[4] = {
	{  7.0f, 2.5f, 0.4f },   // Fire
	{ 30.0f, 0.8f, 0.0f },   // Lightning
	{  9.0f, 2.5f, 4.5f },   // Earth
	{ 16.0f, 2.0f, 0.2f }    // Ice
};

// Fireball
const float FIRE_OUTER_COL[4]    = { 1.0f, 0.45f, 0.08f, 0.6f };
const float FIRE_CORE_COL[3]     = { 1.0f, 0.92f, 0.55f };
const float FIRE_TAIL_COL[3]     = { 1.0f, 0.35f, 0.05f };   // green drops by 0.05 per puff
const float FIRE_OUTER_RADIUS    = 0.34f;
const float FIRE_CORE_RADIUS     = 0.18f;
const float FIRE_TAIL_RADIUS     = 0.24f;  // biggest tail puff (shrinks by 0.03 per puff)
const int   FIRE_TAIL_PUFFS      = 5;
// Lightning bolt
const float BOLT_GLOW_COL[4]     = { 0.35f, 0.6f, 1.0f, 0.35f };
const float BOLT_CORE_COL[3]     = { 0.95f, 0.97f, 1.0f };
const float BOLT_HEAD_COL[4]     = { 0.7f, 0.85f, 1.0f, 0.7f };
const float BOLT_GLOW_WIDTH      = 7.0f;   // pixels
const float BOLT_CORE_WIDTH      = 2.5f;
const float BOLT_HEAD_RADIUS     = 0.14f;
const float BOLT_MAX_TAIL        = 4.0f;   // world units
const float BOLT_JITTER          = 0.35f;  // zig-zag amount
const int   BOLT_SEGMENTS        = 12;
// Earth boulder
const float EARTH_AMB[3]         = { 0.16f, 0.11f, 0.07f };
const float EARTH_DIF[3]         = { 0.45f, 0.33f, 0.21f };
const float EARTH_RADIUS         = 0.32f;
const float EARTH_SPIN           = 420.0f; // degrees/sec
// Ice shard
const float ICE_SHARD_AMB[3]     = { 0.30f, 0.40f, 0.50f };
const float ICE_SHARD_DIF[3]     = { 0.62f, 0.84f, 0.98f };
const float ICE_SHARD_EMISSION[3]= { 0.08f, 0.15f, 0.22f };
const float ICE_HALO_COL[4]      = { 0.6f, 0.9f, 1.0f, 0.25f };
const float ICE_SHARD_RADIUS     = 0.11f;
const float ICE_SHARD_LENGTH     = 0.65f;
const float ICE_HALO_RADIUS      = 0.3f;
const float ICE_SHARD_SPIN       = 540.0f;

// ---------------- Tears (Cry action) ----------------
const float TEAR_COL[3]          = { 0.55f, 0.80f, 1.0f };
const float TEAR_RADIUS          = 0.028f;
const int   TEAR_DROPS_PER_EYE   = 3;

// ---------------- Ultimate (U) ----------------
// (timeline constants ULT_DURATION / ULT_T_* stay with the ult timeline comment)
const float ICE_COL[3]           = { 0.62f, 0.90f, 1.0f };   // main ult colour (trail, glow, rings)
const float ULT_DARKEN           = 0.85f;  // how much the world dims (0 = none, 1 = black)
const int   ULT_SNOW_COUNT       = 260;
const int   ULT_SLASH_COUNT      = 6;      // hanging crescent slashes
const int   ULT_CRYSTAL_COUNT    = 34;     // frozen crystals in the air
const int   ULT_FRAGMENTS_PER_SLASH = 18;
const int   ULT_AURA_PARTICLES   = 90;
const int   ULT_SPEED_LINES      = 48;
const float ULT_FROST_RADIUS     = 5.5f;   // floor snowflake circle
const float ULT_SHOCKWAVE_RADIUS = 16.0f;
const float ULT_HITSTOP_SPEED    = 0.03f;  // world speed while frozen
const float ULT_FLASH_DRAW       = 0.85f;  // screen flash on draw / on sheathe
const float ULT_FLASH_SHEATHE    = 1.0f;
const float ULT_SHAKE_DRAW       = 0.25f;  // camera shake on draw / on sheathe
const float ULT_SHAKE_SHEATHE    = 0.7f;
const float ULT_LETTERBOX        = 0.11f;  // bar height as fraction of window
const float ULT_VIGNETTE         = 0.65f;
const char* const ULT_LABEL      = "ULTIMATE";
const char* const ULT_NAME       = "SHIRAYUKI  ISSEN";
const char* const ULT_SUBTITLE   = "white snow  /  a single flash";

// ---------------- HUD / fonts ----------------
const int   HUD_FONT_SIZE        = 14;
const char* const HUD_FONT       = "Consolas";
const int   TITLE_FONT_SIZE      = 52;
const char* const TITLE_FONT     = "Georgia";
const float HUD_TITLE_COL[3]     = { 1.0f, 0.88f, 0.35f };   // first HUD line
const float HUD_TEXT_COL[3]      = { 0.9f, 0.9f, 0.95f };
const float HUD_ACTION_COL[3]    = { 0.6f, 1.0f, 0.7f };
const float HUD_FOOTER_COL[3]    = { 0.7f, 0.7f, 0.75f };
const int   HUD_LINE_HEIGHT      = 18;
//====================================================================
```

---

## Small code changes that go with it

- `rotateSelectedJoint`, `selectJoint`, the Tab and Backspace keys: `highlightTime = 2.0f` becomes `= HIGHLIGHT_DURATION` (4 places)
- `resetCamera()` and the `camZ` start value use `CAM_START_Z`
- `display()` and `userCameraWorld()` use `CAM_EYE_Y` / `CAM_TARGET_Y`, so the ult camera's return shot stays matched to the normal view
- `spawnProjectile()`: the if/else speed chain becomes `PROJ_TUNING[p.type]`
- `elementColor()`: the local colour table goes, it uses `ELEMENT_COL`, and the ult branch uses `ICE_COL`
- The old declarations scattered through the file (`zoomStep`, `minCamZ`, `SKY_HALF`, `TRAIL_LIFE`, `ICE_COL`, `JOINT_SPEED`, `SHOWCASE_STAGE_TIME`...) get deleted, since they now live in the block
- `zoomStep/minCamZ/maxCamZ/cameraKeyStep/mouseSensitivity` get renamed to the `CAM_*` / `MOUSE_SENS` style so all constants follow one naming style. (Optional: I can keep the old names if you'd rather.)

## Optional extras (not in the draft unless you say so)

- **Light presets as a table**: turn the 4 branches of `applyLightingMode()` into a
  `LightPreset LIGHT_PRESETS[LIGHT_MODE_COUNT]` array (key/fill/rim colours, ambient,
  clear colour, hemi, rim). That's about 30 more lines in the config block, but you
  could re-colour each lighting mode from the top.
- **Material table**: move the `applyMaterial()` colours (skin, armour, robe, cape...) up as a table too.
- Unrelated issues I noticed while reading (not fixed): `g_fontBig`, the sky textures
  and the floor texture are never deleted at shutdown. `ultScabbardAlpha()` has a
  hard-coded `5.0f` that should probably come from the ult timeline.
