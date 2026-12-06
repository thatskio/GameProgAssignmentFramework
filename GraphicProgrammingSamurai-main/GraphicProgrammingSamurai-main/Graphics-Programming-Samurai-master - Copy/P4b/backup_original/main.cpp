#include <Windows.h>
#include <gl/GL.h>
#include <gl/GLU.h>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <string>
#include <vector>
#include <map>
#include "blender_model.h"   // Must be included AFTER <Windows.h>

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

bool isRunning = false;
bool hasArmor = true;
int weaponMode = 1; // 0 = None, 1 = Sword, 2 = Ringed Staff
float runPhase = 0.0f;

struct SplitLists {
	GLuint fullList;
	GLuint leftList;
	GLuint rightList;
};

struct VertexData {
	float nx, ny, nz;
	float u, v;
	float vx, vy, vz;
};

std::map<std::string, SplitLists> meshLists;
typedef void (*DrawFuncPtr)();
std::map<std::string, DrawFuncPtr> fallbackDrawFuncs;
std::vector<VertexData> robeVertices;
std::vector<VertexData> capeVertices;
bool hasSplitDisplayLists = false;

enum MaterialType {
	MAT_SKIN = 0,
	MAT_ARMOR_PLATE,
	MAT_ROBE,
	MAT_CAPE,
	MAT_PANTS,
	MAT_BOOTS,
	MAT_STRAW,
	MAT_WEAPON
};

