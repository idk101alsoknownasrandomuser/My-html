/*
 * Gorilla Dash 3D — Super-Christmas Edition (Windows C++ Port)
 * Built with native Win32 API + OpenGL (no external dependencies required).
 *
 * Compile with MinGW-w64 (g++):
 *   g++ gorilla_dash_christmas.cpp -o gorilla_dash.exe -lopengl32 -lglu32 -lgdi32 -mwindows
 *
 * Compile with MSVC (Developer Command Prompt):
 *   cl gorilla_dash_christmas.cpp opengl32.lib glu32.lib gdi32.lib user32.lib
 *
 * Controls:
 *   W / S or Up / Down  : Move forward / backward
 *   A / D or Left / Right: Turn left / right
 *   SPACE               : Jump
 *   R                   : Roar (blasts nearby gorillas & crates away)
 *   C                   : Toggle Preview Dec 25 (Super-Christmas Mode)
 *   ENTER               : Start / Restart game
 *   ESC                 : Quit
 */

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <gl/gl.h>
#include <gl/glu.h>
#include <cmath>
#include <cstdlib>
#include <ctime>
#include <cstdio>
#include <vector>
#include <string>

// =========================================================================
// MATH & RANDOM HELPERS
// =========================================================================
static const float PI = 3.14159265359f;
static float frand(float a, float b) {
    return a + (static_cast<float>(rand()) / static_cast<float>(RAND_MAX)) * (b - a);
}

// =========================================================================
// GAME DATA STRUCTURES
// =========================================================================
struct Gorilla {
    float x, y, z;
    float vx, vy, vz;
    float yaw;
    float phase;
    bool ground;
    bool caught;
    float r, g, b;
};

struct Crate {
    float x, y, z;
    float vx, vy, vz;
    float rx, ry, rz;
    float vrx, vry, vrz;
    float halfSize;
};

struct SnowFlake {
    float x, y, z;
    float speed;
};

// =========================================================================
// GLOBAL STATE
// =========================================================================
static bool g_running = true;
static bool g_playing = false;
static bool g_isXmas = false;
static bool g_keys[256] = {};

static float g_startTime = 0.0f;
static float g_elapsed = 0.0f;
static float g_winTime = 0.0f;

static Gorilla g_player;
static std::vector<Gorilla> g_bots;
static std::vector<Crate> g_crates;
static std::vector<SnowFlake> g_snow;

static GLuint g_texGrass = 0;
static GLuint g_texSnow = 0;
static GLuint g_texCrate = 0;
static GLuint g_texFur = 0;
static GLuint g_texStripe = 0;

static HDC g_hdc = NULL;
static HGLRC g_hrc = NULL;
static GLuint g_fontBase = 0;
static int g_winW = 1280;
static int g_winH = 720;

// =========================================================================
// DATE DETECTION (December 25 = Super-Christmas Update)
// =========================================================================
static bool detectChristmasDate() {
    SYSTEMTIME st;
    GetLocalTime(&st);
    return (st.wMonth == 12 && st.wDay == 25);
}

// =========================================================================
// PROCEDURAL TEXTURE GENERATION
// =========================================================================
static GLuint uploadTexture(unsigned char* data, int size) {
    GLuint tex = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, size, size, 0, GL_RGB, GL_UNSIGNED_BYTE, data);
    return tex;
}

