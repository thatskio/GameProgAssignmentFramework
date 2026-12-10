#include <Windows.h>
#include <gdiplus.h>
#include <gl/GL.h>
#include <gl/GLU.h>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include "samurai_model.h"   // Must be included AFTER <Windows.h> and <gl/GL.h>

#pragma comment (lib, "OpenGL32.lib")
#pragma comment (lib, "GLU32.lib")
#pragma comment (lib, "Gdiplus.lib")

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
	"textures/fire.png",
	"textures/lighting.png",
	"textures/earth.png",
	"textures/ice.png"
};

// Skybox: 6 faces, loaded as a set. If any face is missing, a built-in gradient sky is used.
// .jpg also works (GDI+ loader) - just change the extension here.
// Humus naming: posx=right, negx=left, posy=top, negy=bottom, posz=front, negz=back.
enum SkyFace { SKY_RIGHT, SKY_LEFT, SKY_TOP, SKY_BOTTOM, SKY_FRONT, SKY_BACK, SKY_FACE_COUNT };
const char* const SKYBOX_TEXTURE_FILES[SKY_FACE_COUNT] = {
	"textures/skybox/right.png",   // +X
	"textures/skybox/left.png",    // -X
	"textures/skybox/top.png",     // +Y
	"textures/skybox/bottom.png",  // -Y
	"textures/skybox/front.png",   // -Z (what the camera faces at start)
	"textures/skybox/back.png"     // +Z
};

// Floor: one seamless tileable texture. If missing, a built-in stone checkerboard is used.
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
// (Per-mode light colours live in applyLightingMode().)

// ---------------- Wireframe / joint selection ----------------
const float WIRE_COL[3]          = { 0.2f, 0.9f, 0.4f };     // wireframe model colour
const float TRACE_BG_COL[3]      = { 1.0f, 1.0f, 1.0f };     // trace mode (F): plain white background...
const float TRACE_WIRE_COL[3]    = { 0.0f, 0.0f, 0.0f };     // ...with black polygon edges, easy to trace on paper
const float TRACE_ARM_RAISE      = 90.0f;                    // trace mode: upper arms straight out to the sides (T-pose)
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
//  END CONFIGURATION
//====================================================================

#ifndef GL_CLAMP_TO_EDGE
#define GL_CLAMP_TO_EDGE 0x812F
#endif

#ifndef GL_VERTEX_SHADER
#define GL_VERTEX_SHADER 0x8B31
#endif
#ifndef GL_FRAGMENT_SHADER
#define GL_FRAGMENT_SHADER 0x8B30
#endif
#ifndef GL_COMPILE_STATUS
#define GL_COMPILE_STATUS 0x8B81
#endif
#ifndef GL_LINK_STATUS
#define GL_LINK_STATUS 0x8B82
#endif

typedef GLuint(APIENTRY* PFNGLCREATESHADERPROC)(GLenum type);
typedef void (APIENTRY* PFNGLSHADERSOURCEPROC)(GLuint shader, GLsizei count, const char* const* string, const GLint* length);
typedef void (APIENTRY* PFNGLCOMPILESHADERPROC)(GLuint shader);
typedef void (APIENTRY* PFNGLGETSHADERIVPROC)(GLuint shader, GLenum pname, GLint* params);
typedef GLuint(APIENTRY* PFNGLCREATEPROGRAMPROC)(void);
typedef void (APIENTRY* PFNGLATTACHSHADERPROC)(GLuint program, GLuint shader);
typedef void (APIENTRY* PFNGLLINKPROGRAMPROC)(GLuint program);
typedef void (APIENTRY* PFNGLGETPROGRAMIVPROC)(GLuint program, GLenum pname, GLint* params);
typedef void (APIENTRY* PFNGLUSEPROGRAMPROC)(GLuint program);
typedef void (APIENTRY* PFNGLDELETESHADERPROC)(GLuint shader);
typedef void (APIENTRY* PFNGLDELETEPROGRAMPROC)(GLuint program);
typedef GLint(APIENTRY* PFNGLGETUNIFORMLOCATIONPROC)(GLuint program, const char* name);
typedef void (APIENTRY* PFNGLUNIFORM1IPROC)(GLint location, GLint v0);
typedef void (APIENTRY* PFNGLUNIFORM1FPROC)(GLint location, GLfloat v0);

PFNGLCREATESHADERPROC pglCreateShader = NULL;
PFNGLSHADERSOURCEPROC pglShaderSource = NULL;
PFNGLCOMPILESHADERPROC pglCompileShader = NULL;
PFNGLGETSHADERIVPROC pglGetShaderiv = NULL;
PFNGLCREATEPROGRAMPROC pglCreateProgram = NULL;
PFNGLATTACHSHADERPROC pglAttachShader = NULL;
PFNGLLINKPROGRAMPROC pglLinkProgram = NULL;
PFNGLGETPROGRAMIVPROC pglGetProgramiv = NULL;
PFNGLUSEPROGRAMPROC pglUseProgram = NULL;
PFNGLDELETESHADERPROC pglDeleteShader = NULL;
PFNGLDELETEPROGRAMPROC pglDeleteProgram = NULL;
PFNGLGETUNIFORMLOCATIONPROC pglGetUniformLocation = NULL;
PFNGLUNIFORM1IPROC pglUniform1i = NULL;
PFNGLUNIFORM1FPROC pglUniform1f = NULL;

GLuint lightingProgram = 0;
GLint locUseTex = -1;
GLint locTex = -1;
GLint locHemi = -1;
GLint locRim = -1;
bool g_shaderActive = false;

//--------------------------------------------------------------------
// Camera / input state
//--------------------------------------------------------------------
float rotX = 0.0f;
float rotY = 0.0f;
bool isWireframe = false;
float camZ = CAM_START_Z;

// Trace mode (F): T-pose, no floor/skybox/weapon/effects, black-on-white wireframe
bool g_traceMode = false;
bool g_traceSavedWireframe = false;   // wireframe state to restore when trace mode is turned off
bool g_traceHiddenLines = true;       // trace mode: hide edges on the far side / inside of the model (H toggles)

bool isOrtho = false;
int g_winW = WINDOW_W;
int g_winH = WINDOW_H;

bool isRightDragging = false;
int lastMouseX = 0;
int lastMouseY = 0;

GLfloat g_viewMatrix[16];

enum LightMode { LIGHT_ON, LIGHT_OFF, LIGHT_FULL_OFF, LIGHT_NIGHT, LIGHT_MODE_COUNT };
const char* LIGHT_MODE_NAMES[LIGHT_MODE_COUNT] = { "On", "Off", "Full Off", "Night" };
int lightMode = LIGHT_ON;
float g_hemiScale = 1.0f;
float g_rimScale = 1.0f;

const int OUTFIT_COUNT = 5;
const char* OUTFIT_NAMES[OUTFIT_COUNT] = { "Default", "Fire", "Lightning", "Earth", "Ice" };
int outfitMode = 0;
GLuint g_outfitTex[4] = { 0, 0, 0, 0 };
bool g_outfitFromFile[4] = { false, false, false, false };

GLuint g_skyTex[SKY_FACE_COUNT] = { 0, 0, 0, 0, 0, 0 };
bool g_skyFromFile = false;
GLuint g_floorTex = 0;
bool g_floorFromFile = false;
float g_floorY = -2.0f;            // recomputed from the model's lowest vertex at startup

bool showHud = true;
GLuint g_fontBase = 0;
GLuint g_fontBig = 0;    // large title font for the ultimate's name card

//--------------------------------------------------------------------
// Character state
//--------------------------------------------------------------------
bool isRunning = false;
bool hasArmor = true;
int weaponMode = 1;        // 0 = None, 1 = Sword, 2 = Ringed Staff
int handPoseMode = 0;      // 0 = Relaxed, 1 = Fist, 2 = Open palm
bool isShowcase = false;   // cycles through every joint group
float runPhase = 0.0f;
float idleTime = 0.0f;
float showcaseTime = 0.0f;

const char* WEAPON_NAMES[3] = { "None", "Katana", "Staff" };
const char* HAND_NAMES[3] = { "Relaxed", "Fist", "Open" };

HWND g_hWnd = NULL;

// Ultimate (U key) - the full system lives in the "Ultimate" sections further down
bool g_ultActive = false;
float g_ultTime = 0.0f;
float ultScabbardAlpha();
float ultEnvBrightness();
void setLight(GLenum light, const GLfloat amb[4], const GLfloat dif[4], const GLfloat spe[4]);
void applyLightingMode();
void drawText(int x, int y, const char* text);

//--------------------------------------------------------------------
// Skeleton pose
//
// Every joint in samurai_model.h can rotate on all three axes about its
// pivot. Angles are in degrees, applied as  X (pitch), then Y (yaw/twist),
// then Z (roll).  The character faces -Z, +X is the character's RIGHT.
//--------------------------------------------------------------------
struct JointRot { float rx, ry, rz; };

JointRot g_pose[J_COUNT];
JointRot g_manual[J_COUNT];
float g_rootOffset[3] = { 0.0f, 0.0f, 0.0f };

std::vector<int> g_jointChildren[J_COUNT];
std::vector<int> g_jointMeshes[J_COUNT];
GLuint g_meshLists[M_COUNT];

// side index: 0 = left, 1 = right
const int J_UPPER_ARM[2] = { J_upper_arm_L, J_upper_arm_R };
const int J_FOREARM[2]   = { J_forearm_L,   J_forearm_R };
const int J_HAND[2]      = { J_hand_L,      J_hand_R };
const int J_THUMB1[2]    = { J_thumb_1_L,   J_thumb_1_R };
const int J_THUMB2[2]    = { J_thumb_2_L,   J_thumb_2_R };
const int J_THIGH[2]     = { J_thigh_L,     J_thigh_R };
const int J_SHIN[2]      = { J_shin_L,      J_shin_R };
const int J_FOOT[2]      = { J_foot_L,      J_foot_R };
const int J_TOES[2]      = { J_toes_L,      J_toes_R };
// [side][finger: index, middle, ring, pinky][segment]
const int J_FINGER[2][4][3] = {
	{ { J_index_1_L, J_index_2_L, J_index_3_L }, { J_middle_1_L, J_middle_2_L, J_middle_3_L },
	  { J_ring_1_L,  J_ring_2_L,  J_ring_3_L  }, { J_pinky_1_L,  J_pinky_2_L,  J_pinky_3_L  } },
	{ { J_index_1_R, J_index_2_R, J_index_3_R }, { J_middle_1_R, J_middle_2_R, J_middle_3_R },
	  { J_ring_1_R,  J_ring_2_R,  J_ring_3_R  }, { J_pinky_1_R,  J_pinky_2_R,  J_pinky_3_R  } }
};

const int JOINT_ORDER[J_COUNT] = {
	J_head, J_neck, J_chest, J_spine, J_pelvis,
	J_upper_arm_R, J_forearm_R, J_hand_R,
	J_thumb_1_R, J_thumb_2_R,
	J_index_1_R, J_index_2_R, J_index_3_R, J_middle_1_R, J_middle_2_R, J_middle_3_R,
	J_ring_1_R, J_ring_2_R, J_ring_3_R, J_pinky_1_R, J_pinky_2_R, J_pinky_3_R,
	J_upper_arm_L, J_forearm_L, J_hand_L,
	J_thumb_1_L, J_thumb_2_L,
	J_index_1_L, J_index_2_L, J_index_3_L, J_middle_1_L, J_middle_2_L, J_middle_3_L,
	J_ring_1_L, J_ring_2_L, J_ring_3_L, J_pinky_1_L, J_pinky_2_L, J_pinky_3_L,
	J_thigh_R, J_shin_R, J_foot_R, J_toes_R,
	J_thigh_L, J_shin_L, J_foot_L, J_toes_L
};
const int JOINT_GROUP_START[7] = { 0, 5, 8, 22, 25, 39, 43 };
const int JOINT_GROUP_COUNT = 7;
const char* AXIS_NAMES[3] = { "Pitch (X)", "Yaw (Y)", "Roll (Z)" };

int selectedJointIdx = 0;
int selectedAxis = START_AXIS;
float highlightTime = 0.0f;

struct JointLimit { float minX, maxX, minY, maxY, minZ, maxZ; };
JointLimit g_limits[J_COUNT];

int selectedJoint()
{
	return JOINT_ORDER[selectedJointIdx];
}

float clampf(float v, float lo, float hi)
{
	return v < lo ? lo : (v > hi ? hi : v);
}

float smooth01(float x)
{
	x = clampf(x, 0.0f, 1.0f);
	return x * x * (3.0f - 2.0f * x);
}

void setLimit(int j, float minX, float maxX, float minY, float maxY, float minZ, float maxZ)
{
	JointLimit& l = g_limits[j];
	l.minX = minX; l.maxX = maxX;
	l.minY = minY; l.maxY = maxY;
	l.minZ = minZ; l.maxZ = maxZ;
}

void setLimitMirrored(int left, int right, float minX, float maxX, float minY, float maxY, float minZ, float maxZ)
{
	setLimit(right, minX, maxX, minY, maxY, minZ, maxZ);
	setLimit(left, minX, maxX, -maxY, -minY, -maxZ, -minZ);
}

void initJointLimits()
{
	setLimit(J_pelvis, -30.0f, 30.0f, -30.0f, 30.0f, -15.0f, 15.0f);
	setLimit(J_spine, -45.0f, 25.0f, -40.0f, 40.0f, -25.0f, 25.0f);
	setLimit(J_chest, -35.0f, 25.0f, -40.0f, 40.0f, -25.0f, 25.0f);
	setLimit(J_neck, -30.0f, 30.0f, -45.0f, 45.0f, -20.0f, 20.0f);
	setLimit(J_head, -40.0f, 35.0f, -70.0f, 70.0f, -30.0f, 30.0f);

	setLimitMirrored(J_upper_arm_L, J_upper_arm_R, -60.0f, 170.0f, -90.0f, 90.0f, -45.0f, 160.0f);
	setLimitMirrored(J_forearm_L, J_forearm_R, 0.0f, 150.0f, -90.0f, 90.0f, -10.0f, 10.0f);
	setLimitMirrored(J_hand_L, J_hand_R, -70.0f, 80.0f, -30.0f, 30.0f, -35.0f, 35.0f);
	setLimitMirrored(J_thumb_1_L, J_thumb_1_R, -60.0f, 40.0f, -30.0f, 30.0f, -30.0f, 40.0f);
	setLimitMirrored(J_thumb_2_L, J_thumb_2_R, -70.0f, 20.0f, -10.0f, 10.0f, -20.0f, 20.0f);
	for (int f = 0; f < 4; ++f)
	{
		setLimitMirrored(J_FINGER[0][f][0], J_FINGER[1][f][0], -20.0f, 20.0f, -10.0f, 10.0f, -100.0f, 20.0f);
		setLimitMirrored(J_FINGER[0][f][1], J_FINGER[1][f][1], -5.0f, 5.0f, -5.0f, 5.0f, -110.0f, 10.0f);
		setLimitMirrored(J_FINGER[0][f][2], J_FINGER[1][f][2], -5.0f, 5.0f, -5.0f, 5.0f, -110.0f, 10.0f);
	}
	setLimitMirrored(J_thigh_L, J_thigh_R, -45.0f, 120.0f, -45.0f, 45.0f, -20.0f, 60.0f);
	setLimitMirrored(J_shin_L, J_shin_R, -150.0f, 0.0f, -10.0f, 10.0f, -5.0f, 5.0f);
	setLimitMirrored(J_foot_L, J_foot_R, -45.0f, 50.0f, -30.0f, 30.0f, -35.0f, 25.0f);
	setLimitMirrored(J_toes_L, J_toes_R, -30.0f, 60.0f, -5.0f, 5.0f, -5.0f, 5.0f);
}

void axisLimits(int j, int axis, float& lo, float& hi)
{
	const JointLimit& l = g_limits[j];
	if (axis == 0) { lo = l.minX; hi = l.maxX; }
	else if (axis == 1) { lo = l.minY; hi = l.maxY; }
	else { lo = l.minZ; hi = l.maxZ; }
}

float& axisValue(JointRot& r, int axis)
{
	if (axis == 0) return r.rx;
	if (axis == 1) return r.ry;
	return r.rz;
}

void clampJoint(int j, JointRot& r)
{
	const JointLimit& l = g_limits[j];
	r.rx = clampf(r.rx, l.minX, l.maxX);
	r.ry = clampf(r.ry, l.minY, l.maxY);
	r.rz = clampf(r.rz, l.minZ, l.maxZ);
}

void rotateSelectedJoint(float delta)
{
	int j = selectedJoint();
	if (selectedAxis != 0) delta = -delta;
	float lo, hi;
	axisLimits(j, selectedAxis, lo, hi);
	float& v = axisValue(g_manual[j], selectedAxis);
	v = clampf(v + delta, lo, hi);
	highlightTime = HIGHLIGHT_DURATION;
}

void resetManualPose()
{
	for (int j = 0; j < J_COUNT; ++j) g_manual[j].rx = g_manual[j].ry = g_manual[j].rz = 0.0f;
}

void setJoint(int j, float rx, float ry, float rz)
{
	g_pose[j].rx = rx;
	g_pose[j].ry = ry;
	g_pose[j].rz = rz;
}

void addJoint(int j, float rx, float ry, float rz)
{
	g_pose[j].rx += rx;
	g_pose[j].ry += ry;
	g_pose[j].rz += rz;
}

// Angles are written for the RIGHT side; the left side is mirrored
// (mirroring across X flips the Y and Z rotations).
void setMirrored(const int jointBySide[2], int side, float rx, float ry, float rz)
{
	float s = (side == 1) ? 1.0f : -1.0f;
	setJoint(jointBySide[side], rx, ry * s, rz * s);
}

void setMirroredJoint(int j, int side, float rx, float ry, float rz)
{
	float s = (side == 1) ? 1.0f : -1.0f;
	setJoint(j, rx, ry * s, rz * s);
}

void addMirrored(const int jointBySide[2], int side, float rx, float ry, float rz)
{
	float s = (side == 1) ? 1.0f : -1.0f;
	addJoint(jointBySide[side], rx, ry * s, rz * s);
}

enum ActionType { ACT_NONE, ACT_NOD, ACT_SHAKE, ACT_CRY, ACT_BOW, ACT_WAVE, ACT_SLASH, ACT_SWEEP, ACT_PUNCH, ACT_CAST, ACT_COUNT };
const char* ACTION_NAMES[ACT_COUNT] = { "None", "Nod", "Head Shake", "Cry", "Bow", "Wave", "Katana Slash", "Staff Sweep", "Punch", "Staff Cast" };
const float ACTION_DURATION[ACT_COUNT] = { 0.0f, 2.0f, 2.0f, 4.5f, 2.4f, 3.0f, 0.6f, 0.75f, 0.5f, 0.9f };
int currentAction = ACT_NONE;
float actionTime = 0.0f;
bool castFired = false;

bool isAttackAction(int a)
{
	return a == ACT_SLASH || a == ACT_SWEEP || a == ACT_PUNCH || a == ACT_CAST;
}

//--------------------------------------------------------------------
// Materials
//--------------------------------------------------------------------
enum MaterialType {
	MAT_SKIN = 0,
	MAT_ARMOR_PLATE,
	MAT_ROBE,
	MAT_CAPE,
	MAT_PANTS,
	MAT_BOOTS,
	MAT_STRAW,
	MAT_WEAPON,
	MAT_WOOD,
	MAT_GOLD,
	MAT_WRAP
};

