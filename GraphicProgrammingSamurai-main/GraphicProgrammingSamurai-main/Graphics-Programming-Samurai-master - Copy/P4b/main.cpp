#include <Windows.h>
#include <gl/GL.h>
#include <gl/GLU.h>
#include <cmath>
#include <cstdio>
#include <vector>
#include "blender_model.h"   // Must be included AFTER <Windows.h> and <gl/GL.h>

#pragma comment (lib, "OpenGL32.lib")
#pragma comment (lib, "GLU32.lib")

#define WINDOW_TITLE "OpenGL Window"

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

GLuint lightingProgram = 0;

const float PI = 3.14159265f;

//--------------------------------------------------------------------
// Camera / input state
//--------------------------------------------------------------------
float rotX = 0.0f;
float rotY = 0.0f;
bool isWireframe = false;
float camZ = 10.0f;

const float zoomStep = 0.5f;
const float minCamZ = 1.5f;
const float maxCamZ = 50.0f;

bool isRightDragging = false;
int lastMouseX = 0;
int lastMouseY = 0;
const float mouseSensitivity = 0.4f;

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

HWND g_hWnd = NULL;

//--------------------------------------------------------------------
// Skeleton pose
//
// Every joint in blender_model.h can rotate on all three axes about its
// pivot. Angles are in degrees, applied as  X (pitch), then Y (yaw/twist),
// then Z (roll).  The character faces -Z, +X is the character's RIGHT.
//--------------------------------------------------------------------
struct JointRot { float rx, ry, rz; };

JointRot g_pose[J_COUNT];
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