static void initTextures() {
    const int S = 128;
    std::vector<unsigned char> buf(S * S * 3);

    // Grass texture
    for (int y = 0; y < S; ++y) {
        for (int x = 0; x < S; ++x) {
            int idx = (y * S + x) * 3;
            int n = (rand() % 36) - 18;
            buf[idx + 0] = static_cast<unsigned char>(max(0, min(255, 62 + n)));
            buf[idx + 1] = static_cast<unsigned char>(max(0, min(255, 165 + n)));
            buf[idx + 2] = static_cast<unsigned char>(max(0, min(255, 58 + n)));
        }
    }
    g_texGrass = uploadTexture(buf.data(), S);

    // Snow texture
    for (int y = 0; y < S; ++y) {
        for (int x = 0; x < S; ++x) {
            int idx = (y * S + x) * 3;
            int n = (rand() % 20) - 10;
            buf[idx + 0] = static_cast<unsigned char>(max(0, min(255, 232 + n)));
            buf[idx + 1] = static_cast<unsigned char>(max(0, min(255, 244 + n)));
            buf[idx + 2] = static_cast<unsigned char>(max(0, min(255, 255)));
        }
    }
    g_texSnow = uploadTexture(buf.data(), S);

    // Fur texture
    for (int y = 0; y < S; ++y) {
        for (int x = 0; x < S; ++x) {
            int idx = (y * S + x) * 3;
            int streak = ((x * 7 + y * 3) % 19) - 9;
            int v = 210 + streak * 3 + (rand() % 20 - 10);
            v = max(140, min(255, v));
            buf[idx + 0] = static_cast<unsigned char>(v);
            buf[idx + 1] = static_cast<unsigned char>(v);
            buf[idx + 2] = static_cast<unsigned char>(v);
        }
    }
    g_texFur = uploadTexture(buf.data(), S);

    // Wood crate texture with X bracing
    for (int y = 0; y < S; ++y) {
        for (int x = 0; x < S; ++x) {
            int idx = (y * S + x) * 3;
            bool border = (x < 10 || x >= S - 10 || y < 10 || y >= S - 10);
            bool diag1 = abs(x - y) < 6;
            bool diag2 = abs((S - 1 - x) - y) < 6;
            int grain = (y % 8 == 0) ? -14 : (rand() % 10 - 5);
            if (border || diag1 || diag2) {
                buf[idx + 0] = static_cast<unsigned char>(max(0, min(255, 122 + grain)));
                buf[idx + 1] = static_cast<unsigned char>(max(0, min(255, 76 + grain)));
                buf[idx + 2] = static_cast<unsigned char>(max(0, min(255, 34 + grain)));
            } else {
                buf[idx + 0] = static_cast<unsigned char>(max(0, min(255, 198 + grain)));
                buf[idx + 1] = static_cast<unsigned char>(max(0, min(255, 144 + grain)));
                buf[idx + 2] = static_cast<unsigned char>(max(0, min(255, 82 + grain)));
            }
        }
    }
    g_texCrate = uploadTexture(buf.data(), S);

    // Candy-cane stripe texture
    for (int y = 0; y < S; ++y) {
        for (int x = 0; x < S; ++x) {
            int idx = (y * S + x) * 3;
            bool red = (((x + y) / 16) % 2) == 0;
            buf[idx + 0] = red ? 225 : 255;
            buf[idx + 1] = red ? 29  : 255;
            buf[idx + 2] = red ? 72  : 255;
        }
    }
    g_texStripe = uploadTexture(buf.data(), S);
}

// =========================================================================
// BITMAP FONT (Win32 wglUseFontBitmaps)
// =========================================================================
static void initFont() {
    g_fontBase = glGenLists(96);
    HFONT hFont = CreateFontA(
        -20, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
        ANSI_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS,
        ANTIALIASED_QUALITY, FF_DONTCARE | DEFAULT_PITCH, "Segoe UI"
    );
    HFONT oldFont = (HFONT)SelectObject(g_hdc, hFont);
    wglUseFontBitmapsA(g_hdc, 32, 96, g_fontBase);
    SelectObject(g_hdc, oldFont);
    DeleteObject(hFont);
}

static void drawText2D(float x, float y, const char* text, float r, float g, float b) {
    glColor3f(r, g, b);
    glRasterPos2f(x, y);
    glPushAttrib(GL_LIST_BIT);
    glListBase(g_fontBase - 32);
    glCallLists(static_cast<GLsizei>(strlen(text)), GL_UNSIGNED_BYTE, text);
    glPopAttrib();
}