void setMaterial(const float amb[3], const float dif[3], const float spe[3], float shininess)
{
	GLfloat a[4] = { amb[0], amb[1], amb[2], 1.0f };
	GLfloat d[4] = { dif[0], dif[1], dif[2], 1.0f };
	GLfloat s[4] = { spe[0], spe[1], spe[2], 1.0f };
	GLfloat e[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
	glMaterialfv(GL_FRONT_AND_BACK, GL_AMBIENT, a);
	glMaterialfv(GL_FRONT_AND_BACK, GL_DIFFUSE, d);
	glMaterialfv(GL_FRONT_AND_BACK, GL_SPECULAR, s);
	glMaterialfv(GL_FRONT_AND_BACK, GL_EMISSION, e);
	glMaterialf(GL_FRONT_AND_BACK, GL_SHININESS, shininess);
}

void setEmission(float r, float g, float b)
{
	GLfloat e[4] = { r, g, b, 1.0f };
	glMaterialfv(GL_FRONT_AND_BACK, GL_EMISSION, e);
}

void applyMaterial(MaterialType mat)
{
	switch (mat)
	{
	case MAT_SKIN:
	{ float a[3] = { 0.32f, 0.22f, 0.17f }, d[3] = { 0.78f, 0.57f, 0.44f }, s[3] = { 0.08f, 0.06f, 0.05f }; setMaterial(a, d, s, 8.0f); break; }
	case MAT_ARMOR_PLATE:
	{ float a[3] = { 0.14f, 0.16f, 0.20f }, d[3] = { 0.34f, 0.39f, 0.46f }, s[3] = { 0.75f, 0.80f, 0.88f }; setMaterial(a, d, s, 56.0f); break; }
	case MAT_ROBE:
	{ float a[3] = { 0.10f, 0.12f, 0.18f }, d[3] = { 0.22f, 0.27f, 0.38f }, s[3] = { 0.05f, 0.05f, 0.07f }; setMaterial(a, d, s, 6.0f); break; }
	case MAT_CAPE:
	{ float a[3] = { 0.22f, 0.07f, 0.07f }, d[3] = { 0.54f, 0.16f, 0.16f }, s[3] = { 0.06f, 0.04f, 0.04f }; setMaterial(a, d, s, 6.0f); break; }
	case MAT_PANTS:
	{ float a[3] = { 0.09f, 0.10f, 0.11f }, d[3] = { 0.20f, 0.22f, 0.25f }, s[3] = { 0.05f, 0.05f, 0.06f }; setMaterial(a, d, s, 6.0f); break; }
	case MAT_BOOTS:
	{ float a[3] = { 0.12f, 0.08f, 0.05f }, d[3] = { 0.29f, 0.19f, 0.13f }, s[3] = { 0.28f, 0.22f, 0.18f }; setMaterial(a, d, s, 22.0f); break; }
	case MAT_STRAW:
	{ float a[3] = { 0.30f, 0.24f, 0.12f }, d[3] = { 0.72f, 0.59f, 0.32f }, s[3] = { 0.06f, 0.05f, 0.03f }; setMaterial(a, d, s, 6.0f); break; }
	case MAT_WEAPON:
	{ float a[3] = { 0.18f, 0.20f, 0.23f }, d[3] = { 0.55f, 0.58f, 0.64f }, s[3] = { 0.90f, 0.92f, 0.96f }; setMaterial(a, d, s, 72.0f); break; }
	case MAT_WOOD:
	{ float a[3] = { 0.12f, 0.07f, 0.04f }, d[3] = { 0.36f, 0.22f, 0.12f }, s[3] = { 0.10f, 0.08f, 0.06f }; setMaterial(a, d, s, 12.0f); break; }
	case MAT_GOLD:
	{ float a[3] = { 0.25f, 0.19f, 0.06f }, d[3] = { 0.75f, 0.58f, 0.20f }, s[3] = { 0.95f, 0.85f, 0.55f }; setMaterial(a, d, s, 48.0f); break; }
	case MAT_WRAP:
	{ float a[3] = { 0.05f, 0.05f, 0.06f }, d[3] = { 0.10f, 0.10f, 0.12f }, s[3] = { 0.10f, 0.10f, 0.12f }; setMaterial(a, d, s, 10.0f); break; }
	}
}

void setClothTexture(bool on)
{
	if (on)
	{
		glBindTexture(GL_TEXTURE_2D, g_outfitTex[outfitMode - 1]);
		glEnable(GL_TEXTURE_2D);
		glEnable(GL_TEXTURE_GEN_S);
		glEnable(GL_TEXTURE_GEN_T);
	}
	else
	{
		glDisable(GL_TEXTURE_2D);
		glDisable(GL_TEXTURE_GEN_S);
		glDisable(GL_TEXTURE_GEN_T);
	}
	if (g_shaderActive && locUseTex >= 0) pglUniform1i(locUseTex, on ? 1 : 0);
}

void applyModelMaterial(int modelMaterial)
{
	bool cloth = outfitMode > 0 &&
		(modelMaterial == MM_ROBE || modelMaterial == MM_CAPE || modelMaterial == MM_PANTS ||
		 (modelMaterial == MM_BODY && hasArmor));
	if (cloth)
	{
		float a[3] = { 0.45f, 0.45f, 0.45f }, d[3] = { 0.95f, 0.95f, 0.95f }, s[3] = { 0.08f, 0.08f, 0.08f };
		setMaterial(a, d, s, 8.0f);
		setClothTexture(true);
		return;
	}
	setClothTexture(false);

	switch (modelMaterial)
	{
	case MM_SKIN:        applyMaterial(MAT_SKIN); break;
	case MM_BODY:        applyMaterial(hasArmor ? MAT_ARMOR_PLATE : MAT_SKIN); break;
	case MM_ARMOR_PLATE: applyMaterial(MAT_ARMOR_PLATE); break;
	case MM_ROBE:        applyMaterial(MAT_ROBE); break;
	case MM_CAPE:        applyMaterial(MAT_CAPE); break;
	case MM_PANTS:       applyMaterial(MAT_PANTS); break;
	case MM_BOOTS:       applyMaterial(MAT_BOOTS); break;
	case MM_STRAW:       applyMaterial(MAT_STRAW); break;
	}
}

void uploadTexture(GLuint tex, int w, int h, const unsigned char* rgba)
{
	glBindTexture(GL_TEXTURE_2D, tex);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
	gluBuild2DMipmaps(GL_TEXTURE_2D, GL_RGBA, w, h, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
}

bool loadImageFile(const char* path, std::vector<unsigned char>& rgba, int& w, int& h)
{
	if (GetFileAttributesA(path) == INVALID_FILE_ATTRIBUTES) return false;

	wchar_t wpath[MAX_PATH];
	if (MultiByteToWideChar(CP_ACP, 0, path, -1, wpath, MAX_PATH) == 0) return false;

	Gdiplus::Bitmap bmp(wpath);
	if (bmp.GetLastStatus() != Gdiplus::Ok) return false;

	w = (int)bmp.GetWidth();
	h = (int)bmp.GetHeight();
	if (w <= 0 || h <= 0) return false;

	Gdiplus::Rect rect(0, 0, w, h);
	Gdiplus::BitmapData data;
	if (bmp.LockBits(&rect, Gdiplus::ImageLockModeRead, PixelFormat32bppARGB, &data) != Gdiplus::Ok) return false;

	rgba.resize((size_t)w * h * 4);
	for (int y = 0; y < h; ++y)
	{
		const unsigned char* row = (const unsigned char*)data.Scan0 + (ptrdiff_t)y * data.Stride;
		unsigned char* dst = &rgba[(size_t)(h - 1 - y) * w * 4];
		for (int x = 0; x < w; ++x)
		{
			dst[x * 4 + 0] = row[x * 4 + 2];
			dst[x * 4 + 1] = row[x * 4 + 1];
			dst[x * 4 + 2] = row[x * 4 + 0];
			dst[x * 4 + 3] = 255;
		}
	}
	bmp.UnlockBits(&data);
	return true;
}

bool loadTextureFromCandidates(const char* relPath, GLuint tex)
{
	char exePath[MAX_PATH];
	GetModuleFileNameA(NULL, exePath, MAX_PATH);
	char* slash = strrchr(exePath, '\\');
	if (slash) *(slash + 1) = '\0';

	const char* prefixes[4] = { "", "..\\..\\", "..\\..\\P4b\\", "..\\" };
	std::vector<unsigned char> rgba;
	int w = 0, h = 0;

	if (loadImageFile(relPath, rgba, w, h)) { uploadTexture(tex, w, h, rgba.data()); return true; }
	for (int i = 0; i < 4; ++i)
	{
		char full[MAX_PATH * 2];
		sprintf_s(full, "%s%s%s", exePath, prefixes[i], relPath);
		if (loadImageFile(full, rgba, w, h)) { uploadTexture(tex, w, h, rgba.data()); return true; }
	}
	return false;
}

void makeProceduralTexture(int element, GLuint tex)
{
	const int N = 128;
	std::vector<unsigned char> rgba(N * N * 4);
	for (int y = 0; y < N; ++y)
	{
		for (int x = 0; x < N; ++x)
		{
			float fx = (float)x, fy = (float)y;
			float r = 0, g = 0, b = 0;
			if (element == 0)
			{
				float n = 0.5f + 0.5f * sinf(fx * 0.19f + 2.0f * sinf(fy * 0.11f));
				float flame = n * (1.0f - fy / N);
				r = 0.62f + 0.38f * flame; g = 0.08f + 0.55f * flame * flame; b = 0.04f;
			}
			else if (element == 1)
			{
				float tri = fabsf(fmodf(fy / 16.0f, 2.0f) - 1.0f);
				float bolt = fabsf(fx - (32.0f + 24.0f * tri) - 64.0f * (float)(x >= 64));
				float glow = bolt < 3.0f ? 1.0f : (bolt < 7.0f ? 0.45f : 0.0f);
				r = 0.08f + 0.85f * glow; g = 0.20f + 0.75f * glow; b = 0.62f + 0.2f * glow;
			}
			else if (element == 2)
			{
				float n = sinf(fx * 0.31f) * sinf(fy * 0.27f) + 0.6f * sinf((fx + fy) * 0.11f);
				float k = 0.5f + 0.25f * n;
				r = 0.18f + 0.30f * k; g = 0.12f + 0.20f * k; b = 0.06f + 0.10f * k;
			}
			else
			{
				float line = fabsf(fmodf(fx + fy * 0.6f, 24.0f) - 12.0f) < 1.2f ? 1.0f : 0.0f;
				float frost = 0.5f + 0.5f * sinf(fx * 0.4f) * cosf(fy * 0.35f);
				r = 0.78f + 0.12f * frost - 0.25f * line; g = 0.90f + 0.06f * frost - 0.12f * line; b = 1.0f;
			}
			unsigned char* p = &rgba[(y * N + x) * 4];
			p[0] = (unsigned char)(clampf(r, 0, 1) * 255);
			p[1] = (unsigned char)(clampf(g, 0, 1) * 255);
			p[2] = (unsigned char)(clampf(b, 0, 1) * 255);
			p[3] = 255;
		}
	}
	uploadTexture(tex, N, N, rgba.data());
}

void loadOutfitTextures()
{
	glGenTextures(4, g_outfitTex);
	for (int i = 0; i < 4; ++i)
	{
		g_outfitFromFile[i] = loadTextureFromCandidates(OUTFIT_TEXTURE_FILES[i], g_outfitTex[i]);
		if (!g_outfitFromFile[i]) makeProceduralTexture(i, g_outfitTex[i]);
	}
	glBindTexture(GL_TEXTURE_2D, 0);

	GLfloat planeS[4] = { 0.45f, 0.0f, 0.45f, 0.0f };
	GLfloat planeT[4] = { 0.0f, 0.45f, 0.0f, 0.0f };
	glTexGeni(GL_S, GL_TEXTURE_GEN_MODE, GL_OBJECT_LINEAR);
	glTexGeni(GL_T, GL_TEXTURE_GEN_MODE, GL_OBJECT_LINEAR);
	glTexGenfv(GL_S, GL_OBJECT_PLANE, planeS);
	glTexGenfv(GL_T, GL_OBJECT_PLANE, planeT);
	glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
}

//--------------------------------------------------------------------
// Skybox + floor
//--------------------------------------------------------------------
void makeProceduralSkyFace(int face, GLuint tex)
{
	const int N = 64;
	const float* zenith  = SKY_FALLBACK_ZENITH;
	const float* horizon = SKY_FALLBACK_HORIZON;
	const float* ground  = SKY_FALLBACK_GROUND;
	std::vector<unsigned char> rgba(N * N * 4);
	for (int y = 0; y < N; ++y)
	{
		float t = (float)y / (float)(N - 1);   // 0 = bottom edge, 1 = top edge
		float c[3];
		for (int k = 0; k < 3; ++k)
		{
			if (face == SKY_TOP) c[k] = zenith[k];
			else if (face == SKY_BOTTOM) c[k] = ground[k];
			else if (t < 0.5f) c[k] = ground[k] + (horizon[k] - ground[k]) * smooth01(t / 0.5f);
			else c[k] = horizon[k] + (zenith[k] - horizon[k]) * smooth01((t - 0.5f) / 0.5f);
		}
		for (int x = 0; x < N; ++x)
		{
			unsigned char* p = &rgba[(y * N + x) * 4];
			p[0] = (unsigned char)(c[0] * 255); p[1] = (unsigned char)(c[1] * 255);
			p[2] = (unsigned char)(c[2] * 255); p[3] = 255;
		}
	}
	uploadTexture(tex, N, N, rgba.data());
}

void makeProceduralFloor(GLuint tex)
{
	const int N = 128;
	std::vector<unsigned char> rgba(N * N * 4);
	for (int y = 0; y < N; ++y)
	{
		for (int x = 0; x < N; ++x)
		{
			bool dark = ((x / 64) + (y / 64)) % 2 == 1;
			bool grout = (x % 64) < 2 || (y % 64) < 2;
			float n = 0.04f * sinf(x * 0.37f + 1.7f * sinf(y * 0.23f));
			float v = grout ? 0.20f : (dark ? 0.40f : 0.52f) + n;
			unsigned char* p = &rgba[(y * N + x) * 4];
			p[0] = (unsigned char)(clampf(v * 1.02f, 0, 1) * 255);
			p[1] = (unsigned char)(clampf(v, 0, 1) * 255);
			p[2] = (unsigned char)(clampf(v * 0.95f, 0, 1) * 255);
			p[3] = 255;
		}
	}
	uploadTexture(tex, N, N, rgba.data());
}

void setClampToEdge(GLuint tex)
{
	glBindTexture(GL_TEXTURE_2D, tex);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
}

void computeFloorHeight()
{
	float minY = 1e9f;
	for (int m = 0; m < M_COUNT; ++m)
	{
		const ModelMesh& mesh = g_modelMeshes[m];
		for (int i = 0; i < mesh.vertexCount; ++i)
			minY = fminf(minY, mesh.data[i * 8 + 6]);
	}
	if (minY < 1e8f) g_floorY = minY - FLOOR_SINK;
}

void loadEnvironmentTextures()
{
	glGenTextures(SKY_FACE_COUNT, g_skyTex);
	g_skyFromFile = true;
	for (int i = 0; i < SKY_FACE_COUNT && g_skyFromFile; ++i)
		g_skyFromFile = loadTextureFromCandidates(SKYBOX_TEXTURE_FILES[i], g_skyTex[i]);
	for (int i = 0; i < SKY_FACE_COUNT; ++i)
	{
		if (!g_skyFromFile) makeProceduralSkyFace(i, g_skyTex[i]);
		setClampToEdge(g_skyTex[i]);   // no visible seams at cube edges
	}

	glGenTextures(1, &g_floorTex);
	g_floorFromFile = loadTextureFromCandidates(FLOOR_TEXTURE_FILE, g_floorTex);
	if (!g_floorFromFile) makeProceduralFloor(g_floorTex);

	glBindTexture(GL_TEXTURE_2D, 0);
	computeFloorHeight();
}

void drawSkybox()
{
	if (lightMode == LIGHT_FULL_OFF) return;   // pitch black: keep the black clear colour

	float tint[3] = { 1.0f, 1.0f, 1.0f };
	if (lightMode == LIGHT_OFF) { tint[0] = tint[1] = tint[2] = SKY_TINT_OFF; }
	else if (lightMode == LIGHT_NIGHT) { tint[0] = SKY_TINT_NIGHT[0]; tint[1] = SKY_TINT_NIGHT[1]; tint[2] = SKY_TINT_NIGHT[2]; }
	float env = ultEnvBrightness();   // the ultimate darkens the world
	for (int i = 0; i < 3; ++i) tint[i] *= env;

	glPushAttrib(GL_ENABLE_BIT | GL_CURRENT_BIT | GL_DEPTH_BUFFER_BIT | GL_TEXTURE_BIT | GL_POLYGON_BIT);
	glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
	glDisable(GL_LIGHTING);
	glDisable(GL_TEXTURE_GEN_S);
	glDisable(GL_TEXTURE_GEN_T);
	glEnable(GL_TEXTURE_2D);
	glDepthMask(GL_FALSE);   // sky is always behind everything
	glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
	glColor3f(tint[0], tint[1], tint[2]);

	// Keep the camera rotation but drop the translation, so the sky never gets closer.
	GLfloat m[16];
	glGetFloatv(GL_MODELVIEW_MATRIX, m);
	m[12] = m[13] = m[14] = 0.0f;
	glPushMatrix();
	glLoadMatrixf(m);

	const float s = SKY_HALF;
	// Each face: corners in order bottom-left, bottom-right, top-right, top-left as seen from inside.
	const float faces[SKY_FACE_COUNT][4][3] = {
		{ {  s, -s, -s }, {  s, -s,  s }, {  s,  s,  s }, {  s,  s, -s } },   // right  (+X)
		{ { -s, -s,  s }, { -s, -s, -s }, { -s,  s, -s }, { -s,  s,  s } },   // left   (-X)
		{ { -s,  s, -s }, {  s,  s, -s }, {  s,  s,  s }, { -s,  s,  s } },   // top    (+Y)
		{ { -s, -s,  s }, {  s, -s,  s }, {  s, -s, -s }, { -s, -s, -s } },   // bottom (-Y)
		{ { -s, -s, -s }, {  s, -s, -s }, {  s,  s, -s }, { -s,  s, -s } },   // front  (-Z)
		{ {  s, -s,  s }, { -s, -s,  s }, { -s,  s,  s }, {  s,  s,  s } }    // back   (+Z)
	};
	const float uv[4][2] = { { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 1 } };
	for (int f = 0; f < SKY_FACE_COUNT; ++f)
	{
		glBindTexture(GL_TEXTURE_2D, g_skyTex[f]);
		glBegin(GL_QUADS);
		for (int c = 0; c < 4; ++c)
		{
			glTexCoord2f(uv[c][0], uv[c][1]);
			glVertex3f(faces[f][c][0], faces[f][c][1], faces[f][c][2]);
		}
		glEnd();
	}

	glPopMatrix();
	glBindTexture(GL_TEXTURE_2D, 0);
	glPopAttrib();
}

void drawFloor()
{
	glPushAttrib(GL_ENABLE_BIT | GL_CURRENT_BIT | GL_LIGHTING_BIT | GL_TEXTURE_BIT);
	glDisable(GL_TEXTURE_GEN_S);
	glDisable(GL_TEXTURE_GEN_T);

	if (isWireframe)
	{
		glDisable(GL_LIGHTING);
		glDisable(GL_TEXTURE_2D);
		glColor3fv(FLOOR_WIRE_COL);
	}
	else
	{
		glEnable(GL_LIGHTING);   // floor reacts to the current lighting mode
		float env = ultEnvBrightness();
		const float fa = FLOOR_AMBIENT * env, fd = FLOOR_DIFFUSE * env;
		const GLfloat amb[4] = { fa, fa, fa, 1.0f };
		const GLfloat dif[4] = { fd, fd, fd, 1.0f };
		const GLfloat spe[4] = { 0.05f, 0.05f, 0.05f, 1.0f };
		const GLfloat emi[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
		glMaterialfv(GL_FRONT_AND_BACK, GL_AMBIENT, amb);
		glMaterialfv(GL_FRONT_AND_BACK, GL_DIFFUSE, dif);
		glMaterialfv(GL_FRONT_AND_BACK, GL_SPECULAR, spe);
		glMaterialfv(GL_FRONT_AND_BACK, GL_EMISSION, emi);
		glMaterialf(GL_FRONT_AND_BACK, GL_SHININESS, 4.0f);
		glEnable(GL_TEXTURE_2D);
		glBindTexture(GL_TEXTURE_2D, g_floorTex);
		glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
	}

	const float step = (2.0f * FLOOR_HALF) / FLOOR_DIVS;
	glNormal3f(0.0f, 1.0f, 0.0f);
	for (int i = 0; i < FLOOR_DIVS; ++i)
	{
		float z0 = -FLOOR_HALF + i * step, z1 = z0 + step;
		glBegin(GL_QUAD_STRIP);
		for (int k = 0; k <= FLOOR_DIVS; ++k)
		{
			float x = -FLOOR_HALF + k * step;
			glTexCoord2f(x / FLOOR_TILE, z1 / FLOOR_TILE); glVertex3f(x, g_floorY, z1);
			glTexCoord2f(x / FLOOR_TILE, z0 / FLOOR_TILE); glVertex3f(x, g_floorY, z0);
		}
		glEnd();
	}

	glBindTexture(GL_TEXTURE_2D, 0);
	glPopAttrib();
}

//--------------------------------------------------------------------
// Model setup: display list per mesh, joint -> children / meshes tables
//--------------------------------------------------------------------
void buildModel()
{
	for (int j = 0; j < J_COUNT; ++j)
	{
		g_jointChildren[j].clear();
		g_jointMeshes[j].clear();
	}
	for (int j = 0; j < J_COUNT; ++j)
	{
		int p = g_modelJoints[j].parent;
		if (p >= 0) g_jointChildren[p].push_back(j);
	}

	GLuint base = glGenLists(M_COUNT);
	for (int m = 0; m < M_COUNT; ++m)
	{
		g_meshLists[m] = base + m;
		glNewList(g_meshLists[m], GL_COMPILE);
		drawModelMesh(g_modelMeshes[m]);
		glEndList();
		g_jointMeshes[g_modelMeshes[m].joint].push_back(m);
	}
}

//--------------------------------------------------------------------
// Cloth deformation while running (robe and cape follow the legs)
//--------------------------------------------------------------------
void emitDeformedTriangle(const float* a, const float pa[3],
	const float* b, const float pb[3],
	const float* c, const float pc[3])
{
	float e1x = pb[0] - pa[0], e1y = pb[1] - pa[1], e1z = pb[2] - pa[2];
	float e2x = pc[0] - pa[0], e2y = pc[1] - pa[1], e2z = pc[2] - pa[2];

	float nx = e1y * e2z - e1z * e2y;
	float ny = e1z * e2x - e1x * e2z;
	float nz = e1x * e2y - e1y * e2x;

	float len = sqrtf(nx * nx + ny * ny + nz * nz);
	if (len > 1e-6f) { nx /= len; ny /= len; nz /= len; }
	else { nx = a[0]; ny = a[1]; nz = a[2]; }

	glNormal3f(nx, ny, nz); glTexCoord2f(a[3], a[4]); glVertex3f(pa[0], pa[1], pa[2]);
	glNormal3f(nx, ny, nz); glTexCoord2f(b[3], b[4]); glVertex3f(pb[0], pb[1], pb[2]);
	glNormal3f(nx, ny, nz); glTexCoord2f(c[3], c[4]); glVertex3f(pc[0], pc[1], pc[2]);
}

void deformRobeVertex(const float* v, float sideSign, float phase, float outPos[3])
{
	float vx = v[5], vy = v[6], vz = v[7];
	float t = (1.11f - vy) / 4.49f;
	if (t < 0.0f) t = 0.0f;
	if (t > 1.0f) t = 1.0f;

	float bend = t * t;
	float legPhase = (sideSign > 0.0f) ? phase : (phase + PI);
	float legSin = sinf(legPhase);
	float legCos = cosf(legPhase);

	float wave = sinf(2.0f * phase - t * 2.4f);
	float sideWave = cosf(phase - t * 2.0f);

	float dx = sideSign * bend * (0.24f + 0.14f * fabsf(legSin) + 0.05f * wave);
	float dy = bend * (0.14f + 0.09f * fabsf(legSin));
	float dz = bend * (0.44f - 0.58f * legSin + 0.14f * wave + 0.06f * legCos * sideWave);

	outPos[0] = vx + dx;
	outPos[1] = vy + dy;
	outPos[2] = vz + dz;
}

void renderAnimatedRobe(float phase)
{
	const ModelMesh& m = g_modelMeshes[M_robe];
	glBegin(GL_TRIANGLES);
	for (int i = 0; i + 2 < m.vertexCount; i += 3)
	{
		const float* a = m.data + (i + 0) * 8;
		const float* b = m.data + (i + 1) * 8;
		const float* c = m.data + (i + 2) * 8;
		float cx = (a[5] + b[5] + c[5]) / 3.0f;
		float sideSign = (cx >= 0.0f) ? 1.0f : -1.0f;

		float p0[3], p1[3], p2[3];
		deformRobeVertex(a, sideSign, phase, p0);
		deformRobeVertex(b, sideSign, phase, p1);
		deformRobeVertex(c, sideSign, phase, p2);
		emitDeformedTriangle(a, p0, b, p1, c, p2);
	}
	glEnd();
}

void deformCapeVertex(const float* v, float phase, float outPos[3])
{
	float vx = v[5], vy = v[6], vz = v[7];
	float t = (1.30f - vy) / 5.28f;
	if (t < 0.0f) t = 0.0f;
	if (t > 1.0f) t = 1.0f;

	float bend = t * t;
	float lift = powf(t, 1.4f);

	float waveZ = sinf(2.0f * phase - t * 3.2f + vx * 0.65f);
	float waveY = cosf(2.0f * phase - t * 2.8f + vx * 0.45f);
	float swayX = sinf(phase - t * 2.1f);
	float flareX = (vx > 0.01f ? 1.0f : (vx < -0.01f ? -1.0f : 0.0f));

	outPos[0] = vx + bend * (0.48f * swayX + 0.16f * flareX * (0.5f + 0.5f * fabsf(sinf(phase))));
	outPos[1] = vy + bend * (1.28f + 0.24f * fabsf(sinf(phase)) + 0.18f * waveY);
	outPos[2] = vz + lift * 0.95f + bend * (2.55f + 0.42f * waveZ);
}

void renderAnimatedCape(float phase)
{
	const ModelMesh& m = g_modelMeshes[M_cape];
	glBegin(GL_TRIANGLES);
	for (int i = 0; i + 2 < m.vertexCount; i += 3)
	{
		const float* a = m.data + (i + 0) * 8;
		const float* b = m.data + (i + 1) * 8;
		const float* c = m.data + (i + 2) * 8;
		float p0[3], p1[3], p2[3];
		deformCapeVertex(a, phase, p0);
		deformCapeVertex(b, phase, p1);
		deformCapeVertex(c, phase, p2);
		emitDeformedTriangle(a, p0, b, p1, c, p2);
	}
	glEnd();
}

void eyeToWorld(const float eye[3], float out[3])
{
	const GLfloat* m = g_viewMatrix;
	float v[3] = { eye[0] - m[12], eye[1] - m[13], eye[2] - m[14] };
	for (int i = 0; i < 3; ++i)
		out[i] = m[i * 4 + 0] * v[0] + m[i * 4 + 1] * v[1] + m[i * 4 + 2] * v[2];
}

void localToWorld(float lx, float ly, float lz, float out[3])
{
	GLfloat m[16];
	glGetFloatv(GL_MODELVIEW_MATRIX, m);
	float eye[3] = {
		m[0] * lx + m[4] * ly + m[8] * lz + m[12],
		m[1] * lx + m[5] * ly + m[9] * lz + m[13],
		m[2] * lx + m[6] * ly + m[10] * lz + m[14]
	};
	eyeToWorld(eye, out);
}

float g_weaponBaseW[3] = { 0, 0, 0 };
float g_weaponTipW[3] = { 0, 0, 0 };
float g_staffOrbW[3] = { 0, 0, 0 };

//--------------------------------------------------------------------
// Weapons - built entirely from the GLU quadric primitives:
//   gluCylinder (also used for cones by giving a 0 top radius),
//   gluSphere, gluDisk and gluPartialDisk.
//
// Local weapon frame: the grip centre is at the origin and the weapon
// points along +Z (the direction gluCylinder extrudes).
//--------------------------------------------------------------------
GLUquadric* g_quadric = NULL;

// Point on the curled fingers where the handle passes through the fist (hand_R space).
const float GRIP_CENTER[3] = { 1.44f, -1.76f, 0.10f };

// Disk that faces both ways (gluDisk only faces +Z)
void drawTwoSidedDisk(double inner, double outer, int slices)
{
	gluDisk(g_quadric, inner, outer, slices, 1);
	glPushMatrix();
	glRotatef(180.0f, 0.0f, 1.0f, 0.0f);
	gluDisk(g_quadric, inner, outer, slices, 1);
	glPopMatrix();
}

// A flat washer with real thickness: two faces + an outer and inner rim
void drawThickRing(double inner, double outer, double thickness, int slices)
{
	glPushMatrix();
	glTranslatef(0.0f, 0.0f, (float)(-thickness * 0.5));
	gluCylinder(g_quadric, outer, outer, thickness, slices, 1);
	gluCylinder(g_quadric, inner, inner, thickness, slices, 1);
	glPushMatrix();
	glRotatef(180.0f, 0.0f, 1.0f, 0.0f);
	gluDisk(g_quadric, inner, outer, slices, 1);
	glPopMatrix();
	glTranslatef(0.0f, 0.0f, (float)thickness);
	gluDisk(g_quadric, inner, outer, slices, 1);
	glPopMatrix();
}

void drawSword()
{
	// --- Handle (tsuka): wrapped cylinder ---
	applyMaterial(MAT_WRAP);
	glPushMatrix();
	glTranslatef(0.0f, 0.0f, -0.70f);
	gluCylinder(g_quadric, 0.048, 0.044, 1.00, 12, 4);
	glPopMatrix();

	// Diamond wrap pattern: thin gold bands (short cylinders) along the handle
	applyMaterial(MAT_GOLD);
	for (int i = 0; i < 4; ++i)
	{
		glPushMatrix();
		glTranslatef(0.0f, 0.0f, -0.60f + i * 0.24f);
		gluCylinder(g_quadric, 0.052, 0.052, 0.025, 12, 1);
		glPopMatrix();
	}

	// --- Pommel (kashira): flattened sphere + end disk ---
	glPushMatrix();
	glTranslatef(0.0f, 0.0f, -0.72f);
	glScalef(1.0f, 1.0f, 0.6f);
	gluSphere(g_quadric, 0.065, 14, 10);
	glPopMatrix();

	// --- Guard (tsuba): thick ring with partial-disk cut-out decorations ---
	applyMaterial(MAT_WEAPON);
	glPushMatrix();
	glTranslatef(0.0f, 0.0f, 0.32f);
	drawThickRing(0.046, 0.22, 0.035, 28);

	applyMaterial(MAT_GOLD);
	for (int k = 0; k < 2; ++k)
	{
		glPushMatrix();
		glTranslatef(0.0f, 0.0f, k == 0 ? 0.019f : -0.019f);
		if (k == 1) glRotatef(180.0f, 0.0f, 1.0f, 0.0f);
		// Two crescent "sukashi" accents, opposite each other
		gluPartialDisk(g_quadric, 0.11, 0.19, 16, 1, 20.0, 140.0);
		gluPartialDisk(g_quadric, 0.11, 0.19, 16, 1, 200.0, 140.0);
		glPopMatrix();
	}
	glPopMatrix();

	// --- Collar (habaki) ---
	glPushMatrix();
	glTranslatef(0.0f, 0.0f, 0.34f);
	gluCylinder(g_quadric, 0.060, 0.052, 0.10, 12, 1);
	glPopMatrix();

	// --- Blade: 4-sided cylinder squashed into a flat diamond cross-section ---
	applyMaterial(MAT_WEAPON);
	glPushMatrix();
	glTranslatef(0.0f, 0.0f, 0.44f);
	glScalef(0.30f, 1.0f, 1.0f);
	glRotatef(45.0f, 0.0f, 0.0f, 1.0f);
	gluCylinder(g_quadric, 0.085, 0.065, 2.90, 4, 8);
	// Tip (kissaki): same cross-section closing to a point (cone)
	glTranslatef(0.0f, 0.0f, 2.90f);
	gluCylinder(g_quadric, 0.065, 0.0, 0.34, 4, 2);
	glPopMatrix();

	// Blade back plate at the collar so the blade end isn't open
	glPushMatrix();
	glTranslatef(0.0f, 0.0f, 0.44f);
	glScalef(0.30f, 1.0f, 1.0f);
	glRotatef(45.0f, 0.0f, 0.0f, 1.0f);
	glRotatef(180.0f, 0.0f, 1.0f, 0.0f);
	gluDisk(g_quadric, 0.0, 0.085, 4, 1);
	glPopMatrix();
}

// Translucent ice scabbard (saya) wrapped around the blade, used by the ultimate.
// Drawn in the sword's local frame, so it always sits exactly over the blade.
void drawIceScabbard(float alpha)
{
	if (alpha <= 0.01f) return;
	if (g_shaderActive) pglUseProgram(0);
	glPushAttrib(GL_ENABLE_BIT | GL_CURRENT_BIT | GL_LIGHTING_BIT | GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
	glEnable(GL_LIGHTING);
	glDisable(GL_TEXTURE_2D);
	glDisable(GL_TEXTURE_GEN_S);
	glDisable(GL_TEXTURE_GEN_T);
	glEnable(GL_BLEND);
	glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

	GLfloat amb[4] = { 0.25f, 0.40f, 0.55f, alpha };
	GLfloat dif[4] = { 0.55f, 0.82f, 1.00f, 0.55f * alpha };
	GLfloat spe[4] = { 1.0f, 1.0f, 1.0f, alpha };
	GLfloat emi[4] = { 0.10f * alpha, 0.22f * alpha, 0.32f * alpha, 1.0f };
	glMaterialfv(GL_FRONT_AND_BACK, GL_AMBIENT, amb);
	glMaterialfv(GL_FRONT_AND_BACK, GL_DIFFUSE, dif);
	glMaterialfv(GL_FRONT_AND_BACK, GL_SPECULAR, spe);
	glMaterialfv(GL_FRONT_AND_BACK, GL_EMISSION, emi);
	glMaterialf(GL_FRONT_AND_BACK, GL_SHININESS, 100.0f);

	// Mouth collar (koiguchi) just past the guard
	glPushMatrix();
	glTranslatef(0.0f, 0.0f, 0.40f);
	drawThickRing(0.05, 0.13, 0.08, 6);
	glPopMatrix();

	// Body: hexagonal, flattened like the blade, closing to a crystal point
	glPushMatrix();
	glTranslatef(0.0f, 0.0f, 0.42f);
	glScalef(0.45f, 1.0f, 1.0f);
	gluCylinder(g_quadric, 0.13, 0.11, 3.30, 6, 6);
	glTranslatef(0.0f, 0.0f, 3.30f);
	gluCylinder(g_quadric, 0.11, 0.0, 0.40, 6, 1);
	glPopMatrix();

	glPopAttrib();
	if (g_shaderActive) pglUseProgram(lightingProgram);
}

const float STAFF_SHAFT_TOP = 2.50f;
const float STAFF_LOOP_RADIUS = 0.42f;

void drawStaff(float ringSwing)
{
	const float shaftBottom = -2.30f;
	const float shaftTop = STAFF_SHAFT_TOP;
	const float loopRadius = STAFF_LOOP_RADIUS;
	const float loopCenter = shaftTop + loopRadius + 0.02f;

	// --- Shaft ---
	applyMaterial(MAT_WOOD);
	glPushMatrix();
	glTranslatef(0.0f, 0.0f, shaftBottom);
	gluCylinder(g_quadric, 0.050, 0.050, shaftTop - shaftBottom, 12, 8);
	glPopMatrix();

	// --- Butt: metal ferrule cone + ball end ---
	applyMaterial(MAT_GOLD);
	glPushMatrix();
	glTranslatef(0.0f, 0.0f, shaftBottom - 0.20f);
	gluCylinder(g_quadric, 0.020, 0.058, 0.20, 12, 1);
	glPopMatrix();
	glPushMatrix();
	glTranslatef(0.0f, 0.0f, shaftBottom - 0.22f);
	gluSphere(g_quadric, 0.035, 10, 8);
	glPopMatrix();

	// --- Collar bands ---
	const float bands[3] = { -0.45f, 0.45f, shaftTop - 0.15f };
	for (int i = 0; i < 3; ++i)
	{
		glPushMatrix();
		glTranslatef(0.0f, 0.0f, bands[i]);
		gluCylinder(g_quadric, 0.064, 0.064, 0.08, 12, 1);
		glTranslatef(0.0f, 0.0f, 0.08f);
		drawTwoSidedDisk(0.050, 0.064, 12);
		glPopMatrix();
	}

	// --- Head loop: a thick ring standing in the YZ plane above the shaft ---
	glPushMatrix();
	glTranslatef(0.0f, 0.0f, loopCenter);
	glRotatef(90.0f, 0.0f, 1.0f, 0.0f);  // ring axis -> X, so the loop stands vertically
	drawThickRing(loopRadius - 0.045f, loopRadius, 0.05, 32);

	// Inner ornament: a half-moon (partial disk) in the lower half of the loop.
	// In this rotated frame local +X points back down the shaft, and GLU measures
	// partial-disk angles clockwise from +Y, so 0..180 is the half toward the shaft.
	gluPartialDisk(g_quadric, 0.0, 0.22, 20, 1, 0.0, 180.0);
	glPopMatrix();

	// Jewel and spike on top of the loop
	glPushMatrix();
	glTranslatef(0.0f, 0.0f, loopCenter + loopRadius);
	gluSphere(g_quadric, 0.075, 14, 10);
	glTranslatef(0.0f, 0.0f, 0.05f);
	gluCylinder(g_quadric, 0.045, 0.0, 0.30, 12, 2);
	glPopMatrix();

	// --- Jingle rings: six small rings hanging on the loop, three each side ---
	applyMaterial(MAT_WEAPON);
	for (int side = -1; side <= 1; side += 2)
	{
		for (int i = 0; i < 3; ++i)
		{
			float ang = (40.0f + i * 45.0f) * PI / 180.0f;   // position around the loop
			float hy = side * sinf(ang) * loopRadius;
			float hz = loopCenter + cosf(ang) * loopRadius;

			glPushMatrix();
			glTranslatef(0.0f, hy, hz);
			glRotatef(ringSwing * (1.0f + 0.3f * i) * side, 1.0f, 0.0f, 0.0f);
			glTranslatef(0.0f, side * 0.02f, -0.11f);         // hang below the loop
			glRotatef(90.0f, 1.0f, 0.0f, 0.0f);               // ring plane crosses the loop (threaded on it)
			drawThickRing(0.075, 0.105, 0.02, 18);
			glPopMatrix();
		}
	}
}

void drawWeaponInHand()
{
	if (weaponMode == 0 || !g_quadric || currentAction == ACT_CRY) return;

	setClothTexture(false);
	glPushMatrix();
	glTranslatef(GRIP_CENTER[0], GRIP_CENTER[1], GRIP_CENTER[2]);
	glRotatef(180.0f, 0.0f, 1.0f, 0.0f);   // weapon +Z -> character forward (-Z)
	glRotatef(-12.0f, 1.0f, 0.0f, 0.0f);   // tilt the tip up a little

	if (weaponMode == 1)
	{
		localToWorld(0.0f, 0.0f, 0.44f, g_weaponBaseW);
		localToWorld(0.0f, 0.0f, 3.68f, g_weaponTipW);
		drawSword();
		if (g_ultActive) drawIceScabbard(ultScabbardAlpha());
	}
	else
	{
		float orbZ = STAFF_SHAFT_TOP + 2.0f * STAFF_LOOP_RADIUS + 0.02f;
		localToWorld(0.0f, 0.0f, STAFF_SHAFT_TOP - 0.6f, g_weaponBaseW);
		localToWorld(0.0f, 0.0f, orbZ, g_weaponTipW);
		localToWorld(0.0f, 0.0f, orbZ + 0.15f, g_staffOrbW);
		float swing = isRunning ? 25.0f * sinf(2.0f * runPhase) : 6.0f * sinf(idleTime * 2.0f);
		if (currentAction == ACT_SWEEP || currentAction == ACT_CAST) swing += 30.0f * sinf(actionTime * 20.0f);
		drawStaff(swing);
	}
	glPopMatrix();
}

//--------------------------------------------------------------------
// Hand poses
//--------------------------------------------------------------------
struct HandShape {
	float curl1, curl2, curl3;   // finger joint bend (degrees), knuckle -> tip
	float thumb;                 // 0 = rest, 1 = wrapped over fingers, < 0 = spread out
	float spread;                // fan fingers apart (degrees)
};

const HandShape HAND_RELAXED = { 15.0f, 20.0f, 10.0f, 0.25f, 3.0f };
const HandShape HAND_FIST    = { 75.0f, 90.0f, 60.0f, 1.00f, 0.0f };
const HandShape HAND_OPEN    = { -12.0f, -6.0f, -4.0f, -0.6f, 14.0f };
const HandShape HAND_GRIP    = { 40.0f, 75.0f, 45.0f, 0.80f, 0.0f };

HandShape g_handCurrent[2] = { HAND_RELAXED, HAND_RELAXED };

HandShape lerpHand(const HandShape& a, const HandShape& b, float t)
{
	HandShape r;
	r.curl1 = a.curl1 + (b.curl1 - a.curl1) * t;
	r.curl2 = a.curl2 + (b.curl2 - a.curl2) * t;
	r.curl3 = a.curl3 + (b.curl3 - a.curl3) * t;
	r.thumb = a.thumb + (b.thumb - a.thumb) * t;
	r.spread = a.spread + (b.spread - a.spread) * t;
	return r;
}

void applyHand(int side, const HandShape& h)
{
	// Fingers curl about Z (toward the palm); spread about X.
	const float spreadScale[4] = { 1.0f, 0.33f, -0.33f, -1.0f };
	const float curlScale[4] = { 0.95f, 1.0f, 1.0f, 1.05f };
	for (int f = 0; f < 4; ++f)
	{
		float c = curlScale[f];
		setMirroredJoint(J_FINGER[side][f][0], side, h.spread * spreadScale[f], 0.0f, -h.curl1 * c);
		setMirroredJoint(J_FINGER[side][f][1], side, 0.0f, 0.0f, -h.curl2 * c);
		setMirroredJoint(J_FINGER[side][f][2], side, 0.0f, 0.0f, -h.curl3 * c);
	}
	setMirrored(J_THUMB1, side, -35.0f * h.thumb, 0.0f, 15.0f * h.thumb);
	setMirrored(J_THUMB2, side, -30.0f * (h.thumb > 0.0f ? h.thumb : 0.3f * h.thumb), 0.0f, 0.0f);
}

HandShape handPoseTarget()
{
	if (handPoseMode == 1) return HAND_FIST;
	if (handPoseMode == 2) return HAND_OPEN;
	return HAND_RELAXED;
}

//--------------------------------------------------------------------
// Animation
//--------------------------------------------------------------------
void poseRunning(HandShape target[2])
{
	float pR = runPhase;
	float pL = runPhase + PI;
	float sinR = sinf(pR), cosR = cosf(pR);
	float sinL = sinf(pL), cosL = cosf(pL);

	g_rootOffset[0] = 0.07f * cosR;
	g_rootOffset[1] = 0.24f * fabsf(sinf(runPhase)) - 0.08f;
	setJoint(J_pelvis, 0.0f, 8.0f * sinR, 0.0f);

	// Lean forward (negative X tilts the upper body toward -Z) and counter-twist
	float lean = -(11.0f + 3.0f * cosf(2.0f * runPhase));
	setJoint(J_spine, lean * 0.45f, -8.0f * sinR, 0.0f);
	setJoint(J_chest, lean * 0.55f, -8.0f * sinR, 0.0f);
	setJoint(J_neck, 4.5f, 4.0f * sinR, 0.0f);
	setJoint(J_head, 4.5f + 2.5f * cosf(2.0f * runPhase), 4.0f * sinR, 0.0f);

	float sinS[2] = { sinL, sinR }, cosS[2] = { cosL, cosR };
	for (int side = 0; side < 2; ++side)
	{
		float s = sinS[side], c = cosS[side];
		float swingLift = fmaxf(0.0f, -c);
		float stanceFlex = fmaxf(0.0f, s) * 0.28f;

		setJoint(J_THIGH[side], 42.0f * s + 6.0f, 0.0f, 2.5f * cosR);
		setJoint(J_SHIN[side], -(6.0f + 68.0f * swingLift + 24.0f * stanceFlex), 0.0f, 0.0f);
		setJoint(J_FOOT[side], -14.0f * s + 18.0f * swingLift, 0.0f, 0.0f);
		setJoint(J_TOES[side], 25.0f * fmaxf(0.0f, -s), 0.0f, 0.0f);   // toes bend on push-off

		// Arms swing opposite to the legs
		float armS = sinS[1 - side], armC = cosS[1 - side];
		float armSwing = 40.0f;
		if (side == 1 && weaponMode != 0) armSwing = 22.0f;   // carrying a weapon
		setMirrored(J_UPPER_ARM, side, armSwing * armS, 0.0f, 5.0f);
		setMirrored(J_FOREARM, side, 42.0f + 32.0f * fmaxf(0.0f, armS), 0.0f, 0.0f);
		setMirrored(J_HAND, side, 10.0f * armC, 0.0f, 0.0f);

		target[side] = (handPoseMode == 0) ? HAND_FIST : handPoseTarget();   // runners clench a bit
	}
}

void poseIdle(HandShape target[2])
{
	float breathe = sinf(idleTime * BREATHE_SPEED);
	g_rootOffset[1] = -0.01f + 0.01f * breathe;
	setJoint(J_chest, -0.8f * breathe, 0.0f, 0.0f);
	setJoint(J_head, 0.6f * breathe, 0.0f, 0.0f);
	for (int side = 0; side < 2; ++side)
	{
		setMirrored(J_UPPER_ARM, side, 2.0f, 0.0f, 3.0f + 1.0f * breathe);
		setMirrored(J_FOREARM, side, 8.0f, 0.0f, 0.0f);
		target[side] = handPoseTarget();
	}
}

// Five stages, each moving one group of joints out and back.
const int SHOWCASE_STAGES = 5;
const char* SHOWCASE_NAMES[SHOWCASE_STAGES] = {
	"Neck/Head/Spine", "Shoulders/Elbows/Wrists", "Fingers/Thumbs", "Hips/Ankles/Toes", "Squat (hips+knees+ankles)"
};

int showcaseStage()
{
	return (int)(showcaseTime / SHOWCASE_STAGE_TIME) % SHOWCASE_STAGES;
}

void poseShowcase(HandShape target[2])
{
	int stage = showcaseStage();
	float u = fmodf(showcaseTime, SHOWCASE_STAGE_TIME) / SHOWCASE_STAGE_TIME;
	float a = 0.5f - 0.5f * cosf(2.0f * PI * u);   // 0 -> 1 -> 0
	float w = sinf(2.0f * PI * u);                 // -1 .. 1 sweep

	for (int side = 0; side < 2; ++side) target[side] = HAND_RELAXED;

	switch (stage)
	{
	case 0: // neck, head and both spine joints
		setJoint(J_spine, -8.0f * a, 18.0f * w, 0.0f);
		setJoint(J_chest, -6.0f * a, 14.0f * w, 6.0f * w);
		setJoint(J_neck, 0.0f, 35.0f * w, 0.0f);
		setJoint(J_head, 22.0f * sinf(4.0f * PI * u), 10.0f * w, 12.0f * sinf(4.0f * PI * u));
		break;

	case 1: // shoulders raise sideways, elbows bend, forearms twist, wrists flex
		for (int side = 0; side < 2; ++side)
		{
			setMirrored(J_UPPER_ARM, side, 25.0f * a, 0.0f, 80.0f * a);
			setMirrored(J_FOREARM, side, 100.0f * a, 50.0f * w, 0.0f);
			setMirrored(J_HAND, side, 40.0f * w, 0.0f, 20.0f * a);
		}
		break;

	case 2: // open palm <-> full fist, wrists bend side to side
		for (int side = 0; side < 2; ++side)
		{
			setMirrored(J_UPPER_ARM, side, 55.0f, 0.0f, 10.0f);
			setMirrored(J_FOREARM, side, 50.0f, 0.0f, 0.0f);
			setMirrored(J_HAND, side, 0.0f, 0.0f, 25.0f * w);
			target[side] = lerpHand(HAND_OPEN, HAND_FIST, a);
		}
		break;

	case 3: // legs open (hip abduction), ankles roll and turn, toes lift
		for (int side = 0; side < 2; ++side)
		{
			setMirrored(J_THIGH, side, 0.0f, 15.0f * w, 32.0f * a);
			setMirrored(J_FOOT, side, 15.0f * w, 20.0f * w, -32.0f * a);
			setMirrored(J_TOES, side, 35.0f * a, 0.0f, 0.0f);
		}
		break;

	case 4: // deep squat: the pelvis drops so the feet stay planted
	{
		float hip = 85.0f * a;
		float knee = -125.0f * a;
		float ankle = -(hip + knee);   // keep the foot flat
		const float thighLen = THIGH_LEN;
		const float shinLen = SHIN_LEN;
		float hipRad = hip * PI / 180.0f;
		float shinRad = (hip + knee) * PI / 180.0f;
		float drop = (thighLen + shinLen) - (thighLen * cosf(hipRad) + shinLen * cosf(shinRad));
		g_rootOffset[1] = -drop;
		// The bent legs push the ankles forward (-Z); shift the body back so they stay put
		g_rootOffset[2] = thighLen * sinf(hipRad) + shinLen * sinf(shinRad);
		setJoint(J_spine, -18.0f * a, 0.0f, 0.0f);
		setJoint(J_chest, -10.0f * a, 0.0f, 0.0f);
		setJoint(J_head, 20.0f * a, 0.0f, 0.0f);
		for (int side = 0; side < 2; ++side)
		{
			setMirrored(J_THIGH, side, hip, 0.0f, 8.0f * a);
			setMirrored(J_SHIN, side, knee, 0.0f, 0.0f);
			setMirrored(J_FOOT, side, ankle, 0.0f, -8.0f * a);
			setMirrored(J_UPPER_ARM, side, 70.0f * a, 0.0f, 5.0f);
			setMirrored(J_FOREARM, side, 20.0f * a, 0.0f, 0.0f);
		}
		break;
	}
	}
}

struct AttackKey { float t; float v[7]; };

const AttackKey KEYS_SLASH[4] = {
	{ 0.00f, {   0.0f, 0.0f,   0.0f,  0.0f,   0.0f,   0.0f,   0.0f } },
	{ 0.35f, { 150.0f, 0.0f,  35.0f, 70.0f,  10.0f,  20.0f,   4.0f } },
	{ 0.60f, {  15.0f, 0.0f, -15.0f, 15.0f, -40.0f, -28.0f, -10.0f } },
	{ 1.00f, {   0.0f, 0.0f,   0.0f,  0.0f,   0.0f,   0.0f,   0.0f } }
};
const AttackKey KEYS_SWEEP[4] = {
	{ 0.00f, {  0.0f,   0.0f,  0.0f,  0.0f,  0.0f,   0.0f,  0.0f } },
	{ 0.35f, { 70.0f, -30.0f, 75.0f, 35.0f,  0.0f,  38.0f,  0.0f } },
	{ 0.65f, { 80.0f,  30.0f, 40.0f, 10.0f, 10.0f, -38.0f, -6.0f } },
	{ 1.00f, {  0.0f,   0.0f,  0.0f,  0.0f,  0.0f,   0.0f,  0.0f } }
};
const AttackKey KEYS_PUNCH[4] = {
	{ 0.00f, {  0.0f, 0.0f,  0.0f,   0.0f, 0.0f,   0.0f,  0.0f } },
	{ 0.35f, { 40.0f, 0.0f, 10.0f, 110.0f, 0.0f,  25.0f,  0.0f } },
	{ 0.55f, { 85.0f, 0.0f,  5.0f,   5.0f, 0.0f, -25.0f, -6.0f } },
	{ 1.00f, {  0.0f, 0.0f,  0.0f,   0.0f, 0.0f,   0.0f,  0.0f } }
};
const AttackKey KEYS_CAST[5] = {
	{ 0.00f, {   0.0f, 0.0f,  0.0f,  0.0f,   0.0f,  0.0f,  0.0f } },
	{ 0.30f, { 140.0f, 0.0f, 20.0f, 60.0f, -10.0f, 10.0f,  6.0f } },
	{ 0.50f, {  85.0f, 0.0f,  8.0f,  5.0f, -70.0f, -5.0f, -8.0f } },
	{ 0.75f, {  85.0f, 0.0f,  8.0f,  5.0f, -70.0f, -5.0f, -8.0f } },
	{ 1.00f, {   0.0f, 0.0f,  0.0f,  0.0f,   0.0f,  0.0f,  0.0f } }
};

void sampleKeys(const AttackKey* keys, int n, float u, float out[7])
{
	for (int k = 0; k < 7; ++k) out[k] = keys[n - 1].v[k];
	for (int i = 0; i + 1 < n; ++i)
	{
		if (u <= keys[i + 1].t)
		{
			float s = smooth01((u - keys[i].t) / (keys[i + 1].t - keys[i].t));
			for (int k = 0; k < 7; ++k) out[k] = keys[i].v[k] + (keys[i + 1].v[k] - keys[i].v[k]) * s;
			return;
		}
	}
}

float actionEnvelope(float fadeIn, float fadeOut)
{
	float d = ACTION_DURATION[currentAction];
	return fminf(smooth01(actionTime / fadeIn), smooth01((d - actionTime) / fadeOut));
}

void applyAttackKeys(const AttackKey* keys, int n, float u)
{
	float v[7];
	sampleKeys(keys, n, u, v);
	addMirrored(J_UPPER_ARM, 1, v[0], v[1], v[2]);
	addMirrored(J_FOREARM, 1, v[3], 0.0f, 0.0f);
	addMirrored(J_HAND, 1, v[4], 0.0f, 0.0f);
	addJoint(J_chest, 0.0f, v[5], 0.0f);
	addJoint(J_spine, v[6], 0.0f, 0.0f);
}

void applyAction(HandShape target[2])
{
	if (currentAction == ACT_NONE) return;

	float t = actionTime;
	float u = t / ACTION_DURATION[currentAction];

	switch (currentAction)
	{
	case ACT_NOD:
	{
		float e = actionEnvelope(0.25f, 0.35f);
		float n = 0.5f - 0.5f * cosf(2.0f * PI * 3.0f * u);
		addJoint(J_head, -24.0f * e * n, 0.0f, 0.0f);
		addJoint(J_neck, -8.0f * e * n, 0.0f, 0.0f);
		break;
	}
	case ACT_SHAKE:
	{
		float e = actionEnvelope(0.25f, 0.35f);
		float s = sinf(2.0f * PI * 3.0f * u);
		addJoint(J_head, -4.0f * e, 42.0f * e * s, 0.0f);
		addJoint(J_neck, 0.0f, 12.0f * e * s, 0.0f);
		break;
	}
	case ACT_CRY:
	{
		float e = actionEnvelope(0.6f, 0.7f);
		float sob = 0.5f + 0.5f * sinf(t * 14.0f);
		addJoint(J_head, -16.0f * e - 3.0f * e * sob, 5.0f * e * sinf(t * 2.5f), 0.0f);
		addJoint(J_neck, -8.0f * e, 0.0f, 0.0f);
		addJoint(J_chest, -10.0f * e - 4.0f * e * sob, 0.0f, 0.0f);
		addJoint(J_spine, -6.0f * e, 0.0f, 0.0f);
		for (int side = 0; side < 2; ++side)
		{
			addMirrored(J_UPPER_ARM, side, 65.0f * e, 35.0f * e, -35.0f * e + 4.0f * e * sob);
			addMirrored(J_FOREARM, side, 115.0f * e, 0.0f, 0.0f);
			addMirrored(J_HAND, side, -20.0f * e, 0.0f, 0.0f);
			target[side] = lerpHand(target[side], HAND_RELAXED, e);
		}
		break;
	}
	case ACT_BOW:
	{
		float e = actionEnvelope(0.6f, 0.7f);
		addJoint(J_spine, -32.0f * e, 0.0f, 0.0f);
		addJoint(J_chest, -14.0f * e, 0.0f, 0.0f);
		addJoint(J_neck, -6.0f * e, 0.0f, 0.0f);
		addJoint(J_head, -12.0f * e, 0.0f, 0.0f);
		for (int side = 0; side < 2; ++side)
			addMirrored(J_UPPER_ARM, side, 6.0f * e, 0.0f, -4.0f * e);
		break;
	}
	case ACT_WAVE:
	{
		float e = actionEnvelope(0.45f, 0.5f);
		float w = sinf(t * 9.0f);
		addMirrored(J_UPPER_ARM, 0, 10.0f * e, 0.0f, 140.0f * e + 12.0f * e * w);
		addMirrored(J_FOREARM, 0, 30.0f * e, 0.0f, 0.0f);
		addMirrored(J_HAND, 0, 0.0f, 0.0f, 20.0f * e * w);
		addJoint(J_head, 0.0f, -10.0f * e, 0.0f);
		target[0] = lerpHand(target[0], HAND_OPEN, e);
		break;
	}
	case ACT_SLASH:
		applyAttackKeys(KEYS_SLASH, 4, u);
		break;
	case ACT_SWEEP:
		applyAttackKeys(KEYS_SWEEP, 4, u);
		break;
	case ACT_PUNCH:
		applyAttackKeys(KEYS_PUNCH, 4, u);
		target[1] = HAND_FIST;
		break;
	case ACT_CAST:
	{
		applyAttackKeys(KEYS_CAST, 5, u);
		float e = actionEnvelope(0.2f, 0.3f);
		addMirrored(J_UPPER_ARM, 0, 70.0f * e, 0.0f, 10.0f * e);
		addMirrored(J_FOREARM, 0, 50.0f * e, 0.0f, 0.0f);
		target[0] = lerpHand(target[0], HAND_OPEN, e);
		break;
	}
	}
}

//--------------------------------------------------------------------
// Ultimate: "Shirayuki Issen" (white snow, single flash) - pose timeline
//
//   0.00  letterbox, world goes dark, crouch into an iaido stance while
//         an ice scabbard forms around the blade
//   0.95  close-up on the face + name card
//   1.85  dash-draw: the scabbard shatters, the blade cuts across
//   1.98  hit-stop: time nearly stops, colours invert, slashes hang in
//         the air and ice crystals freeze in place
//   2.80  time resumes, slow follow-through, the blade returns to the hip
//   4.05  sheathe "click": every slash and crystal shatters at once
//   4.75  camera eases back, letterbox opens
//--------------------------------------------------------------------
const float ULT_DURATION   = 5.6f;
const float ULT_T_SCABBARD = 0.25f;
const float ULT_T_DRAW     = 1.85f;
const float ULT_T_FREEZE   = 1.98f;
const float ULT_T_UNFREEZE = 2.80f;
const float ULT_T_SHEATHE  = 4.05f;
const float ULT_T_CAM_BACK = 4.75f;

enum UltChannel {
	UC_RARM_X, UC_RARM_Y, UC_RARM_Z, UC_RFORE_X, UC_RFORE_Y, UC_RHAND_X, UC_RHAND_Z,
	UC_LARM_X, UC_LARM_Z, UC_LFORE_X,
	UC_SPINE_X, UC_CHEST_Y, UC_PELVIS_Y,
	UC_CROUCH, UC_DASH, UC_HEAD_X,
	UC_COUNT
};
struct UltKey { float t; float v[UC_COUNT]; };

const UltKey ULT_KEYS[] = {
	//         rArmX rArmY  rArmZ rForeX rForeY rHandX rHandZ | lArmX lArmZ lForeX | spineX chestY pelvisY | crouch  dash   headX
	{ 0.00f, {  0.0f, 0.0f,   0.0f,  0.0f,   0.0f,   0.0f, 0.0f,   0.0f,  0.0f,  0.0f,    0.0f,   0.0f,   0.0f,  0.00f,  0.0f,   0.0f } },
	{ 0.45f, { -34.6f, 80.5f, 45.5f, 61.8f, 84.0f, -66.8f, -12.7f, -22.9f, -45.0f, 76.0f,  -14.0f,  20.0f,   8.0f,  0.75f,  0.0f, -14.0f } },
	{ 1.25f, { -34.6f, 80.5f, 45.5f, 61.8f, 84.0f, -66.8f, -12.7f, -22.9f, -45.0f, 76.0f,  -14.0f,  20.0f,   8.0f,  0.80f,  0.0f, -14.0f } },
	{ 1.45f, { -34.6f, 80.5f, 45.5f, 61.8f, 84.0f, -66.8f, -12.7f, -22.9f, -45.0f, 76.0f,  -14.0f,  20.0f,   8.0f,  0.85f,  0.0f,   4.0f } },
	{ 1.80f, { -34.6f, 80.5f, 45.5f, 61.8f, 84.0f, -66.8f, -12.7f, -22.9f, -45.0f, 76.0f,  -16.0f,  22.0f,   8.0f,  0.95f,  0.0f,   4.0f } },
	{ 1.98f, { 90.0f, 0.0f,  -5.0f,  0.0f, -90.0f,   0.0f, 0.0f, -40.0f, 25.0f, 15.0f,  -22.0f, -10.0f,  -5.0f,  0.65f, -2.6f,   0.0f } },
	{ 2.80f, { 90.0f, 0.0f,  -5.0f,  0.0f, -90.0f,   0.0f, 0.0f, -40.0f, 25.0f, 15.0f,  -22.0f, -10.0f,  -5.0f,  0.65f, -2.6f,   0.0f } },
	{ 3.50f, { 55.0f, 0.0f,   0.0f, 20.0f, -90.0f,   0.0f, 0.0f,  10.0f, 10.0f, 30.0f,   -8.0f, -10.0f,  -4.0f,  0.40f, -2.6f,   0.0f } },
	{ 3.95f, { -34.6f, 80.5f, 45.5f, 61.8f, 84.0f, -66.8f, -12.7f, -22.9f, -45.0f, 76.0f,  -14.0f,  20.0f,   8.0f,  0.50f, -2.6f, -10.0f } },
	{ 4.40f, { -34.6f, 80.5f, 45.5f, 61.8f, 84.0f, -66.8f, -12.7f, -22.9f, -45.0f, 76.0f,  -14.0f,  20.0f,   8.0f,  0.50f, -2.6f,  -6.0f } },
	{ 5.60f, {  0.0f, 0.0f,   0.0f,  0.0f,   0.0f,   0.0f, 0.0f,   0.0f,  0.0f,  0.0f,    0.0f,   0.0f,   0.0f,  0.00f,  0.0f,   0.0f } }
};
const int ULT_KEY_COUNT = sizeof(ULT_KEYS) / sizeof(ULT_KEYS[0]);

void sampleUltKeys(float t, float out[UC_COUNT])
{
	for (int k = 0; k < UC_COUNT; ++k) out[k] = ULT_KEYS[ULT_KEY_COUNT - 1].v[k];
	for (int i = 0; i + 1 < ULT_KEY_COUNT; ++i)
	{
		if (t <= ULT_KEYS[i + 1].t)
		{
			float s = smooth01((t - ULT_KEYS[i].t) / (ULT_KEYS[i + 1].t - ULT_KEYS[i].t));
			for (int k = 0; k < UC_COUNT; ++k) out[k] = ULT_KEYS[i].v[k] + (ULT_KEYS[i + 1].v[k] - ULT_KEYS[i].v[k]) * s;
			return;
		}
	}
}

void applyUltPose(HandShape target[2])
{
	float v[UC_COUNT];
	sampleUltKeys(g_ultTime, v);

	// Crouch: same leg chain maths as the showcase squat, so the feet stay planted
	float c = v[UC_CROUCH];
	float hip = 55.0f * c, knee = -95.0f * c, ankle = -(hip + knee);
	const float thighLen = THIGH_LEN, shinLen = SHIN_LEN;
	float hipRad = hip * PI / 180.0f, shinRad = (hip + knee) * PI / 180.0f;
	float drop = (thighLen + shinLen) - (thighLen * cosf(hipRad) + shinLen * cosf(shinRad));
	g_rootOffset[1] += -drop;
	g_rootOffset[2] = thighLen * sinf(hipRad) + shinLen * sinf(shinRad) + v[UC_DASH];
	for (int side = 0; side < 2; ++side)
	{
		setMirrored(J_THIGH, side, hip, 0.0f, 12.0f * c);
		setMirrored(J_SHIN, side, knee, 0.0f, 0.0f);
		setMirrored(J_FOOT, side, ankle, 0.0f, -12.0f * c);
	}

	addJoint(J_pelvis, 0.0f, v[UC_PELVIS_Y], 0.0f);
	addJoint(J_spine, v[UC_SPINE_X], 0.0f, 0.0f);
	addJoint(J_chest, 0.0f, v[UC_CHEST_Y], 0.0f);
	addJoint(J_head, v[UC_HEAD_X], 0.0f, 0.0f);

	setMirrored(J_UPPER_ARM, 1, v[UC_RARM_X], v[UC_RARM_Y], v[UC_RARM_Z]);
	setMirrored(J_FOREARM, 1, v[UC_RFORE_X], v[UC_RFORE_Y], 0.0f);
	setMirrored(J_HAND, 1, v[UC_RHAND_X], 0.0f, v[UC_RHAND_Z]);
	setMirrored(J_UPPER_ARM, 0, v[UC_LARM_X], 0.0f, v[UC_LARM_Z]);
	setMirrored(J_FOREARM, 0, v[UC_LFORE_X], 0.0f, 0.0f);

	// Left hand grips the scabbard while sheathed, flings open on the draw
	bool sheathed = g_ultTime < ULT_T_DRAW || g_ultTime > ULT_T_SHEATHE - 0.1f;
	target[0] = sheathed ? HAND_GRIP : HAND_OPEN;
	target[1] = HAND_GRIP;
}

void updatePose(float dt)
{
	for (int j = 0; j < J_COUNT; ++j) setJoint(j, 0.0f, 0.0f, 0.0f);
	g_rootOffset[0] = g_rootOffset[1] = g_rootOffset[2] = 0.0f;

	// Trace mode: a clean, static T-pose. Every joint stays at rest (straight legs, flat
	// fingers) except the upper arms, which go straight out to the sides. Manual posing,
	// animations and hand shapes are ignored so the silhouette never moves while tracing.
	if (g_traceMode)
	{
		for (int side = 0; side < 2; ++side)
			setMirrored(J_UPPER_ARM, side, 0.0f, 0.0f, TRACE_ARM_RAISE);
		for (int j = 0; j < J_COUNT; ++j) clampJoint(j, g_pose[j]);
		return;
	}

	HandShape target[2] = { HAND_RELAXED, HAND_RELAXED };
	if (isShowcase)     poseShowcase(target);
	else if (isRunning) poseRunning(target);
	else                poseIdle(target);

	if (weaponMode != 0 && currentAction != ACT_CRY) target[1] = HAND_GRIP;   // right hand holds the weapon

	if (g_ultActive) applyUltPose(target);
	else applyAction(target);

	// Ease the hands toward their target shape
	float k = 1.0f - expf(-dt * HAND_EASE);
	for (int side = 0; side < 2; ++side)
	{
		g_handCurrent[side] = lerpHand(g_handCurrent[side], target[side], k);
		applyHand(side, g_handCurrent[side]);
	}

	for (int j = 0; j < J_COUNT; ++j)
	{
		if (!g_ultActive) addJoint(j, g_manual[j].rx, g_manual[j].ry, g_manual[j].rz);   // the ult ignores manual posing
		clampJoint(j, g_pose[j]);
	}
}

void startAction(int a)
{
	currentAction = a;
	actionTime = 0.0f;
	castFired = false;
	if (a != ACT_SLASH && a != ACT_SWEEP && a != ACT_CAST && a != ACT_PUNCH) isShowcase = false;
}

void startAttack()
{
	if (isAttackAction(currentAction)) return;
	isShowcase = false;
	if (weaponMode == 1) startAction(ACT_SLASH);
	else if (weaponMode == 2) startAction(ACT_SWEEP);
	else startAction(ACT_PUNCH);
}

void startCast()
{
	if (isAttackAction(currentAction)) return;
	isShowcase = false;
	weaponMode = 2;
	startAction(ACT_CAST);
}

struct TrailSample { float base[3], tip[3], age; };
std::vector<TrailSample> g_trail;

enum ProjectileType { PROJ_FIRE, PROJ_LIGHTNING, PROJ_EARTH, PROJ_ICE, PROJ_COUNT };
const char* PROJECTILE_NAMES[PROJ_COUNT] = { "Fireball", "Lightning Bolt", "Earth Boulder", "Ice Shard" };
int projectileType = PROJ_FIRE;

struct Projectile { int type; float pos[3], vel[3], origin[3]; float age, life; };
std::vector<Projectile> g_projectiles;

void spawnProjectile()
{
	Projectile p;
	p.type = projectileType;
	p.age = 0.0f;
	for (int i = 0; i < 3; ++i) { p.pos[i] = g_staffOrbW[i]; p.origin[i] = g_staffOrbW[i]; }
	const ProjTuning& tune = PROJ_TUNING[p.type];
	p.life = tune.life;
	p.vel[0] = 0.0f;
	p.vel[1] = tune.up;
	p.vel[2] = -tune.speed;
	if (g_projectiles.size() < (size_t)MAX_PROJECTILES) g_projectiles.push_back(p);
}

void updateProjectiles(float dt)
{
	for (size_t i = 0; i < g_projectiles.size();)
	{
		Projectile& p = g_projectiles[i];
		if (p.type == PROJ_EARTH) p.vel[1] -= PROJ_GRAVITY * dt;
		for (int k = 0; k < 3; ++k) p.pos[k] += p.vel[k] * dt;
		p.age += dt;
		if (p.age > p.life) g_projectiles.erase(g_projectiles.begin() + i);
		else ++i;
	}

	for (size_t i = 0; i < g_trail.size();)
	{
		g_trail[i].age += dt;
		if (g_trail[i].age > TRAIL_LIFE) g_trail.erase(g_trail.begin() + i);
		else ++i;
	}
}

void recordTrail()
{
	if (currentAction != ACT_SLASH && currentAction != ACT_SWEEP) return;
	float u = actionTime / ACTION_DURATION[currentAction];
	if (u < TRAIL_START_U || u > TRAIL_END_U) return;
	TrailSample s;
	for (int i = 0; i < 3; ++i) { s.base[i] = g_weaponBaseW[i]; s.tip[i] = g_weaponTipW[i]; }
	s.age = 0.0f;
	g_trail.push_back(s);
}

void elementColor(float out[3])
{
	for (int i = 0; i < 3; ++i) out[i] = ELEMENT_COL[outfitMode][i];
	if (g_ultActive) for (int i = 0; i < 3; ++i) out[i] = ICE_COL[i];   // the ultimate is always ice
}

void drawTrail()
{
	if (g_trail.size() < 2) return;
	float c[3];
	elementColor(c);
	if (weaponMode == 2 && outfitMode == 0) for (int i = 0; i < 3; ++i) c[i] = TRAIL_STAFF_COL[i];

	glBegin(GL_QUAD_STRIP);
	for (size_t i = 0; i < g_trail.size(); ++i)
	{
		const TrailSample& s = g_trail[i];
		float a = TRAIL_ALPHA * (1.0f - s.age / TRAIL_LIFE);
		glColor4f(c[0], c[1], c[2], a * 0.3f);
		glVertex3fv(s.base);
		glColor4f(c[0], c[1], c[2], a);
		glVertex3fv(s.tip);
	}
	glEnd();
}

void alignZTo(const float dir[3])
{
	float len = sqrtf(dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2]);
	if (len < 1e-5f) return;
	float d[3] = { dir[0] / len, dir[1] / len, dir[2] / len };
	float ang = acosf(clampf(d[2], -1.0f, 1.0f)) * 180.0f / PI;
	float ax = -d[1], ay = d[0];
	if (fabsf(ax) < 1e-5f && fabsf(ay) < 1e-5f) { ax = 1.0f; ay = 0.0f; }
	glRotatef(ang, ax, ay, 0.0f);
}

void drawProjectile(const Projectile& p)
{
	float fade = clampf((p.life - p.age) / PROJ_FADE_TIME, 0.0f, 1.0f);
	switch (p.type)
	{
	case PROJ_FIRE:
	{
		glBlendFunc(GL_SRC_ALPHA, GL_ONE);
		float flicker = 0.85f + 0.15f * sinf(p.age * 40.0f);
		for (int k = FIRE_TAIL_PUFFS; k >= 1; --k)
		{
			float back = k * 0.035f;
			glPushMatrix();
			glTranslatef(p.pos[0] - p.vel[0] * back, p.pos[1] - p.vel[1] * back + 0.03f * k, p.pos[2] - p.vel[2] * back);
			glColor4f(FIRE_TAIL_COL[0], FIRE_TAIL_COL[1] - 0.05f * k, FIRE_TAIL_COL[2],
				0.45f * fade * (1.0f - k / (float)(FIRE_TAIL_PUFFS + 1)));
			gluSphere(g_quadric, FIRE_TAIL_RADIUS - 0.03f * k, 12, 8);
			glPopMatrix();
		}
		glPushMatrix();
		glTranslatef(p.pos[0], p.pos[1], p.pos[2]);
		glColor4f(FIRE_OUTER_COL[0], FIRE_OUTER_COL[1], FIRE_OUTER_COL[2], FIRE_OUTER_COL[3] * fade);
		gluSphere(g_quadric, FIRE_OUTER_RADIUS * flicker, 16, 12);
		glColor4f(FIRE_CORE_COL[0], FIRE_CORE_COL[1], FIRE_CORE_COL[2], fade);
		gluSphere(g_quadric, FIRE_CORE_RADIUS, 14, 10);
		glPopMatrix();
		break;
	}
	case PROJ_LIGHTNING:
	{
		glBlendFunc(GL_SRC_ALPHA, GL_ONE);
		float dir[3] = { p.vel[0], p.vel[1], p.vel[2] };
		float len = sqrtf(dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2]);
		float traveled = len * p.age;
		float tail = fminf(traveled, BOLT_MAX_TAIL);
		const int SEG = BOLT_SEGMENTS;
		float pts[SEG + 1][3];
		for (int i = 0; i <= SEG; ++i)
		{
			float s = tail * (1.0f - (float)i / SEG);
			float jx = (i == 0 || i == SEG) ? 0.0f : ((rand() % 100) / 100.0f - 0.5f) * BOLT_JITTER;
			float jy = (i == 0 || i == SEG) ? 0.0f : ((rand() % 100) / 100.0f - 0.5f) * BOLT_JITTER;
			pts[i][0] = p.pos[0] - dir[0] / len * s + jx;
			pts[i][1] = p.pos[1] - dir[1] / len * s + jy;
			pts[i][2] = p.pos[2] - dir[2] / len * s;
		}
		glLineWidth(BOLT_GLOW_WIDTH);
		glColor4f(BOLT_GLOW_COL[0], BOLT_GLOW_COL[1], BOLT_GLOW_COL[2], BOLT_GLOW_COL[3] * fade);
		glBegin(GL_LINE_STRIP);
		for (int i = 0; i <= SEG; ++i) glVertex3fv(pts[i]);
		glEnd();
		glLineWidth(BOLT_CORE_WIDTH);
		glColor4f(BOLT_CORE_COL[0], BOLT_CORE_COL[1], BOLT_CORE_COL[2], fade);
		glBegin(GL_LINE_STRIP);
		for (int i = 0; i <= SEG; ++i) glVertex3fv(pts[i]);
		glEnd();
		glLineWidth(1.0f);
		glPushMatrix();
		glTranslatef(p.pos[0], p.pos[1], p.pos[2]);
		glColor4f(BOLT_HEAD_COL[0], BOLT_HEAD_COL[1], BOLT_HEAD_COL[2], BOLT_HEAD_COL[3] * fade);
		gluSphere(g_quadric, BOLT_HEAD_RADIUS, 10, 8);
		glPopMatrix();
		break;
	}
	case PROJ_EARTH:
	{
		glEnable(GL_LIGHTING);
		float s[3] = { 0.05f, 0.05f, 0.05f };
		setMaterial(EARTH_AMB, EARTH_DIF, s, 4.0f);
		glPushMatrix();
		glTranslatef(p.pos[0], p.pos[1], p.pos[2]);
		glRotatef(p.age * EARTH_SPIN, 1.0f, 0.3f, 0.0f);
		glScalef(1.0f, 0.8f, 0.9f);
		gluSphere(g_quadric, EARTH_RADIUS, 7, 5);
		glTranslatef(0.18f, 0.12f, 0.05f);
		gluSphere(g_quadric, 0.16f, 6, 4);
		glPopMatrix();
		glDisable(GL_LIGHTING);
		break;
	}
	case PROJ_ICE:
	{
		glEnable(GL_LIGHTING);
		float s[3] = { 1.0f, 1.0f, 1.0f };
		setMaterial(ICE_SHARD_AMB, ICE_SHARD_DIF, s, 96.0f);
		setEmission(ICE_SHARD_EMISSION[0], ICE_SHARD_EMISSION[1], ICE_SHARD_EMISSION[2]);
		glPushMatrix();
		glTranslatef(p.pos[0], p.pos[1], p.pos[2]);
		alignZTo(p.vel);
		glRotatef(p.age * ICE_SHARD_SPIN, 0.0f, 0.0f, 1.0f);
		gluCylinder(g_quadric, ICE_SHARD_RADIUS, 0.0, ICE_SHARD_LENGTH, 6, 1);
		glRotatef(180.0f, 0.0f, 1.0f, 0.0f);
		gluCylinder(g_quadric, ICE_SHARD_RADIUS, 0.0, 0.22, 6, 1);
		glPopMatrix();
		glDisable(GL_LIGHTING);
		glBlendFunc(GL_SRC_ALPHA, GL_ONE);
		glPushMatrix();
		glTranslatef(p.pos[0], p.pos[1], p.pos[2]);
		glColor4f(ICE_HALO_COL[0], ICE_HALO_COL[1], ICE_HALO_COL[2], ICE_HALO_COL[3] * fade);
		gluSphere(g_quadric, ICE_HALO_RADIUS, 12, 8);
		glPopMatrix();
		break;
	}
	}
	glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
}

void drawEffects()
{
	glPushAttrib(GL_ENABLE_BIT | GL_CURRENT_BIT | GL_DEPTH_BUFFER_BIT | GL_COLOR_BUFFER_BIT | GL_LINE_BIT | GL_POLYGON_BIT);
	glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
	glDisable(GL_LIGHTING);
	glDisable(GL_TEXTURE_2D);
	glDisable(GL_TEXTURE_GEN_S);
	glDisable(GL_TEXTURE_GEN_T);
	glDisable(GL_CULL_FACE);
	glEnable(GL_BLEND);
	glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
	glDepthMask(GL_FALSE);

	drawTrail();
	for (size_t i = 0; i < g_projectiles.size(); ++i)
	{
		bool solid = g_projectiles[i].type == PROJ_EARTH || g_projectiles[i].type == PROJ_ICE;
		glDepthMask(solid ? GL_TRUE : GL_FALSE);
		drawProjectile(g_projectiles[i]);
	}
	glPopAttrib();
}

void drawTears(float strength)
{
	if (g_shaderActive) pglUseProgram(0);
	glPushAttrib(GL_ENABLE_BIT | GL_CURRENT_BIT | GL_DEPTH_BUFFER_BIT | GL_COLOR_BUFFER_BIT);
	glDisable(GL_LIGHTING);
	glDisable(GL_TEXTURE_2D);
	glDisable(GL_TEXTURE_GEN_S);
	glDisable(GL_TEXTURE_GEN_T);
	glEnable(GL_BLEND);
	glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
	glDepthMask(GL_FALSE);
	for (int side = -1; side <= 1; side += 2)
	{
		for (int k = 0; k < TEAR_DROPS_PER_EYE; ++k)
		{
			float phase = fmodf(actionTime * 0.9f + k / (float)TEAR_DROPS_PER_EYE, 1.0f);
			glPushMatrix();
			glTranslatef(side * (0.14f + 0.03f * phase), 1.98f - 0.42f * phase, -0.58f + 0.08f * phase);
			glScalef(1.0f, 1.5f, 1.0f);
			glColor4f(TEAR_COL[0], TEAR_COL[1], TEAR_COL[2], strength * (1.0f - phase) * 0.9f);
			gluSphere(g_quadric, TEAR_RADIUS, 8, 6);
			glPopMatrix();
		}
	}
	glPopAttrib();
	if (g_shaderActive) pglUseProgram(lightingProgram);
}

void drawJointMarker(const float p[3])
{
	if (g_shaderActive) pglUseProgram(0);
	glPushAttrib(GL_ENABLE_BIT | GL_CURRENT_BIT | GL_POLYGON_BIT);
	glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
	glDisable(GL_LIGHTING);
	glDisable(GL_TEXTURE_2D);
	glDisable(GL_TEXTURE_GEN_S);
	glDisable(GL_TEXTURE_GEN_T);
	glDisable(GL_DEPTH_TEST);
	glEnable(GL_BLEND);
	glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
	glPushMatrix();
	glTranslatef(p[0], p[1], p[2]);
	glColor4f(HIGHLIGHT_COL[0], HIGHLIGHT_COL[1], HIGHLIGHT_COL[2], JOINT_MARKER_ALPHA);
	gluSphere(g_quadric, JOINT_MARKER_RADIUS, 10, 8);
	glPopMatrix();
	glPopAttrib();
	if (g_shaderActive) pglUseProgram(lightingProgram);
}

//--------------------------------------------------------------------
// Ultimate: state, events, effects
//--------------------------------------------------------------------
struct UltSlash { float c[3]; float radius, roll, a0, a1, width, born; };
struct UltShard {
	float pos[3], vel[3], axis[3];
	float angle, spin, size, age, life, born;
	bool frozen, crystal;
};
struct SnowFlake { float pos[3]; float speed, phase; };

std::vector<UltSlash> g_ultSlashes;
std::vector<UltShard> g_ultShards;
std::vector<SnowFlake> g_snow;
int g_ultPrevWeapon = 1;
bool g_ultBurstDone = false, g_ultFreezeDone = false, g_ultShatterDone = false;
float g_ultFlash = 0.0f;           // white screen flash, 0..1
float g_ultShake = 0.0f;           // camera shake strength
float g_ultCenter[3] = { 0, 0, 0 };   // where the slashes hang

float frand(float a, float b) { return a + (b - a) * ((float)rand() / (float)RAND_MAX); }

// Hit-stop: the world nearly stops while the slash hangs, then eases back
float ultTimeScale()
{
	if (!g_ultActive) return 1.0f;
	float t = g_ultTime;
	if (t < ULT_T_FREEZE || t >= ULT_T_UNFREEZE) return 1.0f;
	return ULT_HITSTOP_SPEED + (1.0f - ULT_HITSTOP_SPEED) * smooth01((t - (ULT_T_UNFREEZE - 0.15f)) / 0.15f);
}

// 0 -> 1 over fadeIn, back to 0 from outStart over outLen
float ultEnvelope(float fadeIn, float outStart, float outLen)
{
	return fminf(smooth01(g_ultTime / fadeIn), 1.0f - smooth01((g_ultTime - outStart) / outLen));
}

float ultEnvBrightness()
{
	if (!g_ultActive) return 1.0f;
	return 1.0f - ULT_DARKEN * ultEnvelope(0.3f, 4.7f, 0.6f);
}

float ultScabbardAlpha()
{
	if (!g_ultActive) return 0.0f;
	float t = g_ultTime;
	if (t >= ULT_T_SCABBARD && t < ULT_T_DRAW) return smooth01((t - ULT_T_SCABBARD) / 0.3f);   // forms
	if (t >= ULT_T_SHEATHE - 0.02f) return 1.0f - smooth01((t - 5.0f) / 0.45f);              // re-forms, then melts
	return 0.0f;
}

void applyUltLighting()
{
	GLfloat keyA[] = { 0.05f, 0.07f, 0.12f, 1.0f }, keyD[] = { 0.45f, 0.60f, 0.90f, 1.0f }, keyS[] = { 0.80f, 0.90f, 1.00f, 1.0f };
	GLfloat fillA[] = { 0.02f, 0.02f, 0.04f, 1.0f }, fillD[] = { 0.08f, 0.10f, 0.18f, 1.0f }, fillS[] = { 0.10f, 0.12f, 0.20f, 1.0f };
	GLfloat rimA[] = { 0.02f, 0.03f, 0.05f, 1.0f }, rimD[] = { 0.70f, 0.90f, 1.00f, 1.0f }, rimS[] = { 1.00f, 1.00f, 1.00f, 1.0f };
	setLight(GL_LIGHT0, keyA, keyD, keyS);
	setLight(GL_LIGHT1, fillA, fillD, fillS);
	setLight(GL_LIGHT2, rimA, rimD, rimS);
	GLfloat amb[4] = { 0.06f, 0.08f, 0.14f, 1.0f };
	glLightModelfv(GL_LIGHT_MODEL_AMBIENT, amb);
	g_hemiScale = 0.45f;
	g_rimScale = 1.8f;
	glClearColor(0.01f, 0.02f, 0.05f, 1.0f);
}

void spawnUltShard(const float p[3], const float v[3], float size, float life, bool crystal, bool frozen)
{
	UltShard s;
	for (int i = 0; i < 3; ++i) { s.pos[i] = p[i]; s.vel[i] = v[i]; }
	s.axis[0] = frand(-1, 1); s.axis[1] = frand(-1, 1); s.axis[2] = frand(-1, 1);
	if (fabsf(s.axis[0]) + fabsf(s.axis[1]) + fabsf(s.axis[2]) < 0.1f) s.axis[1] = 1.0f;
	s.angle = frand(0, 360);
	s.spin = frand(-540, 540);
	s.size = size;
	s.age = 0.0f;
	s.life = life;
	s.born = g_ultTime;
	s.frozen = frozen;
	s.crystal = crystal;
	g_ultShards.push_back(s);
}

// Small burst of ice chips along the blade (scabbard breaking / re-forming)
void ultBladeBurst(int count, float speed)
{
	for (int i = 0; i < count; ++i)
	{
		float f = frand(0.0f, 1.0f), p[3], v[3];
		for (int k = 0; k < 3; ++k) p[k] = g_weaponBaseW[k] + (g_weaponTipW[k] - g_weaponBaseW[k]) * f;
		v[0] = frand(-1, 1) * speed; v[1] = frand(-0.3f, 1.2f) * speed; v[2] = frand(-1, 1) * speed;
		spawnUltShard(p, v, frand(0.10f, 0.22f), frand(0.5f, 0.9f), false, false);
	}
}

void startUlt()
{
	if (g_ultActive) return;
	g_ultActive = true;
	g_ultTime = 0.0f;
	g_ultPrevWeapon = weaponMode;
	weaponMode = 1;   // iaido needs the katana
	isRunning = false; runPhase = 0.0f;
	isShowcase = false;
	currentAction = ACT_NONE;
	g_ultSlashes.clear();
	g_ultShards.clear();
	g_trail.clear();
	g_ultBurstDone = g_ultFreezeDone = g_ultShatterDone = false;
	g_ultFlash = 0.0f;
	g_ultShake = 0.0f;

	g_snow.clear();
	for (int i = 0; i < ULT_SNOW_COUNT; ++i)
	{
		SnowFlake f;
		f.pos[0] = frand(-12, 12); f.pos[1] = frand(g_floorY, g_floorY + 13.0f); f.pos[2] = frand(-15, 6);
		f.speed = frand(0.5f, 1.3f);
		f.phase = frand(0, 2 * PI);
		g_snow.push_back(f);
	}
	applyUltLighting();
}

void endUlt()
{
	g_ultActive = false;
	weaponMode = g_ultPrevWeapon;
	g_ultSlashes.clear();
	g_ultShards.clear();
	g_snow.clear();
	g_ultFlash = 0.0f;
	g_ultShake = 0.0f;
	applyLightingMode();
}

// Point on a slash arc. The arc's middle passes through s.c; r is the radius used.
void ultSlashPoint(const UltSlash& s, float th, float r, float out[3])
{
	float cr = cosf(s.roll), sr = sinf(s.roll);
	float u[3] = { cr, sr, 0.0f }, v[3] = { -sr, cr, 0.0f };   // arc plane faces +-Z
	float mid = 0.5f * (s.a0 + s.a1);
	for (int k = 0; k < 3; ++k)
	{
		float o = s.c[k] - s.radius * (cosf(mid) * u[k] + sinf(mid) * v[k]);
		out[k] = o + r * (cosf(th) * u[k] + sinf(th) * v[k]);
	}
}

void ultFreezeEvent()
{
	g_ultCenter[0] = g_rootOffset[0];
	g_ultCenter[1] = -1.0f;
	g_ultCenter[2] = g_rootOffset[2] - 3.2f;

	// Crossing crescent slashes, cut in quick succession while time is stopped
	const float rolls[6] = { -10.0f, 22.0f, -38.0f, 48.0f, 4.0f, -62.0f };
	const float radii[6] = { 5.5f, 4.2f, 3.6f, 3.9f, 6.5f, 3.2f };
	for (int i = 0; i < ULT_SLASH_COUNT; ++i)
	{
		UltSlash s;
		s.c[0] = g_ultCenter[0] + frand(-0.8f, 0.8f);
		s.c[1] = g_ultCenter[1] + frand(-0.9f, 0.9f);
		s.c[2] = g_ultCenter[2] - 0.35f * i;
		s.radius = radii[i % 6];   // the 6 shapes repeat if ULT_SLASH_COUNT > 6
		s.roll = rolls[i % 6] * PI / 180.0f;
		float span = frand(1.9f, 2.5f);
		s.a0 = 1.5f * PI - 0.5f * span;   // lower arc, curving like a blade path
		s.a1 = 1.5f * PI + 0.5f * span;
		if (i % 2) { float tmp = s.a0; s.a0 = s.a1; s.a1 = tmp; }   // alternate sweep direction
		s.width = frand(0.14f, 0.24f);
		s.born = ULT_T_FREEZE + 0.05f * i;
		g_ultSlashes.push_back(s);
	}

	// Ice crystals that grow and hang frozen in the air
	for (int i = 0; i < ULT_CRYSTAL_COUNT; ++i)
	{
		float p[3] = {
			g_ultCenter[0] + frand(-4.5f, 4.5f),
			fmaxf(g_floorY + 0.4f, frand(-4.0f, 1.2f)),
			g_rootOffset[2] - frand(1.2f, 6.5f)
		};
		float v[3] = { 0, 0, 0 };
		spawnUltShard(p, v, frand(1.0f, 2.6f), 99.0f, true, true);
		g_ultShards.back().born = ULT_T_FREEZE + frand(0.0f, 0.35f);
	}
}

void ultShatterEvent()
{
	// Every slash breaks into glowing fragments
	for (size_t i = 0; i < g_ultSlashes.size(); ++i)
	{
		const UltSlash& s = g_ultSlashes[i];
		for (int k = 0; k < ULT_FRAGMENTS_PER_SLASH; ++k)
		{
			float th = s.a0 + (s.a1 - s.a0) * (k + 0.5f) / (float)ULT_FRAGMENTS_PER_SLASH, p[3];
			ultSlashPoint(s, th, s.radius - s.width * 0.5f, p);
			float d[3] = { p[0] - g_ultCenter[0], p[1] - g_ultCenter[1], p[2] - g_ultCenter[2] };
			float len = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]) + 0.001f;
			float sp = frand(3.0f, 7.0f);
			float v[3] = { d[0] / len * sp + frand(-1, 1), d[1] / len * sp + frand(0.5f, 2.5f), d[2] / len * sp + frand(-1, 1) };
			spawnUltShard(p, v, frand(0.22f, 0.45f), frand(0.8f, 1.4f), false, false);
		}
	}
	g_ultSlashes.clear();

	// Frozen crystals burst outward
	for (size_t i = 0; i < g_ultShards.size(); ++i)
	{
		UltShard& s = g_ultShards[i];
		if (!s.frozen) continue;
		float d[3] = { s.pos[0] - g_ultCenter[0], s.pos[1] - g_ultCenter[1], s.pos[2] - g_ultCenter[2] };
		float len = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]) + 0.001f;
		float sp = frand(2.0f, 6.0f);
		s.vel[0] = d[0] / len * sp; s.vel[1] = d[1] / len * sp + frand(1.0f, 4.0f); s.vel[2] = d[2] / len * sp;
		s.frozen = false;
		s.age = 0.0f;
		s.life = frand(1.0f, 1.5f);
	}
	ultBladeBurst(16, 2.0f);   // scabbard re-forms with a puff of ice
}