void applyMaterial(MaterialType mat)
{
	GLfloat ambient[4];
	GLfloat diffuse[4];
	GLfloat specular[4];
	GLfloat emission[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
	float shininess = 8.0f;

	switch (mat)
	{
	case MAT_SKIN:
		ambient[0] = 0.32f; ambient[1] = 0.22f; ambient[2] = 0.17f; ambient[3] = 1.0f;
		diffuse[0] = 0.78f; diffuse[1] = 0.57f; diffuse[2] = 0.44f; diffuse[3] = 1.0f;
		specular[0] = 0.08f; specular[1] = 0.06f; specular[2] = 0.05f; specular[3] = 1.0f;
		shininess = 8.0f;
		break;

	case MAT_ARMOR_PLATE:
		ambient[0] = 0.14f; ambient[1] = 0.16f; ambient[2] = 0.20f; ambient[3] = 1.0f;
		diffuse[0] = 0.34f; diffuse[1] = 0.39f; diffuse[2] = 0.46f; diffuse[3] = 1.0f;
		specular[0] = 0.75f; specular[1] = 0.80f; specular[2] = 0.88f; specular[3] = 1.0f;
		shininess = 56.0f;
		break;

	case MAT_ROBE:
		ambient[0] = 0.10f; ambient[1] = 0.12f; ambient[2] = 0.18f; ambient[3] = 1.0f;
		diffuse[0] = 0.22f; diffuse[1] = 0.27f; diffuse[2] = 0.38f; diffuse[3] = 1.0f;
		specular[0] = 0.05f; specular[1] = 0.05f; specular[2] = 0.07f; specular[3] = 1.0f;
		shininess = 6.0f;
		break;

	case MAT_CAPE:
		ambient[0] = 0.22f; ambient[1] = 0.07f; ambient[2] = 0.07f; ambient[3] = 1.0f;
		diffuse[0] = 0.54f; diffuse[1] = 0.16f; diffuse[2] = 0.16f; diffuse[3] = 1.0f;
		specular[0] = 0.06f; specular[1] = 0.04f; specular[2] = 0.04f; specular[3] = 1.0f;
		shininess = 6.0f;
		break;

	case MAT_PANTS:
		ambient[0] = 0.09f; ambient[1] = 0.10f; ambient[2] = 0.11f; ambient[3] = 1.0f;
		diffuse[0] = 0.20f; diffuse[1] = 0.22f; diffuse[2] = 0.25f; diffuse[3] = 1.0f;
		specular[0] = 0.05f; specular[1] = 0.05f; specular[2] = 0.06f; specular[3] = 1.0f;
		shininess = 6.0f;
		break;

	case MAT_BOOTS:
		ambient[0] = 0.12f; ambient[1] = 0.08f; ambient[2] = 0.05f; ambient[3] = 1.0f;
		diffuse[0] = 0.29f; diffuse[1] = 0.19f; diffuse[2] = 0.13f; diffuse[3] = 1.0f;
		specular[0] = 0.28f; specular[1] = 0.22f; specular[2] = 0.18f; specular[3] = 1.0f;
		shininess = 22.0f;
		break;

	case MAT_STRAW:
		ambient[0] = 0.30f; ambient[1] = 0.24f; ambient[2] = 0.12f; ambient[3] = 1.0f;
		diffuse[0] = 0.72f; diffuse[1] = 0.59f; diffuse[2] = 0.32f; diffuse[3] = 1.0f;
		specular[0] = 0.06f; specular[1] = 0.05f; specular[2] = 0.03f; specular[3] = 1.0f;
		shininess = 6.0f;
		break;

	case MAT_WEAPON:
		ambient[0] = 0.18f; ambient[1] = 0.20f; ambient[2] = 0.23f; ambient[3] = 1.0f;
		diffuse[0] = 0.55f; diffuse[1] = 0.58f; diffuse[2] = 0.64f; diffuse[3] = 1.0f;
		specular[0] = 0.90f; specular[1] = 0.92f; specular[2] = 0.96f; specular[3] = 1.0f;
		shininess = 72.0f;
		break;
	}

	glMaterialfv(GL_FRONT_AND_BACK, GL_AMBIENT, ambient);
	glMaterialfv(GL_FRONT_AND_BACK, GL_DIFFUSE, diffuse);
	glMaterialfv(GL_FRONT_AND_BACK, GL_SPECULAR, specular);
	glMaterialfv(GL_FRONT_AND_BACK, GL_EMISSION, emission);
	glMaterialf(GL_FRONT_AND_BACK, GL_SHININESS, shininess);
}

void applyBodyMaterial()
{
	applyMaterial(hasArmor ? MAT_ARMOR_PLATE : MAT_SKIN);
}

void registerFallbackFunctions()
{
	fallbackDrawFuncs["draw_shoulder"] = draw_shoulder;
	fallbackDrawFuncs["draw_upper_arm"] = draw_upper_arm;
	fallbackDrawFuncs["draw_lower_arm"] = draw_lower_arm;
	fallbackDrawFuncs["draw_hands"] = draw_hands;
	fallbackDrawFuncs["draw__4fingers"] = draw__4fingers;
	fallbackDrawFuncs["draw_thumb"] = draw_thumb;
	fallbackDrawFuncs["draw_head"] = draw_head;
	fallbackDrawFuncs["draw_thigh"] = draw_thigh;
	fallbackDrawFuncs["draw_shin"] = draw_shin;
	fallbackDrawFuncs["draw_knee"] = draw_knee;
	fallbackDrawFuncs["draw_ankle"] = draw_ankle;
	fallbackDrawFuncs["draw_feet"] = draw_feet;
	fallbackDrawFuncs["draw_stomach"] = draw_stomach;
	fallbackDrawFuncs["draw_chest"] = draw_chest;
	fallbackDrawFuncs["draw_top"] = draw_top;
	fallbackDrawFuncs["draw_center"] = draw_center;
	fallbackDrawFuncs["draw_buttom"] = draw_buttom;
	fallbackDrawFuncs["draw_cape_shoulder"] = draw_cape_shoulder;
	fallbackDrawFuncs["draw_cape"] = draw_cape;
	fallbackDrawFuncs["draw_shoulder_pads"] = draw_shoulder_pads;
	fallbackDrawFuncs["draw_robe"] = draw_robe;
	fallbackDrawFuncs["draw_boots"] = draw_boots;
	fallbackDrawFuncs["draw_pants"] = draw_pants;
	fallbackDrawFuncs["draw_knee_pad"] = draw_knee_pad;
	fallbackDrawFuncs["draw_upper_arm_armor"] = draw_upper_arm_armor;
	fallbackDrawFuncs["draw_strawhat"] = draw_strawhat;
	fallbackDrawFuncs["draw_Cylinder"] = draw_Cylinder;
	fallbackDrawFuncs["draw_stick"] = draw_stick;
	fallbackDrawFuncs["draw_Cube"] = draw_Cube;
	fallbackDrawFuncs["draw_Torus"] = draw_Torus;
}

FILE* openModelHeader()
{
	const char* candidates[] = {
		"blender_model.h",
		"../blender_model.h",
		"../../blender_model.h",
		"../../../blender_model.h"
	};

	for (int i = 0; i < 4; ++i)
	{
		FILE* fp = NULL;
		if (fopen_s(&fp, candidates[i], "rb") == 0 && fp) return fp;
	}

	std::string selfPath(__FILE__);
	size_t slashPos = selfPath.find_last_of("\\/");
	if (slashPos != std::string::npos)
	{
		std::string headerPath = selfPath.substr(0, slashPos + 1) + "blender_model.h";
		FILE* fp = NULL;
		if (fopen_s(&fp, headerPath.c_str(), "rb") == 0 && fp) return fp;
	}

	return NULL;
}

void emitTriangle(const VertexData& a, const VertexData& b, const VertexData& c)
{
	glNormal3f(a.nx, a.ny, a.nz);
	glTexCoord2f(a.u, a.v);
	glVertex3f(a.vx, a.vy, a.vz);

	glNormal3f(b.nx, b.ny, b.nz);
	glTexCoord2f(b.u, b.v);
	glVertex3f(b.vx, b.vy, b.vz);

	glNormal3f(c.nx, c.ny, c.nz);
	glTexCoord2f(c.u, c.v);
	glVertex3f(c.vx, c.vy, c.vz);
}

void captureMeshViaFeedback(DrawFuncPtr drawFunc, std::vector<VertexData>& outVerts)
{
	if (!outVerts.empty() || !drawFunc) return;

	GLint prevViewport[4];
	glGetIntegerv(GL_VIEWPORT, prevViewport);

	glMatrixMode(GL_PROJECTION);
	glPushMatrix();
	glLoadIdentity();
	glOrtho(-10.0, 10.0, -10.0, 10.0, -10.0, 10.0);

	glMatrixMode(GL_MODELVIEW);
	glPushMatrix();
	glLoadIdentity();
	glViewport(0, 0, 2000, 2000);

	std::vector<GLfloat> buffer(65536, 0.0f);
	glFeedbackBuffer((GLsizei)buffer.size(), GL_3D, &buffer[0]);
	glRenderMode(GL_FEEDBACK);
	drawFunc();
	GLint count = glRenderMode(GL_RENDER);

	glViewport(prevViewport[0], prevViewport[1], prevViewport[2], prevViewport[3]);
	glPopMatrix();
	glMatrixMode(GL_PROJECTION);
	glPopMatrix();
	glMatrixMode(GL_MODELVIEW);

	GLint idx = 0;
	while (idx < count)
	{
		GLfloat token = buffer[idx++];
		if (token == GL_POLYGON_TOKEN)
		{
			if (idx >= count) break;
			int n = (int)buffer[idx++];
			std::vector<VertexData> poly;
			for (int k = 0; k < n && idx + 2 < count; ++k)
			{
				float sx = buffer[idx++];
				float sy = buffer[idx++];
				float sz = buffer[idx++];
				VertexData vd;
				vd.nx = 0.0f;
				vd.ny = 0.0f;
				vd.nz = 1.0f;
				vd.u = 0.0f;
				vd.v = 0.0f;
				vd.vx = (sx / 1000.0f - 1.0f) * 10.0f;
				vd.vy = (sy / 1000.0f - 1.0f) * 10.0f;
				vd.vz = (1.0f - 2.0f * sz) * 10.0f;
				poly.push_back(vd);
			}
			for (size_t k = 1; k + 1 < poly.size(); ++k)
			{
				outVerts.push_back(poly[0]);
				outVerts.push_back(poly[k]);
				outVerts.push_back(poly[k + 1]);
			}
		}
		else
		{
			break;
		}
	}
}

bool buildSplitDisplayLists()
{
	FILE* fp = openModelHeader();
	if (!fp) return false;

	fseek(fp, 0, SEEK_END);
	long fileSize = ftell(fp);
	fseek(fp, 0, SEEK_SET);
	if (fileSize <= 0)
	{
		fclose(fp);
		return false;
	}

	std::string text;
	text.resize((size_t)fileSize);
	size_t bytesRead = fread(&text[0], 1, (size_t)fileSize, fp);
	fclose(fp);
	text.resize(bytesRead);

	size_t pos = 0;
	while ((pos = text.find("void ", pos)) != std::string::npos)
	{
		size_t nameStart = pos + 5;
		while (nameStart < text.size() && (text[nameStart] == ' ' || text[nameStart] == '\t'))
			++nameStart;

		size_t parenPos = text.find('(', nameStart);
		if (parenPos == std::string::npos) break;

		std::string funcName = text.substr(nameStart, parenPos - nameStart);
		while (!funcName.empty() && (funcName.back() == ' ' || funcName.back() == '\t'))
			funcName.pop_back();

		size_t braceStart = text.find('{', parenPos);
		if (braceStart == std::string::npos) break;

		size_t braceEnd = text.find('}', braceStart);
		if (braceEnd == std::string::npos) break;

		if (funcName != "draw_all_objects")
		{
			std::vector<VertexData> verts;
			size_t scan = braceStart;
			while (scan < braceEnd)
			{
				size_t nPos = text.find("glNormal3f(", scan);
				if (nPos == std::string::npos || nPos >= braceEnd) break;

				VertexData vd;
				if (sscanf_s(text.c_str() + nPos, "glNormal3f(%ff, %ff, %ff);", &vd.nx, &vd.ny, &vd.nz) != 3)
				{
					scan = nPos + 11;
					continue;
				}

				size_t tPos = text.find("glTexCoord2f(", nPos);
				if (tPos == std::string::npos || tPos >= braceEnd) break;
				if (sscanf_s(text.c_str() + tPos, "glTexCoord2f(%ff, %ff);", &vd.u, &vd.v) != 2)
				{
					scan = tPos + 13;
					continue;
				}

				size_t vPos = text.find("glVertex3f(", tPos);
				if (vPos == std::string::npos || vPos >= braceEnd) break;
				if (sscanf_s(text.c_str() + vPos, "glVertex3f(%ff, %ff, %ff);", &vd.vx, &vd.vy, &vd.vz) != 3)
				{
					scan = vPos + 11;
					continue;
				}

				verts.push_back(vd);
				scan = vPos + 11;
			}

			if (funcName == "draw_robe")
			{
				robeVertices = verts;
			}
			else if (funcName == "draw_cape")
			{
				capeVertices = verts;
			}

			if (verts.size() >= 3)
			{
				SplitLists lists;
				lists.fullList = glGenLists(3);
				lists.leftList = lists.fullList + 1;
				lists.rightList = lists.fullList + 2;

				glNewList(lists.fullList, GL_COMPILE);
				glBegin(GL_TRIANGLES);
				for (size_t i = 0; i + 2 < verts.size(); i += 3)
					emitTriangle(verts[i], verts[i + 1], verts[i + 2]);
				glEnd();
				glEndList();

				glNewList(lists.leftList, GL_COMPILE);
				glBegin(GL_TRIANGLES);
				for (size_t i = 0; i + 2 < verts.size(); i += 3)
				{
					float cx = (verts[i].vx + verts[i + 1].vx + verts[i + 2].vx) / 3.0f;
					if (cx < 0.0f)
						emitTriangle(verts[i], verts[i + 1], verts[i + 2]);
				}
				glEnd();
				glEndList();

				glNewList(lists.rightList, GL_COMPILE);
				glBegin(GL_TRIANGLES);
				for (size_t i = 0; i + 2 < verts.size(); i += 3)
				{
					float cx = (verts[i].vx + verts[i + 1].vx + verts[i + 2].vx) / 3.0f;
					if (cx >= 0.0f)
						emitTriangle(verts[i], verts[i + 1], verts[i + 2]);
				}
				glEnd();
				glEndList();

				meshLists[funcName] = lists;
			}
		}

		pos = braceEnd + 1;
	}

	return !meshLists.empty();
}

void drawPart(const char* name, int side)
{
	if (hasSplitDisplayLists)
	{
		std::map<std::string, SplitLists>::iterator it = meshLists.find(name);
		if (it != meshLists.end())
		{
			if (side < 0) glCallList(it->second.leftList);
			else if (side > 0) glCallList(it->second.rightList);
			else glCallList(it->second.fullList);
			return;
		}
	}

	std::map<std::string, DrawFuncPtr>::iterator fit = fallbackDrawFuncs.find(name);
	if (fit == fallbackDrawFuncs.end()) return;

	if (side == 0)
	{
		fit->second();
	}
	else
	{
		double plane[4] = { side > 0 ? 1.0 : -1.0, 0.0, 0.0, 0.0 };
		glEnable(GL_CLIP_PLANE0);
		glClipPlane(GL_CLIP_PLANE0, plane);
		fit->second();
		glDisable(GL_CLIP_PLANE0);
	}
}

void emitDeformedTriangle(const VertexData& a, const float pa[3],
	const VertexData& b, const float pb[3],
	const VertexData& c, const float pc[3])
{
	float e1x = pb[0] - pa[0];
	float e1y = pb[1] - pa[1];
	float e1z = pb[2] - pa[2];

	float e2x = pc[0] - pa[0];
	float e2y = pc[1] - pa[1];
	float e2z = pc[2] - pa[2];

	float nx = e1y * e2z - e1z * e2y;
	float ny = e1z * e2x - e1x * e2z;
	float nz = e1x * e2y - e1y * e2x;

	float len = sqrtf(nx * nx + ny * ny + nz * nz);
	if (len > 1e-6f)
	{
		nx /= len;
		ny /= len;
		nz /= len;
	}
	else
	{
		nx = a.nx;
		ny = a.ny;
		nz = a.nz;
	}

	glNormal3f(nx, ny, nz);
	glTexCoord2f(a.u, a.v);
	glVertex3f(pa[0], pa[1], pa[2]);

	glNormal3f(nx, ny, nz);
	glTexCoord2f(b.u, b.v);
	glVertex3f(pb[0], pb[1], pb[2]);

	glNormal3f(nx, ny, nz);
	glTexCoord2f(c.u, c.v);
	glVertex3f(pc[0], pc[1], pc[2]);
}

void deformRobeVertex(const VertexData& v, float sideSign, float phase, float outPos[3])
{
	const float pi = 3.14159265f;
	float t = (1.11f - v.vy) / 4.49f;
	if (t < 0.0f) t = 0.0f;
	if (t > 1.0f) t = 1.0f;

	float bend = t * t;
	float legPhase = (sideSign > 0.0f) ? phase : (phase + pi);
	float legSin = sinf(legPhase);
	float legCos = cosf(legPhase);

	float wave = sinf(2.0f * phase - t * 2.4f);
	float sideWave = cosf(phase - t * 2.0f);

	float dx = sideSign * bend * (0.24f + 0.14f * fabsf(legSin) + 0.05f * wave);
	float dy = bend * (0.14f + 0.09f * fabsf(legSin));
	float dz = bend * (0.44f - 0.58f * legSin + 0.14f * wave + 0.06f * legCos * sideWave);

	outPos[0] = v.vx + dx;
	outPos[1] = v.vy + dy;
	outPos[2] = v.vz + dz;
}

void renderAnimatedRobe(float phase)
{
	if (robeVertices.size() < 3)
	{
		drawPart("draw_robe", 0);
		return;
	}

	glBegin(GL_TRIANGLES);
	for (size_t i = 0; i + 2 < robeVertices.size(); i += 3)
	{
		float cx = (robeVertices[i].vx + robeVertices[i + 1].vx + robeVertices[i + 2].vx) / 3.0f;
		float sideSign = (cx >= 0.0f) ? 1.0f : -1.0f;

		float p0[3], p1[3], p2[3];
		deformRobeVertex(robeVertices[i], sideSign, phase, p0);
		deformRobeVertex(robeVertices[i + 1], sideSign, phase, p1);
		deformRobeVertex(robeVertices[i + 2], sideSign, phase, p2);

		emitDeformedTriangle(robeVertices[i], p0, robeVertices[i + 1], p1, robeVertices[i + 2], p2);
	}
	glEnd();
}

void deformCapeVertex(const VertexData& v, float phase, float outPos[3])
{
	float t = (1.30f - v.vy) / 5.28f;
	if (t < 0.0f) t = 0.0f;
	if (t > 1.0f) t = 1.0f;

	float bend = t * t;
	float lift = powf(t, 1.4f);

	float waveZ = sinf(2.0f * phase - t * 3.2f + v.vx * 0.65f);
	float waveY = cosf(2.0f * phase - t * 2.8f + v.vx * 0.45f);
	float swayX = sinf(phase - t * 2.1f);
	float flareX = (v.vx > 0.01f ? 1.0f : (v.vx < -0.01f ? -1.0f : 0.0f));

	outPos[0] = v.vx + bend * (0.48f * swayX + 0.16f * flareX * (0.5f + 0.5f * fabsf(sinf(phase))));
	outPos[1] = v.vy + bend * (1.28f + 0.24f * fabsf(sinf(phase)) + 0.18f * waveY);
	outPos[2] = v.vz + lift * 0.95f + bend * (2.55f + 0.42f * waveZ);
}

void renderAnimatedCape(float phase)
{
	if (capeVertices.size() < 3)
	{
		drawPart("draw_cape", 0);
		return;
	}

	glBegin(GL_TRIANGLES);
	for (size_t i = 0; i + 2 < capeVertices.size(); i += 3)
	{
		float p0[3], p1[3], p2[3];
		deformCapeVertex(capeVertices[i], phase, p0);
		deformCapeVertex(capeVertices[i + 1], phase, p1);
		deformCapeVertex(capeVertices[i + 2], phase, p2);

		emitDeformedTriangle(capeVertices[i], p0, capeVertices[i + 1], p1, capeVertices[i + 2], p2);
	}
	glEnd();
}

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

void renderArm(int side, float shoulderPitch, float shoulderRoll, float elbowBend, float wristPitch)
{
	float sx = side > 0 ? 0.99f : -0.99f;
	float sy = 0.67f;
	float sz = 0.04f;

	float ex = side > 0 ? 1.24f : -1.24f;
	float ey = -0.35f;
	float ez = 0.10f;

	float wx = side > 0 ? 1.44f : -1.44f;
	float wy = -1.49f;
	float wz = 0.10f;

	glPushMatrix();
	glTranslatef(sx, sy, sz);
	glRotatef(shoulderPitch, 1.0f, 0.0f, 0.0f);
	glRotatef(shoulderRoll, 0.0f, 0.0f, 1.0f);
	glTranslatef(-sx, -sy, -sz);

	applyBodyMaterial();
	drawPart("draw_shoulder", side);
	drawPart("draw_upper_arm", side);

	if (hasArmor)
	{
		applyMaterial(MAT_ARMOR_PLATE);
		drawPart("draw_shoulder_pads", side);
		drawPart("draw_upper_arm_armor", side);
	}

	glPushMatrix();
	glTranslatef(ex, ey, ez);
	glRotatef(elbowBend, 1.0f, 0.0f, 0.0f);
	glTranslatef(-ex, -ey, -ez);

	applyBodyMaterial();
	drawPart("draw_lower_arm", side);

	glPushMatrix();
	glTranslatef(wx, wy, wz);
	glRotatef(wristPitch, 1.0f, 0.0f, 0.0f);
	glTranslatef(-wx, -wy, -wz);

	applyMaterial(MAT_SKIN);
	drawPart("draw_hands", side);
	drawPart("draw__4fingers", side);
	drawPart("draw_thumb", side);

	if (side == 1 && weaponMode != 0)
	{
		glPushMatrix();
		if (weaponMode == 1)
		{
			// Sword positioned in character's right hand (+X), pointing forward (-Z)
			glTranslatef(1.50f, -1.75f, 0.08f);
			glRotatef(-80.0f, 1.0f, 0.0f, 0.0f);
			glTranslatef(-3.01f, 2.85f, 3.79f);

			applyMaterial(MAT_WEAPON);
			drawPart("draw_Cylinder", 0);
		}
		else if (weaponMode == 2)
		{
			// Ringed staff positioned in character's right hand (+X)
			glTranslatef(1.50f, -1.75f, 0.08f);
			glRotatef(-80.0f, 1.0f, 0.0f, 0.0f);
			glTranslatef(-3.06f, 1.35f, 4.65f);

			applyMaterial(MAT_WEAPON);
			drawPart("draw_stick", 0);
			drawPart("draw_Cube", 0);
			drawPart("draw_Torus", 0);
		}
		glPopMatrix();
	}

	glPopMatrix();
	glPopMatrix();
	glPopMatrix();
}

void renderLeg(int side, float hipPitch, float hipRoll, float kneeBend, float anklePitch)
{
	float hx = side > 0 ? 0.42f : -0.42f;
	float hy = -1.55f;
	float hz = -0.08f;

	float kx = side > 0 ? 0.53f : -0.53f;
	float ky = -2.81f;
	float kz = -0.10f;

	float ax = side > 0 ? 0.56f : -0.56f;
	float ay = -4.59f;
	float az = -0.19f;

	glPushMatrix();
	glTranslatef(hx, hy, hz);
	glRotatef(hipPitch, 1.0f, 0.0f, 0.0f);
	glRotatef(hipRoll, 0.0f, 0.0f, 1.0f);
	glTranslatef(-hx, -hy, -hz);

	applyBodyMaterial();
	drawPart("draw_thigh", side);

	applyMaterial(MAT_PANTS);
	drawPart("draw_pants", side);

	glPushMatrix();
	glTranslatef(kx, ky, kz);
	glRotatef(kneeBend, 1.0f, 0.0f, 0.0f);
	glTranslatef(-kx, -ky, -kz);

	applyBodyMaterial();
	drawPart("draw_knee", side);
	drawPart("draw_shin", side);

	if (hasArmor)
	{
		applyMaterial(MAT_ARMOR_PLATE);
		drawPart("draw_knee_pad", side);

		applyMaterial(MAT_BOOTS);
		drawPart("draw_boots", side);
	}

	glPushMatrix();
	glTranslatef(ax, ay, az);
	glRotatef(anklePitch, 1.0f, 0.0f, 0.0f);
	glTranslatef(-ax, -ay, -az);

	applyBodyMaterial();
	drawPart("draw_ankle", side);
	drawPart("draw_feet", side);
	glPopMatrix();
	glPopMatrix();
	glPopMatrix();
}

void renderCharacter()
{
	float pelvisBounceY = 0.0f;
	float pelvisSwayX = 0.0f;
	float pelvisYaw = 0.0f;

	float spinePitch = 0.0f;
	float spineYaw = 0.0f;

	float headPitch = 0.0f;
	float headYaw = 0.0f;

	float lHipPitch = 0.0f, lHipRoll = 0.0f, lKneeBend = 0.0f, lAnklePitch = 0.0f;
	float rHipPitch = 0.0f, rHipRoll = 0.0f, rKneeBend = 0.0f, rAnklePitch = 0.0f;

	float lShoulderPitch = 0.0f, lShoulderRoll = 0.0f, lElbowBend = 0.0f, lWristPitch = 0.0f;
	float rShoulderPitch = 0.0f, rShoulderRoll = 0.0f, rElbowBend = 0.0f, rWristPitch = 0.0f;

	if (isRunning)
	{
		const float pi = 3.14159265f;
		float pR = runPhase;
		float pL = runPhase + pi;

		float sinR = sinf(pR);
		float cosR = cosf(pR);
		float sinL = sinf(pL);
		float cosL = cosf(pL);

		pelvisBounceY = 0.24f * fabsf(sinf(runPhase)) - 0.08f;
		pelvisSwayX = 0.07f * cosR;
		pelvisYaw = 8.0f * sinR;

		spinePitch = 11.0f + 3.0f * cosf(2.0f * runPhase);
		spineYaw = -16.0f * sinR;

		headPitch = -9.0f - 2.5f * cosf(2.0f * runPhase);
		headYaw = 8.0f * sinR;

		rHipPitch = 42.0f * sinR + 6.0f;
		lHipPitch = 42.0f * sinL + 6.0f;

		rHipRoll = 2.5f * cosR;
		lHipRoll = 2.5f * cosR;

		float rSwingLift = fmaxf(0.0f, -cosR);
		float rStanceFlex = fmaxf(0.0f, sinR) * 0.28f;
		rKneeBend = -(6.0f + 68.0f * rSwingLift + 24.0f * rStanceFlex);

		float lSwingLift = fmaxf(0.0f, -cosL);
		float lStanceFlex = fmaxf(0.0f, sinL) * 0.28f;
		lKneeBend = -(6.0f + 68.0f * lSwingLift + 24.0f * lStanceFlex);

		rAnklePitch = -14.0f * sinR + 18.0f * rSwingLift;
		lAnklePitch = -14.0f * sinL + 18.0f * lSwingLift;

		rShoulderPitch = 40.0f * sinL;
		lShoulderPitch = 40.0f * sinR;

		rShoulderRoll = 5.0f;
		lShoulderRoll = -5.0f;

		rElbowBend = 42.0f + 32.0f * fmaxf(0.0f, sinL);
		lElbowBend = 42.0f + 32.0f * fmaxf(0.0f, sinR);

		rWristPitch = 10.0f * cosL;
		lWristPitch = 10.0f * cosR;
	}

	glPushMatrix();
	glTranslatef(pelvisSwayX, pelvisBounceY, 0.0f);
	glRotatef(pelvisYaw, 0.0f, 1.0f, 0.0f);

	applyBodyMaterial();
	drawPart("draw_stomach", 0);

	if (hasArmor)
	{
		applyMaterial(MAT_ARMOR_PLATE);
		drawPart("draw_buttom", 0);
	}

	glPushMatrix();
	glRotatef(spinePitch, 1.0f, 0.0f, 0.0f);
	glRotatef(spineYaw, 0.0f, 1.0f, 0.0f);

	applyBodyMaterial();
	drawPart("draw_chest", 0);

	if (hasArmor)
	{
		applyMaterial(MAT_ARMOR_PLATE);
		drawPart("draw_top", 0);
		drawPart("draw_center", 0);

		applyMaterial(MAT_ROBE);
		if (isRunning)
			renderAnimatedRobe(runPhase);
		else
			drawPart("draw_robe", 0);

		applyMaterial(MAT_CAPE);
		drawPart("draw_cape_shoulder", 0);
		if (isRunning)
			renderAnimatedCape(runPhase);
		else
			drawPart("draw_cape", 0);
	}

	glPushMatrix();
	glTranslatef(0.0f, 1.34f, 0.05f);
	glRotatef(headPitch, 1.0f, 0.0f, 0.0f);
	glRotatef(headYaw, 0.0f, 1.0f, 0.0f);
	glTranslatef(0.0f, -1.34f, -0.05f);

	applyMaterial(MAT_SKIN);
	drawPart("draw_head", 0);

	if (hasArmor)
	{
		applyMaterial(MAT_STRAW);
		drawPart("draw_strawhat", 0);
	}
	glPopMatrix();

	renderArm(-1, lShoulderPitch, lShoulderRoll, lElbowBend, lWristPitch);
	renderArm(1, rShoulderPitch, rShoulderRoll, rElbowBend, rWristPitch);
	glPopMatrix();

	renderLeg(-1, lHipPitch, lHipRoll, lKneeBend, lAnklePitch);
	renderLeg(1, rHipPitch, rHipRoll, rKneeBend, rAnklePitch);
	glPopMatrix();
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
		}
		if (wParam == '2')
		{
			hasArmor = !hasArmor;
		}
		if (wParam == '3')
		{
			weaponMode = (weaponMode + 1) % 3;
		}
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

			int dx = mouseX - lastMouseX;
			int dy = mouseY - lastMouseY;

			rotY += dx * mouseSensitivity;
			rotX += dy * mouseSensitivity;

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

	if (SetPixelFormat(hdc, n, &pfd))
	{
		return true;
	}
	else
	{
		return false;
	}
}
//--------------------------------------------------------------------