// =========================================================================
// ENTITY INITIALIZATION
// =========================================================================
static void resetGame() {
    g_player = {};
    g_player.x = 0.0f; g_player.y = 0.0f; g_player.z = 12.0f;
    g_player.yaw = PI; // face toward center
    g_player.ground = true;
    g_player.r = 0.23f; g_player.g = 0.51f; g_player.b = 0.96f;

    g_bots.clear();
    const float botColors[7][3] = {
        {0.57f, 0.25f, 0.05f},
        {0.47f, 0.21f, 0.06f},
        {0.34f, 0.33f, 0.31f},
        {0.63f, 0.38f, 0.03f},
        {0.42f, 0.45f, 0.50f},
        {0.27f, 0.10f, 0.01f},
        {0.71f, 0.33f, 0.04f}
    };
    for (int i = 0; i < 7; ++i) {
        float a = (static_cast<float>(i) / 7.0f) * 2.0f * PI;
        float dist = frand(10.0f, 22.0f);
        Gorilla b = {};
        b.x = cosf(a) * dist;
        b.y = 0.0f;
        b.z = sinf(a) * dist;
        b.ground = true;
        b.phase = frand(0.0f, 6.0f);
        b.r = botColors[i][0];
        b.g = botColors[i][1];
        b.b = botColors[i][2];
        g_bots.push_back(b);
    }

    g_crates.clear();
    for (int i = 0; i < 12; ++i) {
        Crate c = {};
        c.halfSize = 0.7f;
        c.x = frand(-20.0f, 20.0f);
        c.y = c.halfSize + (i % 3) * 1.6f;
        c.z = frand(-20.0f, 20.0f);
        g_crates.push_back(c);
    }

    g_snow.clear();
    for (int i = 0; i < 400; ++i) {
        SnowFlake sf;
        sf.x = frand(-38.0f, 38.0f);
        sf.y = frand(0.0f, 28.0f);
        sf.z = frand(-38.0f, 38.0f);
        sf.speed = frand(3.5f, 6.0f);
        g_snow.push_back(sf);
    }

    g_startTime = g_elapsed;
    g_winTime = 0.0f;
}

static void doRoar() {
    if (!g_playing) return;
    const float R = 14.0f;
    for (auto& b : g_bots) {
        if (b.caught) continue;
        float dx = b.x - g_player.x;
        float dz = b.z - g_player.z;
        float d = sqrtf(dx * dx + dz * dz);
        if (d < 0.001f) d = 1.0f;
        if (d < R) {
            b.vx += (dx / d) * 18.0f;
            b.vz += (dz / d) * 18.0f;
            b.vy = 10.0f;
            b.ground = false;
        }
    }
    for (auto& c : g_crates) {
        float dx = c.x - g_player.x;
        float dz = c.z - g_player.z;
        float d = sqrtf(dx * dx + dz * dz);
        if (d < 0.001f) d = 1.0f;
        if (d < R) {
            c.vx += (dx / d) * 16.0f;
            c.vz += (dz / d) * 16.0f;
            c.vy += 11.0f;
            c.vrx = frand(-220.0f, 220.0f);
            c.vry = frand(-220.0f, 220.0f);
            c.vrz = frand(-220.0f, 220.0f);
        }
    }
}

// =========================================================================
// 3D DRAWING HELPERS
// =========================================================================
static void drawBox(float w, float h, float d) {
    float hw = w * 0.5f, hh = h * 0.5f, hd = d * 0.5f;
    glBegin(GL_QUADS);
    // Front
    glNormal3f(0, 0, 1);
    glTexCoord2f(0, 0); glVertex3f(-hw, -hh, hd);
    glTexCoord2f(1, 0); glVertex3f( hw, -hh, hd);
    glTexCoord2f(1, 1); glVertex3f( hw,  hh, hd);
    glTexCoord2f(0, 1); glVertex3f(-hw,  hh, hd);
    // Back
    glNormal3f(0, 0, -1);
    glTexCoord2f(0, 0); glVertex3f( hw, -hh, -hd);
    glTexCoord2f(1, 0); glVertex3f(-hw, -hh, -hd);
    glTexCoord2f(1, 1); glVertex3f(-hw,  hh, -hd);
    glTexCoord2f(0, 1); glVertex3f( hw,  hh, -hd);
    // Top
    glNormal3f(0, 1, 0);
    glTexCoord2f(0, 0); glVertex3f(-hw, hh,  hd);
    glTexCoord2f(1, 0); glVertex3f( hw, hh,  hd);
    glTexCoord2f(1, 1); glVertex3f( hw, hh, -hd);
    glTexCoord2f(0, 1); glVertex3f(-hw, hh, -hd);
    // Bottom
    glNormal3f(0, -1, 0);
    glTexCoord2f(0, 0); glVertex3f(-hw, -hh, -hd);
    glTexCoord2f(1, 0); glVertex3f( hw, -hh, -hd);
    glTexCoord2f(1, 1); glVertex3f( hw, -hh,  hd);
    glTexCoord2f(0, 1); glVertex3f(-hw, -hh,  hd);
    // Right
    glNormal3f(1, 0, 0);
    glTexCoord2f(0, 0); glVertex3f(hw, -hh,  hd);
    glTexCoord2f(1, 0); glVertex3f(hw, -hh, -hd);
    glTexCoord2f(1, 1); glVertex3f(hw,  hh, -hd);
    glTexCoord2f(0, 1); glVertex3f(hw,  hh,  hd);
    // Left
    glNormal3f(-1, 0, 0);
    glTexCoord2f(0, 0); glVertex3f(-hw, -hh, -hd);
    glTexCoord2f(1, 0); glVertex3f(-hw, -hh,  hd);
    glTexCoord2f(1, 1); glVertex3f(-hw,  hh,  hd);
    glTexCoord2f(0, 1); glVertex3f(-hw,  hh, -hd);
    glEnd();
}