void updateUlt(float dt, float worldDt)
{
	if (!g_ultActive) return;
	g_ultTime += dt;
	float t = g_ultTime;

	if (!g_ultBurstDone && t >= ULT_T_DRAW)
	{
		g_ultBurstDone = true;
		ultBladeBurst(22, 4.0f);   // the scabbard explodes off the blade
		g_ultFlash = ULT_FLASH_DRAW;
		g_ultShake = ULT_SHAKE_DRAW;
	}
	if (!g_ultFreezeDone && t >= ULT_T_FREEZE)
	{
		g_ultFreezeDone = true;
		ultFreezeEvent();
	}
	if (!g_ultShatterDone && t >= ULT_T_SHEATHE)
	{
		g_ultShatterDone = true;
		ultShatterEvent();
		g_ultFlash = ULT_FLASH_SHEATHE;
		g_ultShake = ULT_SHAKE_SHEATHE;
	}

	for (size_t i = 0; i < g_ultShards.size();)
	{
		UltShard& s = g_ultShards[i];
		if (!s.frozen)
		{
			s.vel[1] -= (s.crystal ? 7.0f : 3.0f) * worldDt;
			if (!s.crystal) for (int k = 0; k < 3; ++k) s.vel[k] *= (1.0f - 0.8f * worldDt);
			for (int k = 0; k < 3; ++k) s.pos[k] += s.vel[k] * worldDt;
			if (s.pos[1] < g_floorY + 0.1f)   // bounce off the floor
			{
				s.pos[1] = g_floorY + 0.1f;
				s.vel[1] *= -0.3f; s.vel[0] *= 0.6f; s.vel[2] *= 0.6f;
			}
			s.angle += s.spin * worldDt;
			s.age += worldDt;
		}
		if (s.age > s.life) g_ultShards.erase(g_ultShards.begin() + i);
		else ++i;
	}

	for (size_t i = 0; i < g_snow.size(); ++i)
	{
		SnowFlake& f = g_snow[i];
		f.pos[1] -= f.speed * worldDt;
		f.pos[0] += 0.35f * sinf(f.phase + f.pos[1] * 0.7f) * worldDt;
		if (f.pos[1] < g_floorY) f.pos[1] += 13.0f;
	}

	g_ultFlash = fmaxf(0.0f, g_ultFlash - dt * 3.5f);
	g_ultShake *= expf(-dt * 5.0f);

	if (g_ultTime >= ULT_DURATION) endUlt();
}