void initGL()
{
	glClearColor(0.15f, 0.15f, 0.18f, 1.0f);
	glEnable(GL_DEPTH_TEST); // Prevents back faces from drawing over front faces
	glEnable(GL_NORMALIZE);  // Keeps lighting accurate if you use glScalef
	glShadeModel(GL_SMOOTH);

	// Basic lighting to shade your exported glNormal3f vectors
	glEnable(GL_LIGHTING);
	glEnable(GL_LIGHT0);
	glEnable(GL_LIGHT1);
	glEnable(GL_LIGHT2);
	glDisable(GL_COLOR_MATERIAL);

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
	registerFallbackFunctions();
	hasSplitDisplayLists = buildSplitDisplayLists();
	captureMeshViaFeedback(draw_robe, robeVertices);
	captureMeshViaFeedback(draw_cape, capeVertices);

	// Set initial 3D perspective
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

	// Position the camera back so the origin (0,0,0) is visible
	gluLookAt(0.0, -0.5, camZ, // Eye / camera position
		0.0, -1.1, 0.0,   // Target point
		0.0, 1.0, 0.0);  // Up axis

	glRotatef(rotX, 1.0f, 0.0f, 0.0f);
	glRotatef(rotY, 0.0f, 1.0f, 0.0f);

	if (isWireframe)
	{
		glPolygonMode(GL_FRONT_AND_BACK, GL_LINE);
		if (lightingProgram != 0 && pglUseProgram)
		{
			pglUseProgram(0);
		}
		glDisable(GL_LIGHTING);
		glColor3f(0.2f, 0.9f, 0.4f);
	}
	else
	{
		glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
		glEnable(GL_LIGHTING);
		if (lightingProgram != 0 && pglUseProgram)
		{
			pglUseProgram(lightingProgram);
		}
	}

	renderCharacter();

	if (lightingProgram != 0 && pglUseProgram)
	{
		pglUseProgram(0);
	}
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
		CW_USEDEFAULT, CW_USEDEFAULT, 800, 600,
		NULL, NULL, wc.hInstance, NULL);

	//--------------------------------
	// Initialize window for OpenGL
	//--------------------------------

	HDC hdc = GetDC(hWnd);

	initPixelFormat(hdc);

	HGLRC hglrc = wglCreateContext(hdc);

	if (!wglMakeCurrent(hdc, hglrc)) return false;

	initGL(); // Configure depth buffer, lighting, and perspective

	//--------------------------------
	// End initialization
	//--------------------------------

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
		if (dt > 0.05f) dt = 0.05f;

		if (isRunning)
		{
			runPhase += dt * 8.5f;
			if (runPhase > 6.2831853f) runPhase -= 6.2831853f;
		}

		display();

		SwapBuffers(hdc);
	}

	if (lightingProgram != 0 && pglDeleteProgram)
	{
		pglDeleteProgram(lightingProgram);
	}

	wglMakeCurrent(NULL, NULL);
	wglDeleteContext(hglrc);
	ReleaseDC(hWnd, hdc);
	UnregisterClass(WINDOW_TITLE, wc.hInstance);

	return true;
}
//--------------------------------------------------------------------