static void drawGorilla(const Gorilla& g) {
    GLUquadric* q = gluNewQuadric();
    glPushMatrix();
    glTranslatef(g.x, g.y, g.z);
    glRotatef(g.yaw * (180.0f / PI), 0.0f, 1.0f, 0.0f);

    float speed = sqrtf(g.vx * g.vx + g.vz * g.vz);
    float swing = min(speed / 8.0f, 1.0f) * sinf(g.phase) * 52.0f;

    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, g_texFur);
    gluQuadricTexture(q, GL_TRUE);
    glColor3f(g.r, g.g, g.b);

    // Torso
    glPushMatrix();
    glTranslatef(0.0f, 1.45f, 0.0f);
    drawBox(1.05f, 1.2f, 0.7f);
    glPopMatrix();

    // Head
    glPushMatrix();
    glTranslatef(0.0f, 2.4f, 0.1f);
    gluSphere(q, 0.45, 10, 8);
    glPopMatrix();

    // Left Arm
    glPushMatrix();
    glTranslatef(-0.68f, 1.95f, 0.0f);
    glRotatef(g.ground ? swing : -125.0f, 1.0f, 0.0f, 0.0f);
    glTranslatef(0.0f, -0.75f, 0.0f);
    drawBox(0.32f, 1.5f, 0.32f);
    glPopMatrix();

    // Right Arm
    glPushMatrix();
    glTranslatef(0.68f, 1.95f, 0.0f);
    glRotatef(g.ground ? -swing : -125.0f, 1.0f, 0.0f, 0.0f);
    glTranslatef(0.0f, -0.75f, 0.0f);
    drawBox(0.32f, 1.5f, 0.32f);
    glPopMatrix();

    // Left Leg
    glPushMatrix();
    glTranslatef(-0.3f, 0.8f, 0.0f);
    glRotatef(g.ground ? -swing * 0.7f : -25.0f, 1.0f, 0.0f, 0.0f);
    glTranslatef(0.0f, -0.4f, 0.0f);
    drawBox(0.3f, 0.85f, 0.3f);
    glPopMatrix();

    // Right Leg
    glPushMatrix();
    glTranslatef(0.3f, 0.8f, 0.0f);
    glRotatef(g.ground ? swing * 0.7f : -25.0f, 1.0f, 0.0f, 0.0f);
    glTranslatef(0.0f, -0.4f, 0.0f);
    drawBox(0.3f, 0.85f, 0.3f);
    glPopMatrix();

    glDisable(GL_TEXTURE_2D);

    // Face & eyes
    glColor3f(0.12f, 0.12f, 0.12f);
    glPushMatrix();
    glTranslatef(0.0f, 2.34f, 0.42f);
    gluSphere(q, 0.25, 8, 6);
    glPopMatrix();

    glColor3f(1.0f, 1.0f, 1.0f);
    glPushMatrix(); glTranslatef(-0.1f, 2.42f, 0.64f); gluSphere(q, 0.055, 6, 6); glPopMatrix();
    glPushMatrix(); glTranslatef( 0.1f, 2.42f, 0.64f); gluSphere(q, 0.055, 6, 6); glPopMatrix();

    // Santa Hat on Dec 25 / Preview
    if (g_isXmas) {
        glColor3f(0.86f, 0.15f, 0.15f);
        glPushMatrix();
        glTranslatef(0.0f, 2.72f, 0.08f);
        glRotatef(-90.0f, 1.0f, 0.0f, 0.0f);
        gluCylinder(q, 0.38, 0.0, 0.85, 10, 1);
        glPopMatrix();

        glColor3f(1.0f, 1.0f, 1.0f);
        glPushMatrix();
        glTranslatef(0.0f, 2.72f, 0.08f);
        drawBox(0.82f, 0.16f, 0.82f);
        glPopMatrix();
        glPushMatrix();
        glTranslatef(0.0f, 3.55f, 0.08f);
        gluSphere(q, 0.11, 8, 6);
        glPopMatrix();
    }

    glPopMatrix();
    gluDeleteQuadric(q);
}