void ultRecordTrail()
{
	float t = g_ultTime;
	if (t < ULT_T_DRAW - 0.05f || t > ULT_T_FREEZE + 0.06f) return;
	TrailSample s;
	for (int i = 0; i < 3; ++i) { s.base[i] = g_weaponBaseW[i]; s.tip[i] = g_weaponTipW[i]; }
	s.age = 0.0f;
	g_trail.push_back(s);
}

void drawUltFrostCircle(float cx, float cz, float R, float a, float spin)
{
	float y = g_floorY + 0.03f;
	glBegin(GL_TRIANGLE_FAN);
	glColor4f(0.45f, 0.75f, 1.0f, 0.22f * a);
	glVertex3f(cx, y, cz);
	glColor4f(0.45f, 0.75f, 1.0f, 0.0f);
	for (int i = 0; i <= 48; ++i)
	{
		float ang = 2.0f * PI * i / 48.0f;
		glVertex3f(cx + R * cosf(ang), y, cz + R * sinf(ang));
	}
	glEnd();

	glLineWidth(2.0f);
	glColor4f(0.70f, 0.92f, 1.0f, 0.8f * a);
	const float rings[2] = { 0.95f, 0.62f };
	for (int r = 0; r < 2; ++r)
	{
		glBegin(GL_LINE_LOOP);
		for (int i = 0; i < 48; ++i)
		{
			float ang = 2.0f * PI * i / 48.0f;
			glVertex3f(cx + R * rings[r] * cosf(ang), y, cz + R * rings[r] * sinf(ang));
		}
		glEnd();
	}
	// Snowflake spokes with V branches
	glBegin(GL_LINES);
	for (int k = 0; k < 12; ++k)
	{
		float ang = spin + k * PI / 6.0f;
		float ca = cosf(ang), sa = sinf(ang);
		glVertex3f(cx + 0.12f * R * ca, y, cz + 0.12f * R * sa);
		glVertex3f(cx + 0.95f * R * ca, y, cz + 0.95f * R * sa);
		float bx = cx + 0.55f * R * ca, bz = cz + 0.55f * R * sa;
		for (int side = -1; side <= 1; side += 2)
		{
			float b = ang + side * 0.6f;
			glVertex3f(bx, y, bz);
			glVertex3f(bx + 0.18f * R * cosf(b), y, bz + 0.18f * R * sinf(b));
		}
	}
	glEnd();
	glLineWidth(1.0f);
}