void setJoint(int j, float rx, float ry, float rz)
{
	g_pose[j].rx = rx;
	g_pose[j].ry = ry;
	g_pose[j].rz = rz;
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

void applyModelMaterial(int modelMaterial)
{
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
const float GRIP_CENTER[3] = { 1.54f, -1.83f, 0.10f };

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

void drawStaff(float ringSwing)
{
	const float shaftBottom = -2.30f;
	const float shaftTop = 2.50f;
	const float loopRadius = 0.42f;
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
	if (weaponMode == 0 || !g_quadric) return;

	glPushMatrix();
	glTranslatef(GRIP_CENTER[0], GRIP_CENTER[1], GRIP_CENTER[2]);
	glRotatef(180.0f, 0.0f, 1.0f, 0.0f);   // weapon +Z -> character forward (-Z)
	glRotatef(-12.0f, 1.0f, 0.0f, 0.0f);   // tilt the tip up a little

	if (weaponMode == 1)
	{
		drawSword();
	}
	else
	{
		float swing = isRunning ? 25.0f * sinf(2.0f * runPhase) : 6.0f * sinf(idleTime * 2.0f);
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
	float breathe = sinf(idleTime * 1.6f);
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
const float SHOWCASE_STAGE_TIME = 4.0f;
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
		const float thighLen = 1.26f;  // hip pivot -> knee pivot
		const float shinLen = 1.78f;   // knee pivot -> ankle pivot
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

void updatePose(float dt)
{
	for (int j = 0; j < J_COUNT; ++j) setJoint(j, 0.0f, 0.0f, 0.0f);
	g_rootOffset[0] = g_rootOffset[1] = g_rootOffset[2] = 0.0f;

	HandShape target[2] = { HAND_RELAXED, HAND_RELAXED };
	if (isShowcase)     poseShowcase(target);
	else if (isRunning) poseRunning(target);
	else                poseIdle(target);

	if (weaponMode != 0) target[1] = HAND_GRIP;   // right hand holds the weapon

	// Ease the hands toward their target shape
	float k = 1.0f - expf(-dt * 12.0f);
	for (int side = 0; side < 2; ++side)
	{
		g_handCurrent[side] = lerpHand(g_handCurrent[side], target[side], k);
		applyHand(side, g_handCurrent[side]);
	}
}

//--------------------------------------------------------------------
// Rendering
//--------------------------------------------------------------------
void renderJoint(int j)
{
	const float* p = g_modelJoints[j].pivot;
	const JointRot& r = g_pose[j];

	glPushMatrix();
	glTranslatef(p[0], p[1], p[2]);
	glRotatef(r.rx, 1.0f, 0.0f, 0.0f);
	glRotatef(r.ry, 0.0f, 1.0f, 0.0f);
	glRotatef(r.rz, 0.0f, 0.0f, 1.0f);
	glTranslatef(-p[0], -p[1], -p[2]);

	for (size_t i = 0; i < g_jointMeshes[j].size(); ++i)
	{
		int m = g_jointMeshes[j][i];
		const ModelMesh& mesh = g_modelMeshes[m];
		if (mesh.armorOnly && !hasArmor) continue;

		if (!isWireframe) applyModelMaterial(mesh.material);

		if (m == M_robe && isRunning && !isShowcase) renderAnimatedRobe(runPhase);
		else if (m == M_cape && isRunning && !isShowcase) renderAnimatedCape(runPhase);
		else glCallList(g_meshLists[m]);
	}

	if (j == J_hand_R) drawWeaponInHand();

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

	if (!pglCreateShader || !pglShaderSource || !pglCompileShader || !pglGetShaderiv ||
		!pglCreateProgram || !pglAttachShader || !pglLinkProgram || !pglGetProgramiv ||
		!pglUseProgram || !pglDeleteShader || !pglDeleteProgram)
	{
		return;
	}

	const char* vsSource =
		"#version 120\n"
		"varying vec3 vViewPos;\n"
		"varying vec3 vNormal;\n"
		"varying vec3 vWorldUp;\n"
		"void main() {\n"
		"    vec4 viewPos = gl_ModelViewMatrix * gl_Vertex;\n"
		"    vViewPos = viewPos.xyz;\n"
		"    vNormal = normalize(gl_NormalMatrix * gl_Normal);\n"
		"    vWorldUp = normalize(gl_NormalMatrix * vec3(0.0, 1.0, 0.0));\n"
		"    gl_Position = ftransform();\n"
		"}\n";

	const char* fsSource =
		"#version 120\n"
		"varying vec3 vViewPos;\n"
		"varying vec3 vNormal;\n"
		"varying vec3 vWorldUp;\n"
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
		"    float hemi = 0.5 + 0.5 * dot(N, normalize(vWorldUp));\n"
		"    vec3 hemiColor = mix(vec3(0.16, 0.14, 0.13), vec3(0.28, 0.31, 0.36), hemi) * ambMat * 1.4;\n"
		"    vec3 color = hemiColor;\n"
		"    color += evalLight(0, N, V, ambMat, diffMat, specMat, shininess);\n"
		"    color += evalLight(1, N, V, ambMat, diffMat, specMat, shininess);\n"
		"    color += evalLight(2, N, V, ambMat, diffMat, specMat, shininess);\n"
		"    float fresnel = pow(1.0 - max(dot(N, V), 0.0), 3.0);\n"
		"    color += fresnel * mix(diffMat * 0.18, specMat * 0.45, 0.5);\n"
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
	}
}

//--------------------------------------------------------------------
// Window
//--------------------------------------------------------------------
void updateTitle()
{
	if (!g_hWnd) return;
	const char* weapons[3] = { "None", "Sword", "Ringed Staff" };
	const char* hands[3] = { "Relaxed", "Fist", "Open" };
	char buf[256];
	if (isShowcase)
	{
		sprintf_s(buf, "%s | SHOWCASE: %s  [5 to stop]", WINDOW_TITLE, SHOWCASE_NAMES[showcaseStage()]);
	}
	else
	{
		sprintf_s(buf, "%s | [1] Run: %s  [2] Armor: %s  [3] Weapon: %s  [4] Hands: %s  [5] Joint showcase",
			WINDOW_TITLE, isRunning ? "on" : "off", hasArmor ? "on" : "off", weapons[weaponMode], hands[handPoseMode]);
	}
	SetWindowTextA(g_hWnd, buf);
}

LRESULT WINAPI WindowProcedure(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
	switch (msg)
	{
	case WM_DESTROY:
		PostQuitMessage(0);
		break;

	case WM_KEYDOWN:
		if (wParam == VK_ESCAPE) PostQuitMessage(0);
		if (wParam == VK_LEFT)   rotY -= 5.0f;
		if (wParam == VK_RIGHT)  rotY += 5.0f;
		if (wParam == VK_UP)     rotX -= 5.0f;
		if (wParam == VK_DOWN)   rotX += 5.0f;
		if (wParam == 'W')       isWireframe = !isWireframe;
		if (wParam == 'I')
		{
			camZ -= zoomStep;
			if (camZ < minCamZ) camZ = minCamZ;
		}
		if (wParam == 'O')
		{
			camZ += zoomStep;
			if (camZ > maxCamZ) camZ = maxCamZ;
		}
		if (wParam == '1')
		{
			isRunning = !isRunning;
			if (!isRunning) runPhase = 0.0f;
			if (isRunning) isShowcase = false;
		}
		if (wParam == '2') hasArmor = !hasArmor;
		if (wParam == '3') weaponMode = (weaponMode + 1) % 3;
		if (wParam == '4') handPoseMode = (handPoseMode + 1) % 3;
		if (wParam == '5')
		{
			isShowcase = !isShowcase;
			showcaseTime = 0.0f;
			if (isShowcase) { isRunning = false; runPhase = 0.0f; }
		}
		updateTitle();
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

			rotY += (mouseX - lastMouseX) * mouseSensitivity;
			rotX += (mouseY - lastMouseY) * mouseSensitivity;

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
		int width = LOWORD(lParam);
		int height = HIWORD(lParam);
		if (height == 0) height = 1;

		glViewport(0, 0, width, height);
		glMatrixMode(GL_PROJECTION);
		glLoadIdentity();
		gluPerspective(45.0, (double)width / (double)height, 0.1, 100.0);
		glMatrixMode(GL_MODELVIEW);
		break;
	}

	default:
		break;
	}

	return DefWindowProc(hWnd, msg, wParam, lParam);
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

void initGL()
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

	GLfloat keyPos[] = { 4.0f, 8.0f, -6.0f, 0.0f };
	GLfloat keyAmbient[] = { 0.18f, 0.18f, 0.20f, 1.0f };
	GLfloat keyDiffuse[] = { 0.85f, 0.82f, 0.78f, 1.0f };
	GLfloat keySpecular[] = { 0.90f, 0.88f, 0.85f, 1.0f };
	glLightfv(GL_LIGHT0, GL_POSITION, keyPos);
	glLightfv(GL_LIGHT0, GL_AMBIENT, keyAmbient);
	glLightfv(GL_LIGHT0, GL_DIFFUSE, keyDiffuse);
	glLightfv(GL_LIGHT0, GL_SPECULAR, keySpecular);

	GLfloat fillPos[] = { -6.0f, 2.0f, -4.0f, 0.0f };
	GLfloat fillAmbient[] = { 0.05f, 0.06f, 0.08f, 1.0f };
	GLfloat fillDiffuse[] = { 0.32f, 0.38f, 0.48f, 1.0f };
	GLfloat fillSpecular[] = { 0.20f, 0.25f, 0.32f, 1.0f };
	glLightfv(GL_LIGHT1, GL_POSITION, fillPos);
	glLightfv(GL_LIGHT1, GL_AMBIENT, fillAmbient);
	glLightfv(GL_LIGHT1, GL_DIFFUSE, fillDiffuse);
	glLightfv(GL_LIGHT1, GL_SPECULAR, fillSpecular);

	GLfloat rimPos[] = { 0.0f, 5.0f, 8.0f, 0.0f };
	GLfloat rimAmbient[] = { 0.02f, 0.02f, 0.02f, 1.0f };
	GLfloat rimDiffuse[] = { 0.35f, 0.38f, 0.44f, 1.0f };
	GLfloat rimSpecular[] = { 0.45f, 0.48f, 0.55f, 1.0f };
	glLightfv(GL_LIGHT2, GL_POSITION, rimPos);
	glLightfv(GL_LIGHT2, GL_AMBIENT, rimAmbient);
	glLightfv(GL_LIGHT2, GL_DIFFUSE, rimDiffuse);
	glLightfv(GL_LIGHT2, GL_SPECULAR, rimSpecular);

	initLightingShader();
	buildModel();

	g_quadric = gluNewQuadric();
	gluQuadricNormals(g_quadric, GLU_SMOOTH);
	gluQuadricDrawStyle(g_quadric, GLU_FILL);
	gluQuadricOrientation(g_quadric, GLU_OUTSIDE);

	glMatrixMode(GL_PROJECTION);
	glLoadIdentity();
	gluPerspective(45.0, 800.0 / 600.0, 0.1, 100.0);
	glMatrixMode(GL_MODELVIEW);
}
//--------------------------------------------------------------------

void display()
{
	glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
	glLoadIdentity();

	gluLookAt(0.0, -0.5, camZ,   // eye
		0.0, -1.1, 0.0,          // target
		0.0, 1.0, 0.0);          // up

	glRotatef(rotX, 1.0f, 0.0f, 0.0f);
	glRotatef(rotY, 0.0f, 1.0f, 0.0f);

	if (isWireframe)
	{
		glPolygonMode(GL_FRONT_AND_BACK, GL_LINE);
		if (lightingProgram != 0 && pglUseProgram) pglUseProgram(0);
		glDisable(GL_LIGHTING);
		glColor3f(0.2f, 0.9f, 0.4f);
	}
	else
	{
		glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
		glEnable(GL_LIGHTING);
		if (lightingProgram != 0 && pglUseProgram) pglUseProgram(lightingProgram);
	}

	renderCharacter();

	if (lightingProgram != 0 && pglUseProgram) pglUseProgram(0);
}
//--------------------------------------------------------------------

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE, LPSTR, int nCmdShow)
{
	WNDCLASSEX wc;
	ZeroMemory(&wc, sizeof(WNDCLASSEX));

	wc.cbSize = sizeof(WNDCLASSEX);
	wc.hInstance = GetModuleHandle(NULL);
	wc.lpfnWndProc = WindowProcedure;
	wc.lpszClassName = WINDOW_TITLE;
	wc.style = CS_HREDRAW | CS_VREDRAW;

	if (!RegisterClassEx(&wc)) return false;

	HWND hWnd = CreateWindow(WINDOW_TITLE, WINDOW_TITLE, WS_OVERLAPPEDWINDOW,
		CW_USEDEFAULT, CW_USEDEFAULT, 1000, 700,
		NULL, NULL, wc.hInstance, NULL);
	g_hWnd = hWnd;

	HDC hdc = GetDC(hWnd);
	initPixelFormat(hdc);
	HGLRC hglrc = wglCreateContext(hdc);
	if (!wglMakeCurrent(hdc, hglrc)) return false;

	initGL();

	ShowWindow(hWnd, nCmdShow);
	updateTitle();

	MSG msg;
	ZeroMemory(&msg, sizeof(msg));

	LARGE_INTEGER freq, prevTime, currTime;
	QueryPerformanceFrequency(&freq);
	QueryPerformanceCounter(&prevTime);
	int lastStage = -1;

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
		if (dt > 0.05f) dt = 0.05f;

		idleTime += dt;
		if (isRunning)
		{
			runPhase += dt * 8.5f;
			if (runPhase > 2.0f * PI) runPhase -= 2.0f * PI;
		}
		if (isShowcase)
		{
			showcaseTime += dt;
			int stage = showcaseStage();
			if (stage != lastStage) { lastStage = stage; updateTitle(); }
		}
		else
		{
			lastStage = -1;
		}

		updatePose(dt);
		display();
		SwapBuffers(hdc);
	}

	if (g_quadric) gluDeleteQuadric(g_quadric);
	if (lightingProgram != 0 && pglDeleteProgram) pglDeleteProgram(lightingProgram);

	wglMakeCurrent(NULL, NULL);
	wglDeleteContext(hglrc);
	ReleaseDC(hWnd, hdc);
	UnregisterClass(WINDOW_TITLE, wc.hInstance);

	return true;
}
//--------------------------------------------------------------------