static void drawChristmasProps() {
    GLUquadric* q = gluNewQuadric();
    glPushMatrix();
    glTranslatef(-10.0f, 0.0f, -10.0f);

    // Trunk
    glColor3f(0.35f, 0.22f, 0.13f);
    glPushMatrix();
    glRotatef(-90.0f, 1.0f, 0.0f, 0.0f);
    gluCylinder(q, 0.9, 0.7, 2.2, 10, 1);
    glPopMatrix();

    // Tree tiers
    const float tiers[3][3] = {
        {4.2f, 2.2f, 4.4f},
        {3.2f, 4.8f, 3.8f},
        {2.2f, 7.1f, 3.2f}
    };
    for (int i = 0; i < 3; ++i) {
        glColor3f(0.08f, 0.38f + i * 0.06f, 0.18f);
        glPushMatrix();
        glTranslatef(0.0f, tiers[i][1], 0.0f);
        glRotatef(-90.0f, 1.0f, 0.0f, 0.0f);
        gluCylinder(q, tiers[i][0], 0.0, tiers[i][2], 12, 1);
        glPopMatrix();

        // Ornaments
        for (int k = 0; k < 8; ++k) {
            float a = (static_cast<float>(k) / 8.0f) * 2.0f * PI;
            if (k % 3 == 0) glColor3f(1.0f, 0.2f, 0.2f);
            else if (k % 3 == 1) glColor3f(1.0f, 0.85f, 0.1f);
            else glColor3f(0.25f, 0.75f, 1.0f);
            glPushMatrix();
            glTranslatef(cosf(a) * tiers[i][0] * 0.72f, tiers[i][1] + 0.5f, sinf(a) * tiers[i][0] * 0.72f);
            gluSphere(q, 0.24, 6, 6);
            glPopMatrix();
        }
    }

    // Star topper
    glColor3f(1.0f, 0.9f, 0.2f);
    glPushMatrix();
    glTranslatef(0.0f, 10.6f, 0.0f);
    gluSphere(q, 0.55, 8, 6);
    glPopMatrix();

    // Gifts
    const float giftCol[4][3] = {{0.86f, 0.15f, 0.15f}, {0.15f, 0.39f, 0.92f}, {0.98f, 0.8f, 0.08f}, {0.58f, 0.2f, 0.92f}};
    for (int i = 0; i < 6; ++i) {
        float a = (static_cast<float>(i) / 6.0f) * 2.0f * PI;
        glColor3f(giftCol[i % 4][0], giftCol[i % 4][1], giftCol[i % 4][2]);
        glPushMatrix();
        glTranslatef(cosf(a) * 4.5f, 0.55f, sinf(a) * 4.5f);
        drawBox(1.3f, 1.1f, 1.3f);
        glPopMatrix();
    }
    glPopMatrix();

    // Candy canes around arena
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, g_texStripe);
    gluQuadricTexture(q, GL_TRUE);
    glColor3f(1.0f, 1.0f, 1.0f);
    for (int i = 0; i < 6; ++i) {
        float a = (static_cast<float>(i) / 6.0f) * 2.0f * PI + 0.3f;
        glPushMatrix();
        glTranslatef(cosf(a) * 26.0f, 0.0f, sinf(a) * 26.0f);
        glRotatef(-90.0f, 1.0f, 0.0f, 0.0f);
        gluCylinder(q, 0.35, 0.35, 5.5, 10, 1);
        glPopMatrix();
    }
    glDisable(GL_TEXTURE_2D);
    gluDeleteQuadric(q);
}