void drawFloorRing(float cx, float cz, float r, float w, float a)
{
	float y = g_floorY + 0.04f;
	w = fminf(w, r);   // never let the inner edge cross the centre
	glBegin(GL_QUAD_STRIP);
	for (int i = 0; i <= 64; ++i)
	{
		float ang = 2.0f * PI * i / 64.0f, ca = cosf(ang), sa = sinf(ang);
		glColor4f(ICE_COL[0], ICE_COL[1], ICE_COL[2], 0.0f);
		glVertex3f(cx + (r - w) * ca, y, cz + (r - w) * sa);
		glColor4f(0.9f, 0.97f, 1.0f, a);
		glVertex3f(cx + r * ca, y, cz + r * sa);
	}
	glEnd();
}

void drawUltSlash(const UltSlash& s, float t)
{
	float p = smooth01((t - s.born) / 0.08f);
	if (p <= 0.0f) return;
	const int N = 48;
	float end = s.a0 + (s.a1 - s.a0) * p;
	for (int pass = 0; pass < 2; ++pass)
	{
		float wMul = pass == 0 ? 3.2f : 1.0f;
		glBegin(GL_TRIANGLE_STRIP);
		for (int i = 0; i <= N; ++i)
		{
			float f = (float)i / N;
			float th = s.a0 + (end - s.a0) * f;
			float w = s.width * wMul * sinf(PI * f);   // tapered crescent
			float outer[3], inner[3];
			ultSlashPoint(s, th, s.radius, outer);
			ultSlashPoint(s, th, s.radius - w, inner);
			if (pass == 0) glColor4f(0.35f, 0.70f, 1.0f, 0.35f);
			else glColor4f(0.95f, 0.99f, 1.0f, 0.95f);
			glVertex3fv(outer);
			if (pass == 0) glColor4f(0.35f, 0.70f, 1.0f, 0.0f);
			glVertex3fv(inner);
		}
		glEnd();
	}
}

void drawIceCrystal(const UltShard& s)
{
	float grow = smooth01((g_ultTime - s.born) / 0.12f);
	float fade = s.frozen ? 1.0f : clampf((s.life - s.age) / 0.35f, 0.0f, 1.0f);
	float scale = s.size * grow * fade;
	if (scale <= 0.01f) return;
	glPushMatrix();
	glTranslatef(s.pos[0], s.pos[1], s.pos[2]);
	glRotatef(s.angle, s.axis[0], s.axis[1], s.axis[2]);
	glScalef(scale, scale, scale);
	gluCylinder(g_quadric, 0.11, 0.0, 0.65, 6, 1);
	glRotatef(180.0f, 0.0f, 1.0f, 0.0f);
	gluCylinder(g_quadric, 0.11, 0.0, 0.22, 6, 1);
	glPopMatrix();
}

void drawUltEffects()
{
	if (!g_ultActive) return;
	float t = g_ultTime;

	glPushAttrib(GL_ENABLE_BIT | GL_CURRENT_BIT | GL_DEPTH_BUFFER_BIT | GL_COLOR_BUFFER_BIT | GL_LINE_BIT |
		GL_POLYGON_BIT | GL_POINT_BIT | GL_LIGHTING_BIT);
	glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
	glDisable(GL_TEXTURE_2D);
	glDisable(GL_TEXTURE_GEN_S);
	glDisable(GL_TEXTURE_GEN_T);
	glDisable(GL_CULL_FACE);
	glEnable(GL_BLEND);

	// --- Solid, lit ice crystals ---
	glEnable(GL_LIGHTING);
	glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
	float ca[3] = { 0.30f, 0.42f, 0.55f }, cd[3] = { 0.62f, 0.86f, 1.0f }, cs[3] = { 1.0f, 1.0f, 1.0f };
	setMaterial(ca, cd, cs, 96.0f);
	setEmission(0.12f, 0.22f, 0.32f);
	for (size_t i = 0; i < g_ultShards.size(); ++i)
		if (g_ultShards[i].crystal) drawIceCrystal(g_ultShards[i]);
	glDisable(GL_LIGHTING);

	// --- Everything else glows (additive) ---
	glBlendFunc(GL_SRC_ALPHA, GL_ONE);
	glDepthMask(GL_FALSE);

	float env = ultEnvelope(0.3f, 4.7f, 0.6f);

	// Frost circle where the stance was taken
	if (t > 0.35f)
	{
		float R = ULT_FROST_RADIUS * smooth01((t - 0.35f) / 1.0f);
		drawUltFrostCircle(0.0f, 0.0f, R, env, t * 0.15f);
	}

	// Frozen streak along the dash path
	if (t > ULT_T_FREEZE)
	{
		float a = 0.45f * env;
		float z1 = g_rootOffset[2], y = g_floorY + 0.035f;
		glBegin(GL_QUADS);
		glColor4f(ICE_COL[0], ICE_COL[1], ICE_COL[2], 0.0f); glVertex3f(-0.7f, y, 0.0f);
		glColor4f(ICE_COL[0], ICE_COL[1], ICE_COL[2], a);    glVertex3f(0.0f, y, 0.0f);
		glColor4f(ICE_COL[0], ICE_COL[1], ICE_COL[2], a);    glVertex3f(0.0f, y, z1);
		glColor4f(ICE_COL[0], ICE_COL[1], ICE_COL[2], 0.0f); glVertex3f(-0.7f, y, z1);
		glColor4f(ICE_COL[0], ICE_COL[1], ICE_COL[2], a);    glVertex3f(0.0f, y, 0.0f);
		glColor4f(ICE_COL[0], ICE_COL[1], ICE_COL[2], 0.0f); glVertex3f(0.7f, y, 0.0f);
		glColor4f(ICE_COL[0], ICE_COL[1], ICE_COL[2], 0.0f); glVertex3f(0.7f, y, z1);
		glColor4f(ICE_COL[0], ICE_COL[1], ICE_COL[2], a);    glVertex3f(0.0f, y, z1);
		glEnd();
	}

	// Shockwave on the sheathe click
	if (t >= ULT_T_SHEATHE && t < ULT_T_SHEATHE + 0.9f)
	{
		float k = (t - ULT_T_SHEATHE) / 0.9f;
		drawFloorRing(g_ultCenter[0], g_ultCenter[2], 1.0f + ULT_SHOCKWAVE_RADIUS * smooth01(k), 1.2f, 1.0f - k);
	}

	glEnable(GL_POINT_SMOOTH);

	// Rising aura spiralling around the character during the stance
	if (t > 0.45f && t < 1.95f)
	{
		float aura = fminf(smooth01((t - 0.45f) / 0.4f), 1.0f - smooth01((t - 1.75f) / 0.2f));
		glPointSize(4.0f);
		glBegin(GL_POINTS);
		for (int i = 0; i < ULT_AURA_PARTICLES; ++i)
		{
			float h = fmodf(t * 0.9f + i / (float)ULT_AURA_PARTICLES * 3.0f, 1.0f);
			float ang = t * 2.5f + i * 2.399f;
			float r = 1.7f * (1.0f - 0.6f * h);
			glColor4f(ICE_COL[0], ICE_COL[1], ICE_COL[2], aura * sinf(PI * h));
			glVertex3f(g_rootOffset[0] + r * cosf(ang), g_floorY + h * 7.0f, g_rootOffset[2] + r * sinf(ang));
		}
		glEnd();
	}

	// Snow
	glPointSize(2.5f);
	glBegin(GL_POINTS);
	glColor4f(0.92f, 0.97f, 1.0f, 0.8f * env);
	for (size_t i = 0; i < g_snow.size(); ++i) glVertex3fv(g_snow[i].pos);
	glEnd();

	// Glowing blade while it is drawn
	if (t > ULT_T_DRAW - 0.05f && t < ULT_T_SHEATHE - 0.1f)
	{
		float a = 1.0f - smooth01((t - 3.4f) / 0.5f);
		glLineWidth(10.0f);
		glColor4f(0.40f, 0.75f, 1.0f, 0.35f * a);
		glBegin(GL_LINES); glVertex3fv(g_weaponBaseW); glVertex3fv(g_weaponTipW); glEnd();
		glLineWidth(3.0f);
		glColor4f(0.95f, 0.99f, 1.0f, 0.9f * a);
		glBegin(GL_LINES); glVertex3fv(g_weaponBaseW); glVertex3fv(g_weaponTipW); glEnd();
		glLineWidth(1.0f);
	}

	// Hanging slashes
	for (size_t i = 0; i < g_ultSlashes.size(); ++i) drawUltSlash(g_ultSlashes[i], t);

	// Glowing fragments
	glBegin(GL_TRIANGLES);
	for (size_t i = 0; i < g_ultShards.size(); ++i)
	{
		const UltShard& s = g_ultShards[i];
		if (s.crystal) continue;
		float a = clampf(1.0f - s.age / s.life, 0.0f, 1.0f);
		float ang = s.angle * PI / 180.0f, c = cosf(ang) * s.size, sn = sinf(ang) * s.size;
		// a flat sliver spun about its own axis
		float n[3] = { s.axis[0], s.axis[1], s.axis[2] };
		glColor4f(0.95f, 0.99f, 1.0f, a);
		glVertex3f(s.pos[0] + c, s.pos[1] + sn, s.pos[2]);
		glColor4f(ICE_COL[0], ICE_COL[1], ICE_COL[2], 0.5f * a);
		glVertex3f(s.pos[0] - 0.4f * c + n[0] * 0.3f * s.size, s.pos[1] - 0.4f * sn, s.pos[2] + n[2] * 0.3f * s.size);
		glVertex3f(s.pos[0] - 0.4f * c, s.pos[1] - 0.4f * sn + n[1] * 0.3f * s.size, s.pos[2] - n[2] * 0.3f * s.size);
	}
	glEnd();

	glPopAttrib();
}

//--------------------------------------------------------------------
// Ultimate: scripted camera
//--------------------------------------------------------------------
struct UltCam { float eye[3], tgt[3], up[3], fov; };
UltCam g_ultCam;

void rotateX(float v[3], float deg)
{
	float a = deg * PI / 180.0f, c = cosf(a), s = sinf(a);
	float y = v[1] * c - v[2] * s, z = v[1] * s + v[2] * c;
	v[1] = y; v[2] = z;
}

void rotateY(float v[3], float deg)
{
	float a = deg * PI / 180.0f, c = cosf(a), s = sinf(a);
	float x = v[0] * c + v[2] * s, z = -v[0] * s + v[2] * c;
	v[0] = x; v[2] = z;
}

// The normal orbit camera expressed in world space (undo the scene rotation)
void userCameraWorld(UltCam& c)
{
	float e[3] = { 0.0f, CAM_EYE_Y, camZ }, t[3] = { 0.0f, CAM_TARGET_Y, 0.0f }, u[3] = { 0.0f, 1.0f, 0.0f };
	float* v[3] = { e, t, u };
	for (int i = 0; i < 3; ++i) { rotateX(v[i], -rotX); rotateY(v[i], -rotY); }
	for (int k = 0; k < 3; ++k) { c.eye[k] = e[k]; c.tgt[k] = t[k]; c.up[k] = u[k]; }
	c.fov = (float)FOV_Y;
}

void setShot(UltCam& c, const float anchor[3], const float e0[3], const float e1[3],
	const float t0[3], const float t1[3], float s, float fov)
{
	s = smooth01(s);
	for (int k = 0; k < 3; ++k)
	{
		c.eye[k] = anchor[k] + e0[k] + (e1[k] - e0[k]) * s;
		c.tgt[k] = anchor[k] + t0[k] + (t1[k] - t0[k]) * s;
		c.up[k] = k == 1 ? 1.0f : 0.0f;
	}
	c.fov = fov;
}

void ultShot(float t, UltCam& c)
{
	const float* A = g_rootOffset;   // follow the character (crouch + dash)
	const float zero[3] = { 0, 0, 0 };
	if (t < 0.95f)
	{
		// Low front three-quarter, slow push in
		const float e0[3] = { 6.5f, -2.8f, -14.0f }, e1[3] = { 5.0f, -2.6f, -12.0f };
		const float t0[3] = { 0.0f, -1.2f, 0.0f }, t1[3] = { 0.0f, -0.9f, 0.0f };
		setShot(c, A, e0, e1, t0, t1, t / 0.95f, 40.0f);
	}
	else if (t < 1.75f)
	{
		// Face close-up while the name card plays
		// medium close-up from below, looking up under the hat brim
		const float e0[3] = { -2.2f, 0.5f, -6.0f }, e1[3] = { -1.7f, 0.6f, -5.0f };
		const float t0[3] = { 0.0f, 1.2f, -0.3f };
		setShot(c, A, e0, e1, t0, t0, (t - 0.95f) / 0.8f, 34.0f);
	}
	else if (t < ULT_T_FREEZE)
	{
		// Wide side view: the dash crosses the frame
		const float e0[3] = { -10.0f, -1.0f, -1.5f + 0.4f * A[2] };
		const float t0[3] = { 0.0f, -1.6f, A[2] - 0.3f };
		setShot(c, zero, e0, e0, t0, t0, 0.0f, 45.0f);
	}
	else if (t < ULT_T_UNFREEZE)
	{
		// Frozen moment: slow dutch-angle orbit in front, through the hanging slashes
		const float e0[3] = { 5.5f, 0.4f, -8.5f }, e1[3] = { 2.2f, 0.1f, -9.8f };
		const float t0[3] = { 0.0f, -0.9f, -0.8f };
		setShot(c, A, e0, e1, t0, t0, (t - ULT_T_FREEZE) / (ULT_T_UNFREEZE - ULT_T_FREEZE), 52.0f);
		c.up[0] = 0.16f;
	}
	else
	{
		// Over the shoulder from behind: watch the slashes shatter
		const float e0[3] = { 4.2f, 1.6f, 9.0f }, e1[3] = { 3.5f, 1.3f, 7.8f };
		const float t0[3] = { 0.0f, -1.0f, -6.0f };
		float s = fminf((t - ULT_T_UNFREEZE) / (ULT_T_CAM_BACK - ULT_T_UNFREEZE), 1.0f);
		setShot(c, A, e0, e1, t0, t0, s, 48.0f);
		if (t > ULT_T_CAM_BACK)
		{
			// Ease back to the normal orbit camera
			UltCam u;
			userCameraWorld(u);
			float b = smooth01((t - ULT_T_CAM_BACK) / (ULT_DURATION - ULT_T_CAM_BACK));
			for (int k = 0; k < 3; ++k)
			{
				c.eye[k] += (u.eye[k] - c.eye[k]) * b;
				c.tgt[k] += (u.tgt[k] - c.tgt[k]) * b;
				c.up[k] += (u.up[k] - c.up[k]) * b;
			}
			c.fov += (u.fov - c.fov) * b;
		}
	}
}

void computeUltCamera()
{
	ultShot(g_ultTime, g_ultCam);
	for (int k = 0; k < 3; ++k)
	{
		float j = frand(-1.0f, 1.0f) * g_ultShake * 0.35f;
		g_ultCam.eye[k] += j;
		g_ultCam.tgt[k] += j * 0.5f;
	}
}

//--------------------------------------------------------------------
// Ultimate: 2D screen overlays (drawn last, in pixels)
//--------------------------------------------------------------------
void ultRect(float x0, float y0, float x1, float y1)
{
	glBegin(GL_QUADS);
	glVertex2f(x0, y0); glVertex2f(x1, y0); glVertex2f(x1, y1); glVertex2f(x0, y1);
	glEnd();
}

// Glowing band from p0 to p1, brightest in the middle, fading at both ends
void ultScreenBeam(float cx, float cy, float dx, float dy, float halfLen, float thick, const float col[4])
{
	float nx = -dy * thick * 0.5f, ny = dx * thick * 0.5f;
	float ax = cx - dx * halfLen, ay = cy - dy * halfLen;
	float bx = cx + dx * halfLen, by = cy + dy * halfLen;
	glBegin(GL_TRIANGLES);
	// two kites: end -> centre -> end, centre edges at full alpha
	glColor4f(col[0], col[1], col[2], 0.0f); glVertex2f(ax, ay);
	glColor4f(col[0], col[1], col[2], col[3]); glVertex2f(cx + nx, cy + ny);
	glColor4f(col[0], col[1], col[2], col[3]); glVertex2f(cx - nx, cy - ny);
	glColor4f(col[0], col[1], col[2], 0.0f); glVertex2f(bx, by);
	glColor4f(col[0], col[1], col[2], col[3]); glVertex2f(cx + nx, cy + ny);
	glColor4f(col[0], col[1], col[2], col[3]); glVertex2f(cx - nx, cy - ny);
	glEnd();
}

void drawTextBig(int x, int y, const char* text)
{
	glRasterPos2i(x, y);
	glListBase(g_fontBig - 32);
	glCallLists((GLsizei)strlen(text), GL_UNSIGNED_BYTE, text);
}