// =========================================================================
// SIMULATION STEP
// =========================================================================
static void update(float dt) {
    g_elapsed += dt;

    // Snowfall
    if (g_isXmas) {
        for (auto& sf : g_snow) {
            sf.y -= sf.speed * dt;
            sf.x += sinf(g_elapsed + sf.z) * 0.5f * dt;
            if (sf.y < 0.0f) sf.y = 28.0f;
        }
    }

    // Crate physics
    for (auto& c : g_crates) {
        c.vy -= 26.0f * dt;
        c.x += c.vx * dt;
        c.y += c.vy * dt;
        c.z += c.vz * dt;
        c.rx += c.vrx * dt;
        c.ry += c.vry * dt;
        c.rz += c.vrz * dt;

        if (c.y < c.halfSize) {
            c.y = c.halfSize;
            c.vy = -c.vy * 0.25f;
            if (fabsf(c.vy) < 0.4f) c.vy = 0.0f;
            c.vx *= expf(-3.2f * dt);
            c.vz *= expf(-3.2f * dt);
            c.vrx *= expf(-3.5f * dt);
            c.vry *= expf(-3.5f * dt);
            c.vrz *= expf(-3.5f * dt);
        }

        float cr = sqrtf(c.x * c.x + c.z * c.z);
        if (cr > 39.0f) {
            c.x *= 39.0f / cr;
            c.z *= 39.0f / cr;
            c.vx = -c.vx * 0.6f;
            c.vz = -c.vz * 0.6f;
        }
    }

    if (!g_playing) return;

    // Player controls
    float moveF = 0.0f;
    if (g_keys['W'] || g_keys[VK_UP])    moveF += 1.0f;
    if (g_keys['S'] || g_keys[VK_DOWN])  moveF -= 1.0f;
    if (g_keys['A'] || g_keys[VK_LEFT])  g_player.yaw += 2.6f * dt;
    if (g_keys['D'] || g_keys[VK_RIGHT]) g_player.yaw -= 2.6f * dt;

    if (moveF != 0.0f) {
        g_player.vx += sinf(g_player.yaw) * moveF * 34.0f * dt;
        g_player.vz += cosf(g_player.yaw) * moveF * 34.0f * dt;
    }

    g_player.vy -= 28.0f * dt;
    g_player.x += g_player.vx * dt;
    g_player.y += g_player.vy * dt;
    g_player.z += g_player.vz * dt;
    g_player.vx *= expf(-3.8f * dt);
    g_player.vz *= expf(-3.8f * dt);

    if (g_player.y <= 0.0f) {
        g_player.y = 0.0f;
        g_player.vy = 0.0f;
        g_player.ground = true;
    }
    float pr = sqrtf(g_player.x * g_player.x + g_player.z * g_player.z);
    if (pr > 40.0f) {
        g_player.x *= 40.0f / pr;
        g_player.z *= 40.0f / pr;
    }
    g_player.phase += sqrtf(g_player.vx * g_player.vx + g_player.vz * g_player.vz) * dt * 1.4f;

    // Player shoving crates
    for (auto& c : g_crates) {
        float dx = c.x - g_player.x;
        float dz = c.z - g_player.z;
        float d = sqrtf(dx * dx + dz * dz);
        if (d < 1.65f && fabsf(g_player.y + 0.8f - c.y) < 1.5f) {
            if (d < 0.001f) d = 1.0f;
            c.vx += (dx / d) * 10.0f;
            c.vz += (dz / d) * 10.0f;
            c.vrx = frand(-120.0f, 120.0f);
            c.vry = frand(-120.0f, 120.0f);
            c.vrz = frand(-120.0f, 120.0f);
        }
    }

    // Bots fleeing AI
    int remaining = 0;
    for (auto& b : g_bots) {
        if (b.caught) continue;
        remaining++;

        float dx = b.x - g_player.x;
        float dz = b.z - g_player.z;
        float d = sqrtf(dx * dx + dz * dz);
        if (d < 0.001f) d = 1.0f;

        if (d < 1.65f && fabsf(b.y - g_player.y) < 2.0f) {
            b.caught = true;
            remaining--;
            continue;
        }

        float speed = g_isXmas ? 8.2f : 7.5f;
        float k = min(1.0f, 3.0f * dt);
        b.vx += ((dx / d) * speed - b.vx) * k;
        b.vz += ((dz / d) * speed - b.vz) * k;

        b.vy -= 28.0f * dt;
        b.x += b.vx * dt;
        b.y += b.vy * dt;
        b.z += b.vz * dt;
        if (b.y <= 0.0f) {
            b.y = 0.0f;
            b.vy = 0.0f;
            b.ground = true;
        }

        float br = sqrtf(b.x * b.x + b.z * b.z);
        if (br > 39.0f) {
            b.x *= 39.0f / br;
            b.z *= 39.0f / br;
            b.vx = -b.vx * 0.8f;
            b.vz = -b.vz * 0.8f;
        }

        b.yaw = atan2f(b.vx, b.vz);
        b.phase += sqrtf(b.vx * b.vx + b.vz * b.vz) * dt * 1.4f;
    }

    if (remaining == 0) {
        g_playing = false;
        g_winTime = g_elapsed - g_startTime;
    }
}