void drawUltOverlay()
{
	if (!g_ultActive) return;
	float t = g_ultTime;
	float W = (float)g_winW, H = (float)g_winH;

	glPushAttrib(GL_ENABLE_BIT | GL_CURRENT_BIT | GL_COLOR_BUFFER_BIT | GL_LINE_BIT | GL_POLYGON_BIT);
	glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
	glDisable(GL_LIGHTING);
	glDisable(GL_DEPTH_TEST);
	glDisable(GL_TEXTURE_2D);
	glDisable(GL_TEXTURE_GEN_S);
	glDisable(GL_TEXTURE_GEN_T);
	glDisable(GL_CULL_FACE);
	glEnable(GL_BLEND);

	glMatrixMode(GL_PROJECTION);
	glPushMatrix();
	glLoadIdentity();
	glOrtho(0.0, W, 0.0, H, -1.0, 1.0);
	glMatrixMode(GL_MODELVIEW);
	glPushMatrix();
	glLoadIdentity();

	// --- Freeze colour grading: a negative flash, then an icy blue cast ---
	if (t >= ULT_T_FREEZE && t < ULT_T_UNFREEZE)
	{
		if (t < ULT_T_FREEZE + 0.10f)
		{
			glBlendFunc(GL_ONE_MINUS_DST_COLOR, GL_ZERO);   // inverts the frame
			glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
		}
		else
		{
			glBlendFunc(GL_DST_COLOR, GL_ZERO);             // multiply tint
			glColor4f(0.60f, 0.80f, 1.0f, 1.0f);
		}
		ultRect(0, 0, W, H);
	}

	// --- Vignette ---
	glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
	float vig = ULT_VIGNETTE * ultEnvelope(0.3f, 4.7f, 0.6f);
	float vw = W * 0.22f, vh = H * 0.25f;
	glBegin(GL_QUADS);
	glColor4f(0, 0, 0, vig); glVertex2f(0, 0); glVertex2f(0, H);
	glColor4f(0, 0, 0, 0);   glVertex2f(vw, H); glVertex2f(vw, 0);
	glColor4f(0, 0, 0, vig); glVertex2f(W, 0); glVertex2f(W, H);
	glColor4f(0, 0, 0, 0);   glVertex2f(W - vw, H); glVertex2f(W - vw, 0);
	glColor4f(0, 0, 0, vig); glVertex2f(0, 0); glVertex2f(W, 0);
	glColor4f(0, 0, 0, 0);   glVertex2f(W, vh); glVertex2f(0, vh);
	glColor4f(0, 0, 0, vig); glVertex2f(0, H); glVertex2f(W, H);
	glColor4f(0, 0, 0, 0);   glVertex2f(W, H - vh); glVertex2f(0, H - vh);
	glEnd();

	// --- Speed lines around the draw ---
	if (t >= 1.75f && t < 2.08f)
	{
		glBlendFunc(GL_SRC_ALPHA, GL_ONE);
		float diag = sqrtf(W * W + H * H);
		float frame = floorf(t * 30.0f);
		float a = 0.55f * (1.0f - smooth01((t - 1.98f) / 0.1f));
		glLineWidth(2.0f);
		glBegin(GL_LINES);
		for (int i = 0; i < ULT_SPEED_LINES; ++i)
		{
			float ang = i * 2.399f + frame * 0.7f;
			float j = 0.5f + 0.5f * sinf(i * 12.9898f + frame * 78.233f);
			float r0 = diag * (0.26f + 0.12f * j), r1 = diag * 0.8f;
			glColor4f(0.85f, 0.95f, 1.0f, 0.0f); glVertex2f(W * 0.5f + r0 * cosf(ang), H * 0.5f + r0 * sinf(ang));
			glColor4f(0.85f, 0.95f, 1.0f, a);    glVertex2f(W * 0.5f + r1 * cosf(ang), H * 0.5f + r1 * sinf(ang));
		}
		glEnd();
		glLineWidth(1.0f);
	}

	// --- One huge cut across the whole screen while time is stopped ---
	if (t >= ULT_T_FREEZE && t < ULT_T_UNFREEZE)
	{
		glBlendFunc(GL_SRC_ALPHA, GL_ONE);
		float k = smooth01((t - ULT_T_FREEZE) / 0.07f);
		float fade = 1.0f - smooth01((t - (ULT_T_UNFREEZE - 0.15f)) / 0.15f);
		float ang = -9.0f * PI / 180.0f;
		float dx = cosf(ang), dy = sinf(ang);
		const float glow[4] = { 0.40f, 0.75f, 1.0f, 0.45f * fade };
		const float core[4] = { 1.0f, 1.0f, 1.0f, 1.0f * fade };
		ultScreenBeam(W * 0.5f, H * 0.53f, dx, dy, k * W * 0.75f, 26.0f, glow);
		ultScreenBeam(W * 0.5f, H * 0.53f, dx, dy, k * W * 0.75f, 3.5f, core);
	}

	// --- Name card ---
	if (t >= 1.0f && t < 1.82f && g_fontBig != 0)
	{
		glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
		float in = smooth01((t - 1.0f) / 0.14f), out = smooth01((t - 1.64f) / 0.14f);
		float off = (1.0f - in) * W * 0.8f - out * W * 1.1f;
		float yC = H * 0.24f, bh = 50.0f, skew = 40.0f;
		float x0 = W * 0.40f + off, x1 = W * 1.10f + off;
		glColor4f(0.02f, 0.05f, 0.10f, 0.80f);
		glBegin(GL_QUADS);
		glVertex2f(x0, yC - bh); glVertex2f(x1, yC - bh); glVertex2f(x1 + skew, yC + bh); glVertex2f(x0 + skew, yC + bh);
		glEnd();
		glColor4f(ICE_COL[0], ICE_COL[1], ICE_COL[2], 0.95f);
		glBegin(GL_QUADS);   // accent edges
		glVertex2f(x0 + skew, yC + bh); glVertex2f(x1 + skew, yC + bh); glVertex2f(x1 + skew, yC + bh + 3); glVertex2f(x0 + skew, yC + bh + 3);
		glVertex2f(x0, yC - bh - 3); glVertex2f(x1, yC - bh - 3); glVertex2f(x1, yC - bh); glVertex2f(x0, yC - bh);
		glEnd();

		int tx = (int)(x0 + skew + 30.0f);
		if (tx >= 0 && tx < (int)W)
		{
			glColor3f(ICE_COL[0], ICE_COL[1], ICE_COL[2]);
			drawText(tx + 4, (int)(yC + 26), ULT_LABEL);
			glColor3f(0.0f, 0.0f, 0.0f);
			drawTextBig(tx + 3, (int)(yC - 22), ULT_NAME);
			glColor3f(0.97f, 0.99f, 1.0f);
			drawTextBig(tx, (int)(yC - 19), ULT_NAME);
			glColor3f(0.65f, 0.80f, 0.92f);
			drawText(tx + 4, (int)(yC - 40), ULT_SUBTITLE);
		}
	}

	// --- Flash ---
	if (g_ultFlash > 0.0f)
	{
		glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
		glColor4f(0.92f, 0.97f, 1.0f, fminf(1.0f, g_ultFlash));
		ultRect(0, 0, W, H);
	}

	// --- Letterbox bars ---
	float bars = smooth01(t / 0.3f) * (1.0f - smooth01((t - 4.8f) / 0.45f));
	float barH = H * ULT_LETTERBOX * bars;
	if (barH > 0.5f)
	{
		glDisable(GL_BLEND);
		glColor3f(0.0f, 0.0f, 0.0f);
		ultRect(0, 0, W, barH);
		ultRect(0, H - barH, W, H);
	}

	glPopMatrix();
	glMatrixMode(GL_PROJECTION);
	glPopMatrix();
	glMatrixMode(GL_MODELVIEW);
	glPopAttrib();
}

//--------------------------------------------------------------------
// Rendering
//--------------------------------------------------------------------
void renderJoint(int j)
{
	const float* p = g_modelJoints[j].pivot;
	const JointRot& r = g_pose[j];
	bool highlighted = highlightTime > 0.0f && j == selectedJoint();

	glPushMatrix();
	glTranslatef(p[0], p[1], p[2]);
	glRotatef(r.rx, 1.0f, 0.0f, 0.0f);
	glRotatef(r.ry, 0.0f, 1.0f, 0.0f);
	glRotatef(r.rz, 0.0f, 0.0f, 1.0f);
	glTranslatef(-p[0], -p[1], -p[2]);

	if (highlighted && isWireframe) glColor3fv(HIGHLIGHT_COL);
	for (size_t i = 0; i < g_jointMeshes[j].size(); ++i)
	{
		int m = g_jointMeshes[j][i];
		const ModelMesh& mesh = g_modelMeshes[m];
		if (mesh.armorOnly && !hasArmor) continue;

		if (!isWireframe)
		{
			applyModelMaterial(mesh.material);
			if (highlighted) setEmission(HIGHLIGHT_EMISSION[0], HIGHLIGHT_EMISSION[1], HIGHLIGHT_EMISSION[2]);
		}

		bool clothAnim = isRunning && !isShowcase && !g_traceMode;
		if (m == M_robe && clothAnim) renderAnimatedRobe(runPhase);
		else if (m == M_cape && clothAnim) renderAnimatedCape(runPhase);
		else glCallList(g_meshLists[m]);
	}
	if (highlighted && isWireframe) glColor3fv(g_traceMode ? TRACE_WIRE_COL : WIRE_COL);

	if (j == J_hand_R && !g_traceMode) drawWeaponInHand();
	if (j == J_head && currentAction == ACT_CRY) drawTears(actionEnvelope(0.8f, 0.6f));
	if (highlighted) drawJointMarker(p);

	for (size_t i = 0; i < g_jointChildren[j].size(); ++i)
		renderJoint(g_jointChildren[j][i]);

	glPopMatrix();
}

void renderCharacter()
{
	glPushMatrix();
	glTranslatef(g_rootOffset[0], g_rootOffset[1], g_rootOffset[2]);
	for (int j = 0; j < J_COUNT; ++j)
	{
		if (g_modelJoints[j].parent < 0) renderJoint(j);
	}
	glPopMatrix();
	setClothTexture(false);
}

//--------------------------------------------------------------------
// Lighting shader
//--------------------------------------------------------------------
void initLightingShader()
{
	pglCreateShader = (PFNGLCREATESHADERPROC)wglGetProcAddress("glCreateShader");
	pglShaderSource = (PFNGLSHADERSOURCEPROC)wglGetProcAddress("glShaderSource");
	pglCompileShader = (PFNGLCOMPILESHADERPROC)wglGetProcAddress("glCompileShader");
	pglGetShaderiv = (PFNGLGETSHADERIVPROC)wglGetProcAddress("glGetShaderiv");
	pglCreateProgram = (PFNGLCREATEPROGRAMPROC)wglGetProcAddress("glCreateProgram");
	pglAttachShader = (PFNGLATTACHSHADERPROC)wglGetProcAddress("glAttachShader");
	pglLinkProgram = (PFNGLLINKPROGRAMPROC)wglGetProcAddress("glLinkProgram");
	pglGetProgramiv = (PFNGLGETPROGRAMIVPROC)wglGetProcAddress("glGetProgramiv");
	pglUseProgram = (PFNGLUSEPROGRAMPROC)wglGetProcAddress("glUseProgram");
	pglDeleteShader = (PFNGLDELETESHADERPROC)wglGetProcAddress("glDeleteShader");
	pglDeleteProgram = (PFNGLDELETEPROGRAMPROC)wglGetProcAddress("glDeleteProgram");
	pglGetUniformLocation = (PFNGLGETUNIFORMLOCATIONPROC)wglGetProcAddress("glGetUniformLocation");
	pglUniform1i = (PFNGLUNIFORM1IPROC)wglGetProcAddress("glUniform1i");
	pglUniform1f = (PFNGLUNIFORM1FPROC)wglGetProcAddress("glUniform1f");

	if (!pglCreateShader || !pglShaderSource || !pglCompileShader || !pglGetShaderiv ||
		!pglCreateProgram || !pglAttachShader || !pglLinkProgram || !pglGetProgramiv ||
		!pglUseProgram || !pglDeleteShader || !pglDeleteProgram ||
		!pglGetUniformLocation || !pglUniform1i || !pglUniform1f)
	{
		return;
	}

	const char* vsSource =
		"#version 120\n"
		"varying vec3 vViewPos;\n"
		"varying vec3 vNormal;\n"
		"varying vec3 vWorldUp;\n"
		"varying vec2 vTex;\n"
		"void main() {\n"
		"    vec4 viewPos = gl_ModelViewMatrix * gl_Vertex;\n"
		"    vViewPos = viewPos.xyz;\n"
		"    vNormal = normalize(gl_NormalMatrix * gl_Normal);\n"
		"    vWorldUp = normalize(gl_NormalMatrix * vec3(0.0, 1.0, 0.0));\n"
		"    vTex = vec2(dot(gl_ObjectPlaneS[0], gl_Vertex), dot(gl_ObjectPlaneT[0], gl_Vertex));\n"
		"    gl_Position = ftransform();\n"
		"}\n";

	const char* fsSource =
		"#version 120\n"
		"varying vec3 vViewPos;\n"
		"varying vec3 vNormal;\n"
		"varying vec3 vWorldUp;\n"
		"varying vec2 vTex;\n"
		"uniform sampler2D uTex;\n"
		"uniform int uUseTex;\n"
		"uniform float uHemi;\n"
		"uniform float uRim;\n"
		"vec3 evalLight(int idx, vec3 N, vec3 V, vec3 ambMat, vec3 diffMat, vec3 specMat, float shininess) {\n"
		"    vec3 L = normalize(gl_LightSource[idx].position.xyz);\n"
		"    vec3 H = normalize(L + V);\n"
		"    float NdotL = dot(N, L);\n"
		"    float wrapDiff = max((NdotL + 0.25) / 1.25, 0.0);\n"
		"    float directDiff = max(NdotL, 0.0);\n"
		"    float diffFactor = mix(wrapDiff, directDiff, 0.65);\n"
		"    float specFactor = 0.0;\n"
		"    if (NdotL > 0.0) {\n"
		"        specFactor = pow(max(dot(N, H), 0.0), max(shininess, 1.0));\n"
		"    }\n"
		"    vec3 ambient = gl_LightSource[idx].ambient.rgb * ambMat;\n"
		"    vec3 diffuse = gl_LightSource[idx].diffuse.rgb * diffMat * diffFactor;\n"
		"    vec3 specular = gl_LightSource[idx].specular.rgb * specMat * specFactor;\n"
		"    return ambient + diffuse + specular;\n"
		"}\n"
		"void main() {\n"
		"    vec3 N = normalize(vNormal);\n"
		"    if (!gl_FrontFacing) N = -N;\n"
		"    vec3 V = normalize(-vViewPos);\n"
		"    vec3 ambMat = gl_FrontMaterial.ambient.rgb;\n"
		"    vec3 diffMat = gl_FrontMaterial.diffuse.rgb;\n"
		"    vec3 specMat = gl_FrontMaterial.specular.rgb;\n"
		"    float shininess = gl_FrontMaterial.shininess;\n"
		"    if (uUseTex == 1) {\n"
		"        vec3 t = texture2D(uTex, vTex).rgb;\n"
		"        ambMat *= t;\n"
		"        diffMat *= t;\n"
		"    }\n"
		"    float hemi = 0.5 + 0.5 * dot(N, normalize(vWorldUp));\n"
		"    vec3 hemiColor = mix(vec3(0.16, 0.14, 0.13), vec3(0.28, 0.31, 0.36), hemi) * ambMat * 1.4 * uHemi;\n"
		"    vec3 color = hemiColor;\n"
		"    color += evalLight(0, N, V, ambMat, diffMat, specMat, shininess);\n"
		"    color += evalLight(1, N, V, ambMat, diffMat, specMat, shininess);\n"
		"    color += evalLight(2, N, V, ambMat, diffMat, specMat, shininess);\n"
		"    float fresnel = pow(1.0 - max(dot(N, V), 0.0), 3.0);\n"
		"    color += fresnel * mix(diffMat * 0.18, specMat * 0.45, 0.5) * uRim;\n"
		"    color += gl_FrontMaterial.emission.rgb;\n"
		"    color = color / (1.0 + color * 0.22);\n"
		"    gl_FragColor = vec4(color, 1.0);\n"
		"}\n";

	GLuint vs = pglCreateShader(GL_VERTEX_SHADER);
	pglShaderSource(vs, 1, &vsSource, NULL);
	pglCompileShader(vs);
	GLint vsOk = 0;
	pglGetShaderiv(vs, GL_COMPILE_STATUS, &vsOk);

	GLuint fs = pglCreateShader(GL_FRAGMENT_SHADER);
	pglShaderSource(fs, 1, &fsSource, NULL);
	pglCompileShader(fs);
	GLint fsOk = 0;
	pglGetShaderiv(fs, GL_COMPILE_STATUS, &fsOk);

	if (!vsOk || !fsOk)
	{
		pglDeleteShader(vs);
		pglDeleteShader(fs);
		return;
	}

	lightingProgram = pglCreateProgram();
	pglAttachShader(lightingProgram, vs);
	pglAttachShader(lightingProgram, fs);
	pglLinkProgram(lightingProgram);

	GLint linkOk = 0;
	pglGetProgramiv(lightingProgram, GL_LINK_STATUS, &linkOk);
	pglDeleteShader(vs);
	pglDeleteShader(fs);

	if (!linkOk)
	{
		pglDeleteProgram(lightingProgram);
		lightingProgram = 0;
		return;
	}

	locUseTex = pglGetUniformLocation(lightingProgram, "uUseTex");
	locTex = pglGetUniformLocation(lightingProgram, "uTex");
	locHemi = pglGetUniformLocation(lightingProgram, "uHemi");
	locRim = pglGetUniformLocation(lightingProgram, "uRim");
}

void setLight(GLenum light, const GLfloat amb[4], const GLfloat dif[4], const GLfloat spe[4])
{
	glLightfv(light, GL_AMBIENT, amb);
	glLightfv(light, GL_DIFFUSE, dif);
	glLightfv(light, GL_SPECULAR, spe);
}

void applyLightingMode()
{
	const GLfloat zero[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
	GLfloat sceneAmbient[4] = { 0.2f, 0.2f, 0.2f, 1.0f };

	if (lightMode == LIGHT_ON)
	{
		GLfloat keyA[] = { 0.18f, 0.18f, 0.20f, 1.0f }, keyD[] = { 0.85f, 0.82f, 0.78f, 1.0f }, keyS[] = { 0.90f, 0.88f, 0.85f, 1.0f };
		GLfloat fillA[] = { 0.05f, 0.06f, 0.08f, 1.0f }, fillD[] = { 0.32f, 0.38f, 0.48f, 1.0f }, fillS[] = { 0.20f, 0.25f, 0.32f, 1.0f };
		GLfloat rimA[] = { 0.02f, 0.02f, 0.02f, 1.0f }, rimD[] = { 0.35f, 0.38f, 0.44f, 1.0f }, rimS[] = { 0.45f, 0.48f, 0.55f, 1.0f };
		setLight(GL_LIGHT0, keyA, keyD, keyS);
		setLight(GL_LIGHT1, fillA, fillD, fillS);
		setLight(GL_LIGHT2, rimA, rimD, rimS);
		g_hemiScale = 1.0f; g_rimScale = 1.0f;
		glClearColor(0.15f, 0.15f, 0.18f, 1.0f);
	}
	else if (lightMode == LIGHT_OFF)
	{
		setLight(GL_LIGHT0, zero, zero, zero);
		setLight(GL_LIGHT1, zero, zero, zero);
		setLight(GL_LIGHT2, zero, zero, zero);
		g_hemiScale = 1.0f; g_rimScale = 0.3f;
		glClearColor(0.09f, 0.09f, 0.11f, 1.0f);
	}
	else if (lightMode == LIGHT_FULL_OFF)
	{
		setLight(GL_LIGHT0, zero, zero, zero);
		setLight(GL_LIGHT1, zero, zero, zero);
		setLight(GL_LIGHT2, zero, zero, zero);
		sceneAmbient[0] = sceneAmbient[1] = sceneAmbient[2] = 0.0f;
		g_hemiScale = 0.0f; g_rimScale = 0.0f;
		glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
	}
	else
	{
		GLfloat keyA[] = { 0.03f, 0.04f, 0.07f, 1.0f }, keyD[] = { 0.22f, 0.28f, 0.45f, 1.0f }, keyS[] = { 0.30f, 0.35f, 0.50f, 1.0f };
		GLfloat fillA[] = { 0.01f, 0.01f, 0.02f, 1.0f }, fillD[] = { 0.05f, 0.06f, 0.10f, 1.0f }, fillS[] = { 0.05f, 0.06f, 0.10f, 1.0f };
		GLfloat rimA[] = { 0.01f, 0.01f, 0.02f, 1.0f }, rimD[] = { 0.25f, 0.32f, 0.55f, 1.0f }, rimS[] = { 0.40f, 0.45f, 0.65f, 1.0f };
		setLight(GL_LIGHT0, keyA, keyD, keyS);
		setLight(GL_LIGHT1, fillA, fillD, fillS);
		setLight(GL_LIGHT2, rimA, rimD, rimS);
		sceneAmbient[0] = 0.04f; sceneAmbient[1] = 0.05f; sceneAmbient[2] = 0.09f;
		g_hemiScale = 0.35f; g_rimScale = 0.8f;
		glClearColor(0.02f, 0.03f, 0.07f, 1.0f);
	}
	glLightModelfv(GL_LIGHT_MODEL_AMBIENT, sceneAmbient);
}

void initFont(HDC hdc)
{
	HFONT font = CreateFontA(-HUD_FONT_SIZE, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, ANSI_CHARSET,
		OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, FF_DONTCARE | DEFAULT_PITCH, HUD_FONT);
	HGDIOBJ old = SelectObject(hdc, font);
	g_fontBase = glGenLists(96);
	wglUseFontBitmapsA(hdc, 32, 96, g_fontBase);
	SelectObject(hdc, old);
	DeleteObject(font);

	HFONT big = CreateFontA(-TITLE_FONT_SIZE, 0, 0, 0, FW_HEAVY, TRUE, FALSE, FALSE, ANSI_CHARSET,
		OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, FF_DONTCARE | DEFAULT_PITCH, TITLE_FONT);
	old = SelectObject(hdc, big);
	g_fontBig = glGenLists(96);
	wglUseFontBitmapsA(hdc, 32, 96, g_fontBig);
	SelectObject(hdc, old);
	DeleteObject(big);
}

void drawText(int x, int y, const char* text)
{
	glRasterPos2i(x, y);
	glListBase(g_fontBase - 32);
	glCallLists((GLsizei)strlen(text), GL_UNSIGNED_BYTE, text);
}

void drawTextShadow(int x, int y, const char* text, float r, float g, float b)
{
	glColor3f(0.0f, 0.0f, 0.0f);
	drawText(x + 1, y - 1, text);
	glColor3f(r, g, b);
	drawText(x, y, text);
}

void drawHud()
{
	if (!showHud || g_fontBase == 0 || g_ultActive) return;   // cinematic: no HUD during the ultimate

	glPushAttrib(GL_ENABLE_BIT | GL_CURRENT_BIT | GL_POLYGON_BIT);
	glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
	glDisable(GL_LIGHTING);
	glDisable(GL_DEPTH_TEST);
	glDisable(GL_TEXTURE_2D);
	glDisable(GL_TEXTURE_GEN_S);
	glDisable(GL_TEXTURE_GEN_T);

	glMatrixMode(GL_PROJECTION);
	glPushMatrix();
	glLoadIdentity();
	glOrtho(0.0, g_winW, 0.0, g_winH, -1.0, 1.0);
	glMatrixMode(GL_MODELVIEW);
	glPushMatrix();
	glLoadIdentity();

	int j = selectedJoint();
	float lo, hi;
	axisLimits(j, selectedAxis, lo, hi);
	float angle = axisValue(g_pose[j], selectedAxis);

	char line[256];
	int y = g_winH - 22;
	sprintf_s(line, "Joint %d/%d: %s   Axis: %s   Angle: %.0f  (limit %.0f to %.0f)",
		selectedJointIdx + 1, J_COUNT, g_modelJoints[j].name, AXIS_NAMES[selectedAxis], angle, lo, hi);
	drawTextShadow(12, y, line, HUD_TITLE_COL[0], HUD_TITLE_COL[1], HUD_TITLE_COL[2]);
	y -= HUD_LINE_HEIGHT;
	sprintf_s(line, "Weapon: %s   Projectile: %s   Outfit: %s%s   Hands: %s",
		WEAPON_NAMES[weaponMode], PROJECTILE_NAMES[projectileType], OUTFIT_NAMES[outfitMode],
		(outfitMode > 0 && !g_outfitFromFile[outfitMode - 1]) ? " (built-in)" : "", HAND_NAMES[handPoseMode]);
	drawTextShadow(12, y, line, HUD_TEXT_COL[0], HUD_TEXT_COL[1], HUD_TEXT_COL[2]);
	y -= HUD_LINE_HEIGHT;
	sprintf_s(line, "Lighting: %s   Projection: %s   Zoom: %.1f   Run: %s   Armor: %s",
		LIGHT_MODE_NAMES[lightMode], isOrtho ? "Orthographic (glOrtho)" : "Perspective (glFrustum)", camZ,
		isRunning ? "on" : "off", hasArmor ? "on" : "off");
	drawTextShadow(12, y, line, HUD_TEXT_COL[0], HUD_TEXT_COL[1], HUD_TEXT_COL[2]);
	y -= HUD_LINE_HEIGHT;
	sprintf_s(line, "Skybox: %s   Floor: %s",
		g_skyFromFile ? "textures/skybox" : "built-in", g_floorFromFile ? FLOOR_TEXTURE_FILE : "built-in");
	drawTextShadow(12, y, line, HUD_TEXT_COL[0], HUD_TEXT_COL[1], HUD_TEXT_COL[2]);
	y -= HUD_LINE_HEIGHT;
	if (currentAction != ACT_NONE)
	{
		sprintf_s(line, "Action: %s", ACTION_NAMES[currentAction]);
		drawTextShadow(12, y, line, HUD_ACTION_COL[0], HUD_ACTION_COL[1], HUD_ACTION_COL[2]);
		y -= HUD_LINE_HEIGHT;
	}
	if (isShowcase)
	{
		sprintf_s(line, "Showcase: %s", SHOWCASE_NAMES[showcaseStage()]);
		drawTextShadow(12, y, line, HUD_ACTION_COL[0], HUD_ACTION_COL[1], HUD_ACTION_COL[2]);
		y -= HUD_LINE_HEIGHT;
	}
	if (g_traceMode)
	{
		drawTextShadow(12, y, "TRACE MODE (F to exit): T-pose, no floor, wireframe", HUD_ACTION_COL[0], HUD_ACTION_COL[1], HUD_ACTION_COL[2]);
		y -= HUD_LINE_HEIGHT;
		drawTextShadow(12, y, g_traceHiddenLines ? "W: show hidden edges (currently hidden)" : "W: hide hidden edges (currently shown)",
			HUD_ACTION_COL[0], HUD_ACTION_COL[1], HUD_ACTION_COL[2]);
	}
	drawTextShadow(12, 12, "Controls: see Controls.txt   |   H: hide HUD", HUD_FOOTER_COL[0], HUD_FOOTER_COL[1], HUD_FOOTER_COL[2]);

	glPopMatrix();
	glMatrixMode(GL_PROJECTION);
	glPopMatrix();
	glMatrixMode(GL_MODELVIEW);
	glPopAttrib();
}

//--------------------------------------------------------------------
// Window
//--------------------------------------------------------------------
void zoomCamera(float amount)
{
	camZ = clampf(camZ + amount, CAM_MIN_Z, CAM_MAX_Z);
}

void resetCamera()
{
	rotX = 0.0f;
	rotY = 0.0f;
	camZ = CAM_START_Z;
}

void toggleTraceMode()
{
	g_traceMode = !g_traceMode;
	if (g_traceMode)
	{
		g_traceSavedWireframe = isWireframe;
		isWireframe = true;
		currentAction = ACT_NONE;   // stop any nod/bow/attack so nothing extra is drawn
		resetCamera();              // start from a straight front view
	}
	else
	{
		isWireframe = g_traceSavedWireframe;
	}
}

void selectJoint(int idx)
{
	selectedJointIdx = (idx % J_COUNT + J_COUNT) % J_COUNT;
	highlightTime = HIGHLIGHT_DURATION;
}

void jumpJointGroup(int dir)
{
	int group = 0;
	for (int g = 0; g < JOINT_GROUP_COUNT; ++g)
		if (selectedJointIdx >= JOINT_GROUP_START[g]) group = g;
	group = ((group + dir) % JOINT_GROUP_COUNT + JOINT_GROUP_COUNT) % JOINT_GROUP_COUNT;
	selectJoint(JOINT_GROUP_START[group]);
}

LRESULT WINAPI WindowProcedure(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
	switch (msg)
	{
	case WM_DESTROY:
		PostQuitMessage(0);
		break;

	case WM_KEYDOWN:
		if (g_ultActive && wParam != VK_ESCAPE) break;   // input is locked while the ultimate plays
		// Trace mode keeps the model frozen: ignore keys that start an animation or effect
		if (g_traceMode && (wParam == 'U' || wParam == 'E' || (wParam >= '5' && wParam <= '9') || wParam == '0')) break;
		switch (wParam)
		{
		case VK_ESCAPE: PostQuitMessage(0); break;
		case 'F':       toggleTraceMode(); break;
		case 'U':       startUlt(); break;
		case VK_UP:     selectJoint(selectedJointIdx - 1); break;
		case VK_DOWN:   selectJoint(selectedJointIdx + 1); break;
		case VK_PRIOR:  jumpJointGroup(-1); break;
		case VK_NEXT:   jumpJointGroup(1); break;
		case VK_TAB:    selectedAxis = (selectedAxis + 1) % 3; highlightTime = HIGHLIGHT_DURATION; break;
		case VK_BACK:
		{
			int j = selectedJoint();
			g_manual[j].rx = g_manual[j].ry = g_manual[j].rz = 0.0f;
			highlightTime = HIGHLIGHT_DURATION;
			break;
		}
		case 'R':        resetManualPose(); break;
		case VK_NUMPAD4: rotY -= CAM_KEY_STEP; break;
		case VK_NUMPAD6: rotY += CAM_KEY_STEP; break;
		case VK_NUMPAD8: rotX -= CAM_KEY_STEP; break;
		case VK_NUMPAD2: rotX += CAM_KEY_STEP; break;
		case 'I':        zoomCamera(-CAM_ZOOM_STEP); break;
		case 'O':        zoomCamera(CAM_ZOOM_STEP); break;
		case 'C':        resetCamera(); break;
		case 'P':        isOrtho = !isOrtho; break;
		case 'W':
			if (g_traceMode) g_traceHiddenLines = !g_traceHiddenLines;   // trace mode: show/hide back edges
			else isWireframe = !isWireframe;
			break;
		case 'L':        lightMode = (lightMode + 1) % LIGHT_MODE_COUNT; applyLightingMode(); break;
		case 'H':        showHud = !showHud; break;
		case 'T':        outfitMode = (outfitMode + 1) % OUTFIT_COUNT; break;
		case 'Q':        projectileType = (projectileType + 1) % PROJ_COUNT; break;
		case 'E':        startCast(); break;
		case '1':
			isRunning = !isRunning;
			if (!isRunning) runPhase = 0.0f;
			if (isRunning) isShowcase = false;
			break;
		case '2': hasArmor = !hasArmor; break;
		case '3': weaponMode = (weaponMode + 1) % 3; break;
		case '4': handPoseMode = (handPoseMode + 1) % 3; break;
		case '5':
			isShowcase = !isShowcase;
			showcaseTime = 0.0f;
			if (isShowcase) { isRunning = false; runPhase = 0.0f; currentAction = ACT_NONE; }
			break;
		case '6': startAction(ACT_NOD); break;
		case '7': startAction(ACT_SHAKE); break;
		case '8': startAction(ACT_CRY); break;
		case '9': startAction(ACT_BOW); break;
		case '0': startAction(ACT_WAVE); break;
		}
		break;

	case WM_LBUTTONDOWN:
		if (!g_ultActive && !g_traceMode) startAttack();
		break;

	case WM_MOUSEWHEEL:
		zoomCamera(GET_WHEEL_DELTA_WPARAM(wParam) > 0 ? -CAM_ZOOM_STEP : CAM_ZOOM_STEP);
		break;

	case WM_RBUTTONDOWN:
		isRightDragging = true;
		lastMouseX = (short)LOWORD(lParam);
		lastMouseY = (short)HIWORD(lParam);
		SetCapture(hWnd);
		break;

	case WM_MOUSEMOVE:
		if (isRightDragging)
		{
			int mouseX = (short)LOWORD(lParam);
			int mouseY = (short)HIWORD(lParam);

			rotY += (mouseX - lastMouseX) * MOUSE_SENS;
			rotX += (mouseY - lastMouseY) * MOUSE_SENS;

			lastMouseX = mouseX;
			lastMouseY = mouseY;
		}
		break;

	case WM_RBUTTONUP:
		if (isRightDragging)
		{
			isRightDragging = false;
			ReleaseCapture();
		}
		break;

	case WM_CAPTURECHANGED:
		isRightDragging = false;
		break;

	case WM_SIZE:
	{
		g_winW = LOWORD(lParam);
		g_winH = HIWORD(lParam);
		if (g_winW == 0) g_winW = 1;
		if (g_winH == 0) g_winH = 1;
		glViewport(0, 0, g_winW, g_winH);
		break;
	}

	default:
		break;
	}

	return DefWindowProcA(hWnd, msg, wParam, lParam);
}
//--------------------------------------------------------------------

bool initPixelFormat(HDC hdc)
{
	PIXELFORMATDESCRIPTOR pfd;
	ZeroMemory(&pfd, sizeof(PIXELFORMATDESCRIPTOR));

	pfd.cAlphaBits = 8;
	pfd.cColorBits = 32;
	pfd.cDepthBits = 24;
	pfd.cStencilBits = 0;

	pfd.dwFlags = PFD_DOUBLEBUFFER | PFD_SUPPORT_OPENGL | PFD_DRAW_TO_WINDOW;

	pfd.iLayerType = PFD_MAIN_PLANE;
	pfd.iPixelType = PFD_TYPE_RGBA;
	pfd.nSize = sizeof(PIXELFORMATDESCRIPTOR);
	pfd.nVersion = 1;

	int n = ChoosePixelFormat(hdc, &pfd);
	return SetPixelFormat(hdc, n, &pfd) ? true : false;
}
//--------------------------------------------------------------------

void applyProjection()
{
	glMatrixMode(GL_PROJECTION);
	glLoadIdentity();
	double aspect = (double)g_winW / (double)g_winH;
	double fov = g_ultActive ? (double)g_ultCam.fov : FOV_Y;
	double halfFov = fov * 0.5 * PI / 180.0;
	if (isOrtho && !g_ultActive)   // the ultimate always uses perspective
	{
		double halfH = camZ * tan(halfFov);
		glOrtho(-halfH * aspect, halfH * aspect, -halfH, halfH, -FAR_PLANE, FAR_PLANE);
	}
	else
	{
		double top = NEAR_PLANE * tan(halfFov);
		glFrustum(-top * aspect, top * aspect, -top, top, NEAR_PLANE, FAR_PLANE);
	}
	glMatrixMode(GL_MODELVIEW);
}

void initGL(HDC hdc)
{
	glClearColor(0.15f, 0.15f, 0.18f, 1.0f);
	glEnable(GL_DEPTH_TEST);
	glEnable(GL_NORMALIZE);   // the sword blade uses glScalef
	glShadeModel(GL_SMOOTH);

	glEnable(GL_LIGHTING);
	glEnable(GL_LIGHT0);
	glEnable(GL_LIGHT1);
	glEnable(GL_LIGHT2);
	glDisable(GL_COLOR_MATERIAL);
	glLightModeli(GL_LIGHT_MODEL_TWO_SIDE, GL_TRUE);   // GLU disks are single-sided

	glMatrixMode(GL_MODELVIEW);
	glLoadIdentity();
	glLightfv(GL_LIGHT0, GL_POSITION, KEY_LIGHT_POS);
	glLightfv(GL_LIGHT1, GL_POSITION, FILL_LIGHT_POS);
	glLightfv(GL_LIGHT2, GL_POSITION, RIM_LIGHT_POS);
	applyLightingMode();

	initLightingShader();
	buildModel();
	initJointLimits();
	resetManualPose();
	loadOutfitTextures();
	loadEnvironmentTextures();
	initFont(hdc);

	g_quadric = gluNewQuadric();
	gluQuadricNormals(g_quadric, GLU_SMOOTH);
	gluQuadricDrawStyle(g_quadric, GLU_FILL);
	gluQuadricOrientation(g_quadric, GLU_OUTSIDE);

	applyProjection();
}
//--------------------------------------------------------------------

void display()
{
	if (g_traceMode)
	{
		// White paper-like background; the lighting mode's own clear colour is restored after
		GLfloat prevClear[4];
		glGetFloatv(GL_COLOR_CLEAR_VALUE, prevClear);
		glClearColor(TRACE_BG_COL[0], TRACE_BG_COL[1], TRACE_BG_COL[2], 1.0f);
		glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
		glClearColor(prevClear[0], prevClear[1], prevClear[2], prevClear[3]);
	}
	else glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
	if (g_ultActive) computeUltCamera();
	applyProjection();
	glLoadIdentity();

	if (g_ultActive)
	{
		const UltCam& c = g_ultCam;
		gluLookAt(c.eye[0], c.eye[1], c.eye[2], c.tgt[0], c.tgt[1], c.tgt[2], c.up[0], c.up[1], c.up[2]);
	}
	else
	{
		gluLookAt(0.0, CAM_EYE_Y, camZ,   // eye
			0.0, CAM_TARGET_Y, 0.0,       // target
			0.0, 1.0, 0.0);          // up

		glRotatef(rotX, 1.0f, 0.0f, 0.0f);
		glRotatef(rotY, 0.0f, 1.0f, 0.0f);
	}
	glGetFloatv(GL_MODELVIEW_MATRIX, g_viewMatrix);

	if (!isWireframe) drawSkybox();
	if (!g_traceMode) drawFloor();

	g_shaderActive = false;
	if (isWireframe)
	{
		glPolygonMode(GL_FRONT_AND_BACK, GL_LINE);
		if (lightingProgram != 0) pglUseProgram(0);
		glDisable(GL_LIGHTING);
		glDisable(GL_TEXTURE_2D);
		glColor3fv(g_traceMode ? TRACE_WIRE_COL : WIRE_COL);
	}
	else
	{
		glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
		glEnable(GL_LIGHTING);
		if (lightingProgram != 0)
		{
			pglUseProgram(lightingProgram);
			g_shaderActive = true;
			if (locTex >= 0) pglUniform1i(locTex, 0);
			if (locUseTex >= 0) pglUniform1i(locUseTex, 0);
			if (locHemi >= 0) pglUniform1f(locHemi, g_hemiScale);
			if (locRim >= 0) pglUniform1f(locRim, g_rimScale);
		}
	}

	if (g_traceMode && g_traceHiddenLines)
	{
		// Hidden-line removal: first lay down the model's solid surfaces into the depth buffer
		// only (colour writes off, so the paper stays white), pushed slightly away from the camera.
		// The wireframe pass then fails the depth test wherever an edge sits behind a surface,
		// so only the edges of the side facing you are drawn.
		glPushAttrib(GL_POLYGON_BIT | GL_COLOR_BUFFER_BIT);
		glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
		glEnable(GL_POLYGON_OFFSET_FILL);
		glPolygonOffset(1.0f, 1.0f);
		glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
		renderCharacter();
		glPopAttrib();
		glColor3fv(TRACE_WIRE_COL);
	}

	renderCharacter();

	if (lightingProgram != 0) pglUseProgram(0);
	g_shaderActive = false;

	if (g_ultActive) ultRecordTrail();
	else recordTrail();
	if (!g_traceMode) drawEffects();
	drawUltEffects();
	drawUltOverlay();
	drawHud();
}
//--------------------------------------------------------------------

void stepFrame(float dt)
{
	// During the ultimate's hit-stop the world runs in slow motion; the ult's own clock does not
	float worldDt = dt * ultTimeScale();
	updateUlt(dt, worldDt);

	idleTime += worldDt;
	if (isRunning)
	{
		runPhase += worldDt * RUN_SPEED;
		if (runPhase > 2.0f * PI) runPhase -= 2.0f * PI;
	}
	if (isShowcase) showcaseTime += worldDt;

	if (currentAction != ACT_NONE)
	{
		actionTime += worldDt;
		if (currentAction == ACT_CAST && !castFired && actionTime >= CAST_FIRE_POINT * ACTION_DURATION[ACT_CAST])
		{
			spawnProjectile();
			castFired = true;
		}
		if (actionTime >= ACTION_DURATION[currentAction]) currentAction = ACT_NONE;
	}

	if (highlightTime > 0.0f) highlightTime -= dt;

	if (GetForegroundWindow() == g_hWnd && !g_ultActive)
	{
		float dir = 0.0f;
		if (GetAsyncKeyState(VK_LEFT) & 0x8000) dir -= 1.0f;
		if (GetAsyncKeyState(VK_RIGHT) & 0x8000) dir += 1.0f;
		if (dir != 0.0f) rotateSelectedJoint(dir * JOINT_SPEED * dt);
	}

	updateProjectiles(worldDt);
	updatePose(worldDt);
}

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE, LPSTR, int nCmdShow)
{
	Gdiplus::GdiplusStartupInput gdiplusInput;
	ULONG_PTR gdiplusToken = 0;
	Gdiplus::GdiplusStartup(&gdiplusToken, &gdiplusInput, NULL);

	WNDCLASSEXA wc;
	ZeroMemory(&wc, sizeof(WNDCLASSEXA));

	wc.cbSize = sizeof(WNDCLASSEXA);
	wc.hInstance = GetModuleHandle(NULL);
	wc.lpfnWndProc = WindowProcedure;
	wc.lpszClassName = WINDOW_TITLE;
	wc.style = CS_HREDRAW | CS_VREDRAW;
	wc.hCursor = LoadCursor(NULL, IDC_ARROW);

	if (!RegisterClassExA(&wc)) return false;

	HWND hWnd = CreateWindowA(WINDOW_TITLE, WINDOW_TITLE, WS_OVERLAPPEDWINDOW,
		CW_USEDEFAULT, CW_USEDEFAULT, WINDOW_W, WINDOW_H,
		NULL, NULL, wc.hInstance, NULL);
	g_hWnd = hWnd;

	HDC hdc = GetDC(hWnd);
	initPixelFormat(hdc);
	HGLRC hglrc = wglCreateContext(hdc);
	if (!wglMakeCurrent(hdc, hglrc)) return false;

	RECT rc;
	GetClientRect(hWnd, &rc);
	g_winW = rc.right > 0 ? rc.right : 1;
	g_winH = rc.bottom > 0 ? rc.bottom : 1;
	glViewport(0, 0, g_winW, g_winH);

	initGL(hdc);

	ShowWindow(hWnd, nCmdShow);

	MSG msg;
	ZeroMemory(&msg, sizeof(msg));

	LARGE_INTEGER freq, prevTime, currTime;
	QueryPerformanceFrequency(&freq);
	QueryPerformanceCounter(&prevTime);

	while (true)
	{
		if (PeekMessage(&msg, NULL, 0, 0, PM_REMOVE))
		{
			if (msg.message == WM_QUIT) break;
			TranslateMessage(&msg);
			DispatchMessage(&msg);
		}

		QueryPerformanceCounter(&currTime);
		float dt = (float)(currTime.QuadPart - prevTime.QuadPart) / (float)freq.QuadPart;
		prevTime = currTime;
		if (dt > MAX_FRAME_DT) dt = MAX_FRAME_DT;

		stepFrame(dt);
		display();
		SwapBuffers(hdc);
	}

	if (g_quadric) gluDeleteQuadric(g_quadric);
	if (lightingProgram != 0) pglDeleteProgram(lightingProgram);
	glDeleteTextures(4, g_outfitTex);
	if (g_fontBase) glDeleteLists(g_fontBase, 96);

	wglMakeCurrent(NULL, NULL);
	wglDeleteContext(hglrc);
	ReleaseDC(hWnd, hdc);
	UnregisterClassA(WINDOW_TITLE, wc.hInstance);

	Gdiplus::GdiplusShutdown(gdiplusToken);
	return true;
}
//--------------------------------------------------------------------