// =========================================================================
// RENDER SCENE + HUD
// =========================================================================
static void render() {
    if (g_isXmas) glClearColor(0.118f, 0.227f, 0.541f, 1.0f);
    else          glClearColor(0.322f, 0.718f, 0.969f, 1.0f);

    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_LIGHTING);
    glEnable(GL_LIGHT0);
    glEnable(GL_COLOR_MATERIAL);

    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    gluPerspective(62.0, static_cast<double>(g_winW) / max(1, g_winH), 0.1, 200.0);

    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();

    if (g_playing) {
        float camX = g_player.x - sinf(g_player.yaw) * 8.5f;
        float camY = g_player.y + 4.8f;
        float camZ = g_player.z - cosf(g_player.yaw) * 8.5f;
        gluLookAt(
            camX, camY, camZ,
            g_player.x + sinf(g_player.yaw) * 2.5f, g_player.y + 1.8f, g_player.z + cosf(g_player.yaw) * 2.5f,
            0.0f, 1.0f, 0.0f
        );
    } else {
        float a = g_elapsed * 0.25f;
        gluLookAt(sinf(a) * 24.0f, 10.0f, cosf(a) * 24.0f, 0.0f, 2.0f, 0.0f, 0.0f, 1.0f, 0.0f);
    }

    GLfloat lightPos[] = { 30.0f, 42.0f, 30.0f, 1.0f };
    GLfloat lightAmb[] = { 0.35f, 0.35f, 0.40f, 1.0f };
    GLfloat lightDif[] = { 0.95f, 0.93f, 0.88f, 1.0f };
    glLightfv(GL_LIGHT0, GL_POSITION, lightPos);
    glLightfv(GL_LIGHT0, GL_AMBIENT, lightAmb);
    glLightfv(GL_LIGHT0, GL_DIFFUSE, lightDif);

    // Ground plane
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, g_isXmas ? g_texSnow : g_texGrass);
    glColor3f(1.0f, 1.0f, 1.0f);
    glBegin(GL_QUADS);
    glNormal3f(0.0f, 1.0f, 0.0f);
    glTexCoord2f(0.0f,  0.0f);  glVertex3f(-55.0f, 0.0f, -55.0f);
    glTexCoord2f(22.0f, 0.0f);  glVertex3f( 55.0f, 0.0f, -55.0f);
    glTexCoord2f(22.0f, 22.0f); glVertex3f( 55.0f, 0.0f,  55.0f);
    glTexCoord2f(0.0f,  22.0f); glVertex3f(-55.0f, 0.0f,  55.0f);
    glEnd();
    glDisable(GL_TEXTURE_2D);

    // Crates
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, g_texCrate);
    glColor3f(1.0f, 1.0f, 1.0f);
    for (const auto& c : g_crates) {
        glPushMatrix();
        glTranslatef(c.x, c.y, c.z);
        glRotatef(c.rx, 1.0f, 0.0f, 0.0f);
        glRotatef(c.ry, 0.0f, 1.0f, 0.0f);
        glRotatef(c.rz, 0.0f, 0.0f, 1.0f);
        drawBox(c.halfSize * 2.0f, c.halfSize * 2.0f, c.halfSize * 2.0f);
        glPopMatrix();
    }
    glDisable(GL_TEXTURE_2D);

    // Christmas decorations
    if (g_isXmas) {
        drawChristmasProps();
        glDisable(GL_LIGHTING);
        glColor3f(1.0f, 1.0f, 1.0f);
        glPointSize(3.0f);
        glBegin(GL_POINTS);
        for (const auto& sf : g_snow) glVertex3f(sf.x, sf.y, sf.z);
        glEnd();
        glEnable(GL_LIGHTING);
    }

    // Gorillas
    drawGorilla(g_player);
    for (const auto& b : g_bots) {
        if (!b.caught) drawGorilla(b);
    }

    // =========================================================================
    // 2D OVERLAY HUD & FLASHING BANNER
    // =========================================================================
    glDisable(GL_LIGHTING);
    glDisable(GL_DEPTH_TEST);
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glOrtho(0, g_winW, g_winH, 0, -1, 1);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();

    bool flashOn = (static_cast<int>(g_elapsed * 2.4f) % 2) == 0;
    if (g_isXmas) {
        drawText2D(g_winW * 0.5f - 175.0f, 34.0f, "SUPER-CHRISTMAS UPDATE LIVE!", 1.0f, flashOn ? 0.9f : 0.4f, 0.2f);
    } else if (flashOn) {
        drawText2D(g_winW * 0.5f - 195.0f, 34.0f, "5 DAYS LATER IT'S GETTING A BIG UPDATE!", 1.0f, 0.88f, 0.25f);
    }

    int left = 0;
    for (const auto& b : g_bots) if (!b.caught) left++;
    char hud[128];
    if (g_playing) {
        sprintf_s(hud, "Gorillas left: %d   |   [WASD] Move  [SPACE] Jump  [R] Roar  [C] Preview Dec 25", left);
        drawText2D(20.0f, g_winH - 22.0f, hud, 1.0f, 1.0f, 1.0f);
    } else if (g_winTime > 0.0f) {
        sprintf_s(hud, "YOU CAUGHT ALL 7 IN %.1fs!  Press ENTER to Play Again", g_winTime);
        drawText2D(g_winW * 0.5f - 230.0f, g_winH * 0.5f, hud, 1.0f, 0.9f, 0.3f);
    } else {
        drawText2D(g_winW * 0.5f - 170.0f, g_winH * 0.5f - 10.0f, "GORILLA DASH 3D (WINDOWS C++ PORT)", 1.0f, 1.0f, 1.0f);
        drawText2D(g_winW * 0.5f - 150.0f, g_winH * 0.5f + 22.0f, "Press ENTER to Play  |  [C] Preview Dec 25", 1.0f, 0.9f, 0.35f);
    }

    SwapBuffers(g_hdc);
}

// =========================================================================
// WIN32 WINDOW PROCEDURE & ENTRY POINT
// =========================================================================
static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_SIZE:
            g_winW = LOWORD(lp);
            g_winH = HIWORD(lp);
            glViewport(0, 0, g_winW, g_winH);
            return 0;
        case WM_KEYDOWN:
            if (wp < 256) g_keys[wp] = true;
            if (wp == VK_ESCAPE) g_running = false;
            if (wp == VK_RETURN && !g_playing) { resetGame(); g_playing = true; }
            if (wp == VK_SPACE && g_playing && g_player.ground) {
                g_player.vy = 12.0f;
                g_player.ground = false;
            }
            if (wp == 'R') doRoar();
            if (wp == 'C') g_isXmas = !g_isXmas;
            return 0;
        case WM_KEYUP:
            if (wp < 256) g_keys[wp] = false;
            return 0;
        case WM_CLOSE:
        case WM_DESTROY:
            g_running = false;
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcA(hwnd, msg, wp, lp);
}

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE, LPSTR, int) {
    srand(static_cast<unsigned int>(time(NULL)));
    g_isXmas = detectChristmasDate();

    WNDCLASSA wc = {};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.lpszClassName = "GorillaDash3DClass";
    RegisterClassA(&wc);

    HWND hwnd = CreateWindowA(
        wc.lpszClassName,
        "Gorilla Dash 3D - Super-Christmas Edition (C++ Windows Port)",
        WS_OVERLAPPEDWINDOW | WS_VISIBLE,
        CW_USEDEFAULT, CW_USEDEFAULT, g_winW, g_winH,
        NULL, NULL, hInst, NULL
    );

    g_hdc = GetDC(hwnd);
    PIXELFORMATDESCRIPTOR pfd = {};
    pfd.nSize = sizeof(pfd);
    pfd.nVersion = 1;
    pfd.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
    pfd.iPixelType = PFD_TYPE_RGBA;
    pfd.cColorBits = 32;
    pfd.cDepthBits = 24;
    int pf = ChoosePixelFormat(g_hdc, &pfd);
    SetPixelFormat(g_hdc, pf, &pfd);

    g_hrc = wglCreateContext(g_hdc);
    wglMakeCurrent(g_hdc, g_hrc);

    initTextures();
    initFont();
    resetGame();

    LARGE_INTEGER freq, prev, curr;
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&prev);

    MSG msg;
    while (g_running) {
        while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessageA(&msg);
        }
        QueryPerformanceCounter(&curr);
        float dt = static_cast<float>(curr.QuadPart - prev.QuadPart) / static_cast<float>(freq.QuadPart);
        prev = curr;
        if (dt > 0.05f) dt = 0.05f;

        update(dt);
        render();
    }

    wglMakeCurrent(NULL, NULL);
    wglDeleteContext(g_hrc);
    ReleaseDC(hwnd, g_hdc);
    return 0;
}