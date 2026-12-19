// PS4 menus: the game select (every folder in /data/butterscotch with a data.win), help for copying games over FTP
// when there are none, and the touchpad pause menu drawn over the frozen game. Text is drawn with scissored clears,
// which work even without the shader compiler; see-through boxes and pictures use one small shader when it builds.
#include <stdbool.h>
#include <ctype.h>
#include <dirent.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>
#include <orbis/libkernel.h>
#include <orbis/Pigletv2VSH.h>
#include <orbis/Pad.h>
#include <SDL2/SDL.h>

#include "ps4_menu.h"
#include "gettime.h"
#include "log.h"
#include "platformdefs.h"
#include "image_decoder.h"

#define ROOT "/data/butterscotch"
#define W 1920
#define H 1080
#define MAX_GAMES 64

extern bool glCommonIntegerScale; // gl_common.h pulls in glad, which clashes with Piglet's GLES2 headers

Ps4Settings ps4Settings;

// ===[ Settings ]===

static void applySettings(void) {
    glCommonIntegerScale = ps4Settings.pixelPerfect;
}

static void loadSettings(void) {
    FILE* file = fopen(ROOT "/settings.txt", "r");
    if (file) {
        char line[64];
        int value;
        while (fgets(line, sizeof(line), file)) {
            if (sscanf(line, "swap_confirm=%d", &value) == 1) ps4Settings.swapConfirm = value != 0;
            else if (sscanf(line, "pixel_perfect=%d", &value) == 1) ps4Settings.pixelPerfect = value != 0;
        }
        fclose(file);
    }
    applySettings();
}

static void saveSettings(void) {
    applySettings();
    FILE* file = fopen(ROOT "/settings.txt", "w");
    if (!file) return;
    fprintf(file, "swap_confirm=%d\npixel_perfect=%d\n", ps4Settings.swapConfirm, ps4Settings.pixelPerfect);
    fclose(file);
}

static uint32_t confirmButton(void) { return ps4Settings.swapConfirm ? ORBIS_PAD_BUTTON_CIRCLE : ORBIS_PAD_BUTTON_CROSS; }
static uint32_t backButton(void) { return ps4Settings.swapConfirm ? ORBIS_PAD_BUTTON_CROSS : ORBIS_PAD_BUTTON_CIRCLE; }
static const char* confirmName(void) { return ps4Settings.swapConfirm ? "CIRCLE" : "CROSS"; }
static const char* backName(void) { return ps4Settings.swapConfirm ? "CROSS" : "CIRCLE"; }

// ===[ Text: 5x7 letters, each row's runs of lit pixels drawn as one scissored clear ]===

static const uint8_t font[128][7] = {
    ['A'] = {0x0E, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11}, ['B'] = {0x1E, 0x11, 0x11, 0x1E, 0x11, 0x11, 0x1E},
    ['C'] = {0x0E, 0x11, 0x10, 0x10, 0x10, 0x11, 0x0E}, ['D'] = {0x1E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x1E},
    ['E'] = {0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x1F}, ['F'] = {0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x10},
    ['G'] = {0x0E, 0x11, 0x10, 0x17, 0x11, 0x11, 0x0F}, ['H'] = {0x11, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11},
    ['I'] = {0x0E, 0x04, 0x04, 0x04, 0x04, 0x04, 0x0E}, ['J'] = {0x07, 0x02, 0x02, 0x02, 0x02, 0x12, 0x0C},
    ['K'] = {0x11, 0x12, 0x14, 0x18, 0x14, 0x12, 0x11}, ['L'] = {0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x1F},
    ['M'] = {0x11, 0x1B, 0x15, 0x15, 0x11, 0x11, 0x11}, ['N'] = {0x11, 0x19, 0x15, 0x13, 0x11, 0x11, 0x11},
    ['O'] = {0x0E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E}, ['P'] = {0x1E, 0x11, 0x11, 0x1E, 0x10, 0x10, 0x10},
    ['Q'] = {0x0E, 0x11, 0x11, 0x11, 0x15, 0x12, 0x0D}, ['R'] = {0x1E, 0x11, 0x11, 0x1E, 0x14, 0x12, 0x11},
    ['S'] = {0x0F, 0x10, 0x10, 0x0E, 0x01, 0x01, 0x1E}, ['T'] = {0x1F, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04},
    ['U'] = {0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E}, ['V'] = {0x11, 0x11, 0x11, 0x11, 0x11, 0x0A, 0x04},
    ['W'] = {0x11, 0x11, 0x11, 0x15, 0x15, 0x15, 0x0A}, ['X'] = {0x11, 0x11, 0x0A, 0x04, 0x0A, 0x11, 0x11},
    ['Y'] = {0x11, 0x11, 0x0A, 0x04, 0x04, 0x04, 0x04}, ['Z'] = {0x1F, 0x01, 0x02, 0x04, 0x08, 0x10, 0x1F},
    ['0'] = {0x0E, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0E}, ['1'] = {0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x0E},
    ['2'] = {0x0E, 0x11, 0x01, 0x02, 0x04, 0x08, 0x1F}, ['3'] = {0x1F, 0x02, 0x04, 0x02, 0x01, 0x11, 0x0E},
    ['4'] = {0x02, 0x06, 0x0A, 0x12, 0x1F, 0x02, 0x02}, ['5'] = {0x1F, 0x10, 0x1E, 0x01, 0x01, 0x11, 0x0E},
    ['6'] = {0x06, 0x08, 0x10, 0x1E, 0x11, 0x11, 0x0E}, ['7'] = {0x1F, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08},
    ['8'] = {0x0E, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x0E}, ['9'] = {0x0E, 0x11, 0x11, 0x0F, 0x01, 0x02, 0x0C},
    ['.'] = {0x00, 0x00, 0x00, 0x00, 0x00, 0x0C, 0x0C}, [','] = {0x00, 0x00, 0x00, 0x00, 0x0C, 0x04, 0x08},
    [':'] = {0x00, 0x0C, 0x0C, 0x00, 0x0C, 0x0C, 0x00}, ['/'] = {0x01, 0x01, 0x02, 0x04, 0x08, 0x10, 0x10},
    ['-'] = {0x00, 0x00, 0x00, 0x1F, 0x00, 0x00, 0x00}, ['_'] = {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x1F},
    ['('] = {0x02, 0x04, 0x08, 0x08, 0x08, 0x04, 0x02}, [')'] = {0x08, 0x04, 0x02, 0x02, 0x02, 0x04, 0x08},
    ['<'] = {0x02, 0x04, 0x08, 0x10, 0x08, 0x04, 0x02}, ['>'] = {0x08, 0x04, 0x02, 0x01, 0x02, 0x04, 0x08},
    ['\''] = {0x04, 0x04, 0x08, 0x00, 0x00, 0x00, 0x00}, ['!'] = {0x04, 0x04, 0x04, 0x04, 0x04, 0x00, 0x04},
    ['?'] = {0x0E, 0x11, 0x01, 0x02, 0x04, 0x00, 0x04}, ['+'] = {0x00, 0x04, 0x04, 0x1F, 0x04, 0x04, 0x00},
    ['='] = {0x00, 0x00, 0x1F, 0x00, 0x1F, 0x00, 0x00}, ['&'] = {0x0C, 0x12, 0x14, 0x08, 0x15, 0x12, 0x0D},
};

typedef struct { float r, g, b; } Color;
static const Color WHITE = {1.0f, 1.0f, 1.0f}, GREY = {0.55f, 0.55f, 0.6f}, SHADOW = {0.0f, 0.0f, 0.0f};
static const Color BUTTERSCOTCH = {0.95f, 0.69f, 0.36f}; // the pie logo's crust

static void fillRect(int x, int y, int w, int h, Color c) {
    glEnable(GL_SCISSOR_TEST);
    glScissor(x, H - y - h, w, h); // GL counts y from the bottom
    glClearColor(c.r, c.g, c.b, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
}

static int textWidth(const char* text, int scale) {
    return (int) strlen(text) * 6 * scale - scale;
}

static void drawTextPlain(const char* text, int x, int y, int scale, Color c) {
    for (; *text; text++, x += 6 * scale) {
        const uint8_t* glyph = font[toupper((unsigned char) *text) & 127];
        for (int row = 0; row < 7; row++) {
            for (int col = 0; col < 5;) {
                if (!(glyph[row] & (0x10 >> col))) { col++; continue; }
                int start = col;
                while (col < 5 && (glyph[row] & (0x10 >> col))) col++;
                fillRect(x + start * scale, y + row * scale, (col - start) * scale, scale, c);
            }
        }
    }
}

// x < 0 centers the text; y is its top.
static void drawText(const char* text, int x, int y, int scale, Color c) {
    if (x < 0) x = (W - textWidth(text, scale)) / 2;
    int shadow = scale / 2 > 1 ? scale / 2 : 1;
    drawTextPlain(text, x + shadow, y + shadow, scale, SHADOW);
    drawTextPlain(text, x, y, scale, c);
}

// ===[ Shader quads: see-through boxes, the logo, the frozen game picture ]===

static GLuint program;
static GLint uScreen, uColor, uTextured;
static bool shaderTried;

static GLuint compileShader(GLenum type, const char* source) {
    GLuint shader = glCreateShader(type);
    glShaderSource(shader, 1, &source, NULL);
    glCompileShader(shader);
    GLint ok = 0;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char info[256] = "";
        glGetShaderInfoLog(shader, sizeof(info), NULL, info);
        logError("PS4 menu: shader failed: %s\n", info);
        glDeleteShader(shader);
        return 0;
    }
    return shader;
}

static void initShader(void) {
    if (shaderTried) return;
    shaderTried = true;
    GLuint vs = compileShader(GL_VERTEX_SHADER,
        "attribute vec2 pos; attribute vec2 texcoord; uniform vec2 screen; varying vec2 uv;\n"
        "void main() { uv = texcoord; gl_Position = vec4(pos.x / screen.x * 2.0 - 1.0, 1.0 - pos.y / screen.y * 2.0, 0.0, 1.0); }\n");
    GLuint fs = compileShader(GL_FRAGMENT_SHADER,
        "precision mediump float; uniform sampler2D tex; uniform vec4 color; uniform float textured; varying vec2 uv;\n"
        "void main() { gl_FragColor = textured > 0.5 ? texture2D(tex, uv) * color : color; }\n");
    if (!vs || !fs) return;
    program = glCreateProgram();
    glAttachShader(program, vs);
    glAttachShader(program, fs);
    glBindAttribLocation(program, 0, "pos");
    glBindAttribLocation(program, 1, "texcoord");
    glLinkProgram(program);
    GLint ok = 0;
    glGetProgramiv(program, GL_LINK_STATUS, &ok);
    if (!ok) {
        logError("PS4 menu: shader link failed\n");
        glDeleteProgram(program);
        program = 0;
        return;
    }
    uScreen = glGetUniformLocation(program, "screen");
    uColor = glGetUniformLocation(program, "color");
    uTextured = glGetUniformLocation(program, "textured");
}

// flipY for pictures copied from the screen, whose rows run bottom to top.
static void drawQuad(float x, float y, float w, float h, float r, float g, float b, float a, GLuint texture, bool flipY) {
    if (!program) return;
    float v0 = flipY ? 1.0f : 0.0f, v1 = flipY ? 0.0f : 1.0f;
    const float vertices[] = {x, y, 0, v0, x + w, y, 1, v0, x, y + h, 0, v1, x + w, y + h, 1, v1};
    glDisable(GL_SCISSOR_TEST);
    glUseProgram(program);
    glUniform2f(uScreen, W, H);
    glUniform4f(uColor, r, g, b, a);
    glUniform1f(uTextured, texture ? 1.0f : 0.0f);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, texture);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), vertices);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), vertices + 2);
    glEnableVertexAttribArray(0);
    glEnableVertexAttribArray(1);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
}

static GLuint makeTexture(GLint filter) {
    GLuint texture;
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    return texture;
}

// The .pkg's own icon (Butterscotch's pie), read back from the app's install folder.
static GLuint loadLogo(void) {
    static GLuint logo;
    static bool tried;
    if (tried || !program) return logo;
    tried = true;
    FILE* file = fopen("/app0/sce_sys/icon0.png", "rb");
    if (!file) return 0;
    fseek(file, 0, SEEK_END);
    long size = ftell(file);
    fseek(file, 0, SEEK_SET);
    uint8_t* png = malloc((size_t) size);
    int w = 0, h = 0;
    uint8_t* pixels = NULL;
    if (png && fread(png, 1, (size_t) size, file) == (size_t) size) pixels = ImageDecoder_decodeToRgba(png, (size_t) size, false, &w, &h);
    fclose(file);
    free(png);
    if (!pixels) return 0;
    logo = makeTexture(GL_NEAREST);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    free(pixels);
    return logo;
}

static void beginMenuFrame(void) {
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, W, H);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_STENCIL_TEST);
    glEnable(GL_BLEND);
    glBlendEquation(GL_FUNC_ADD);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    for (GLuint i = 2; i < 8; i++) glDisableVertexAttribArray(i);
}

// ===[ Input: new presses, and Confirm / Back that act on release so the game never sees them held ]===

typedef struct { uint32_t last, armed; } MenuInput;

static uint32_t readMenuInput(MenuInput* input, uint32_t* released) {
    uint32_t buttons = ps4ReadPad();
    uint32_t pressed = buttons & ~input->last;
    input->last = buttons;
    input->armed |= pressed & (confirmButton() | backButton() | ORBIS_PAD_BUTTON_TOUCH_PAD);
    *released = input->armed & ~buttons;
    input->armed &= buttons;
    return pressed;
}

static int moveSelection(int selected, int count, uint32_t pressed) {
    if (pressed & ORBIS_PAD_BUTTON_DOWN) return (selected + 1) % count;
    if (pressed & ORBIS_PAD_BUTTON_UP) return (selected + count - 1) % count;
    return selected;
}

// The selected row gets a softly pulsing bar.
static void drawRow(const char* label, int y, int scale, bool selected, int barX, int barW) {
    if (selected) {
        float pulse = 0.30f + 0.12f * sinf((float) (nowNanos() % 2000000000ull) / 1e9f * 3.14159f);
        if (program) drawQuad(barX, y - scale * 2, barW, scale * 11, BUTTERSCOTCH.r, BUTTERSCOTCH.g, BUTTERSCOTCH.b, pulse, 0, false);
        else fillRect(barX, y - scale * 2, barW, scale * 11, (Color) {0.35f, 0.25f, 0.13f});
    }
    drawText(label, -1, y, scale, selected ? (Color) {1.0f, 0.93f, 0.55f} : WHITE);
}

// ===[ Game select ]===

static int compareNames(const void* a, const void* b) {
    return strcasecmp((const char*) a, (const char*) b);
}

static int scanGames(char names[][64]) {
    int count = 0;
    DIR* dir = opendir(ROOT);
    if (!dir) return 0;
    struct dirent* entry;
    while (count < MAX_GAMES && (entry = readdir(dir))) {
        if (entry->d_name[0] == '.' || strlen(entry->d_name) >= 64) continue;
        char path[160];
        snprintf(path, sizeof(path), ROOT "/%s/data.win", entry->d_name);
        if (access(path, F_OK) == 0) snprintf(names[count++], 64, "%s", entry->d_name);
    }
    closedir(dir);
    qsort(names, (size_t) count, 64, compareNames);
    return count;
}

static void drawBackground(void) {
    glDisable(GL_SCISSOR_TEST);
    glClearColor(0.10f, 0.07f, 0.09f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    // A warm glow behind the list, built from stacked see-through bands.
    for (int i = 0; i < 8; i++) drawQuad(0, 300 + i * 40, W, 640 - i * 80, 0.95f, 0.6f, 0.3f, 0.025f, 0, false);
}

static void drawHeader(const char* subtitle) {
    GLuint logo = loadLogo();
    // Logo (160) + gap (30) + title (710 wide) = 900, centered.
    if (logo) drawQuad(W / 2 - 450, 60, 160, 160, 1, 1, 1, 1, logo, false);
    drawText("BUTTERSCOTCH", logo ? W / 2 - 260 : -1, 92, 10, BUTTERSCOTCH);
    drawText(subtitle, logo ? W / 2 - 258 : -1, 182, 4, GREY);
}

static void drawHelp(void) {
    static const char* const lines[] = {
        "NO GAMES FOUND",
        "",
        "COPY YOUR OWN GAME FILES TO THE PS4 OVER FTP:",
        "1. TURN ON THE FTP SERVER IN GOLDHEN'S SETTINGS.",
        "2. FIND THE PS4'S IP: SETTINGS > NETWORK > VIEW CONNECTION STATUS.",
        "3. ON A PC, CONNECT AN FTP APP (E.G. FILEZILLA) TO IT ON PORT 2121.",
        "4. MAKE A FOLDER FOR THE GAME IN /DATA/BUTTERSCOTCH/",
        "5. COPY THE WHOLE GAME FOLDER FROM YOUR PC INTO IT, SO THAT",
        "   DATA.WIN ENDS UP AT /DATA/BUTTERSCOTCH/<GAME>/DATA.WIN",
        "   E.G. /DATA/BUTTERSCOTCH/DELTARUNE/DATA.WIN",
    };
    int y = 300;
    for (size_t i = 0; i < sizeof(lines) / sizeof(lines[0]); i++, y += 52)
        drawText(lines[i], i == 0 ? -1 : 150, y, i == 0 ? 6 : 4, i == 0 ? BUTTERSCOTCH : WHITE); // 70 letters max
}

static void drawFooter(const char* text) {
    drawText(text, -1, H - 90, 4, GREY);
    if (!program) drawText("SHADER COMPILER MISSING: GAMES WILL NOT DRAW. SEE THE README.", -1, H - 150, 4, (Color) {1.0f, 0.4f, 0.4f});
}

bool ps4PickGame(char* folder, size_t size) {
    static bool started;
    if (!started) {
        started = true;
        if (!platformInit(W, H, "", false, true)) return false;
        loadSettings();
        initShader();
    }

    for (;;) {
        static char names[MAX_GAMES][64];
        int count = scanGames(names);
        int selected = 0;
        MenuInput input = {UINT32_MAX, 0};
        for (bool rescan = false; !rescan;) {
            uint32_t released;
            uint32_t pressed = readMenuInput(&input, &released);
            if (count) selected = moveSelection(selected, count, pressed);
            if (released & confirmButton()) {
                if (!count) { rescan = true; continue; }
                snprintf(folder, size, "%s", names[selected]);
                return true;
            }

            beginMenuFrame();
            drawBackground();
            drawHeader(count ? "PICK A GAME" : "SETUP");
            char footer[96];
            if (count) {
                const int rows = 7, rowH = 84;
                int top = selected - rows / 2;
                if (top > count - rows) top = count - rows;
                if (top < 0) top = 0;
                for (int i = top; i < count && i < top + rows; i++)
                    drawRow(names[i], 330 + (i - top) * rowH, 7, i == selected, 360, W - 720);
                snprintf(footer, sizeof(footer), "%s: PLAY     TOUCHPAD IN GAME: MENU", confirmName());
            } else {
                drawHelp();
                snprintf(footer, sizeof(footer), "%s: LOOK AGAIN", confirmName());
            }
            drawFooter(footer);
            ps4Present();
            sceKernelUsleep(16000);
        }
    }
}

// ===[ Pause menu, over the frozen game ]===

typedef struct {
    GLint program, arrayBuffer, activeTexture, texture0, framebuffer, viewport[4], scissorBox[4];
    GLint blendSrcRgb, blendDstRgb, blendSrcAlpha, blendDstAlpha, blendEqRgb, blendEqAlpha;
    GLfloat clearColor[4];
    GLboolean colorMask[4], scissor, blend, depth, cull, stencil, attribEnabled[8];
} GlState;

static void saveGlState(GlState* s) {
    glGetIntegerv(GL_CURRENT_PROGRAM, &s->program);
    glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &s->arrayBuffer);
    glGetIntegerv(GL_ACTIVE_TEXTURE, &s->activeTexture);
    glActiveTexture(GL_TEXTURE0);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &s->texture0);
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &s->framebuffer);
    glGetIntegerv(GL_VIEWPORT, s->viewport);
    glGetIntegerv(GL_SCISSOR_BOX, s->scissorBox);
    glGetIntegerv(GL_BLEND_SRC_RGB, &s->blendSrcRgb);
    glGetIntegerv(GL_BLEND_DST_RGB, &s->blendDstRgb);
    glGetIntegerv(GL_BLEND_SRC_ALPHA, &s->blendSrcAlpha);
    glGetIntegerv(GL_BLEND_DST_ALPHA, &s->blendDstAlpha);
    glGetIntegerv(GL_BLEND_EQUATION_RGB, &s->blendEqRgb);
    glGetIntegerv(GL_BLEND_EQUATION_ALPHA, &s->blendEqAlpha);
    glGetFloatv(GL_COLOR_CLEAR_VALUE, s->clearColor);
    glGetBooleanv(GL_COLOR_WRITEMASK, s->colorMask);
    s->scissor = glIsEnabled(GL_SCISSOR_TEST);
    s->blend = glIsEnabled(GL_BLEND);
    s->depth = glIsEnabled(GL_DEPTH_TEST);
    s->cull = glIsEnabled(GL_CULL_FACE);
    s->stencil = glIsEnabled(GL_STENCIL_TEST);
    for (GLuint i = 0; i < 8; i++) {
        GLint enabled = 0;
        glGetVertexAttribiv(i, GL_VERTEX_ATTRIB_ARRAY_ENABLED, &enabled);
        s->attribEnabled[i] = enabled != 0;
    }
}

static void setEnabled(GLenum cap, GLboolean on) {
    if (on) glEnable(cap);
    else glDisable(cap);
}

// The renderer sets its vertex pointers before every draw, so only which arrays are on needs putting back.
static void restoreGlState(const GlState* s) {
    glUseProgram((GLuint) s->program);
    glBindBuffer(GL_ARRAY_BUFFER, (GLuint) s->arrayBuffer);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, (GLuint) s->texture0);
    glActiveTexture((GLenum) s->activeTexture);
    glBindFramebuffer(GL_FRAMEBUFFER, (GLuint) s->framebuffer);
    glViewport(s->viewport[0], s->viewport[1], s->viewport[2], s->viewport[3]);
    glScissor(s->scissorBox[0], s->scissorBox[1], s->scissorBox[2], s->scissorBox[3]);
    glBlendFuncSeparate((GLenum) s->blendSrcRgb, (GLenum) s->blendDstRgb, (GLenum) s->blendSrcAlpha, (GLenum) s->blendDstAlpha);
    glBlendEquationSeparate((GLenum) s->blendEqRgb, (GLenum) s->blendEqAlpha);
    glClearColor(s->clearColor[0], s->clearColor[1], s->clearColor[2], s->clearColor[3]);
    glColorMask(s->colorMask[0], s->colorMask[1], s->colorMask[2], s->colorMask[3]);
    setEnabled(GL_SCISSOR_TEST, s->scissor);
    setEnabled(GL_BLEND, s->blend);
    setEnabled(GL_DEPTH_TEST, s->depth);
    setEnabled(GL_CULL_FACE, s->cull);
    setEnabled(GL_STENCIL_TEST, s->stencil);
    for (GLuint i = 0; i < 8; i++) {
        if (s->attribEnabled[i]) glEnableVertexAttribArray(i);
        else glDisableVertexAttribArray(i);
    }
}

// SDL device ids are small numbers; mojoAL opens one. Pausing the device leaves the game's own paused sounds alone.
static void pauseAudio(bool pause, bool wasPlaying[8]) {
    for (SDL_AudioDeviceID id = 1; id < 8; id++) {
        if (pause) wasPlaying[id] = SDL_GetAudioDeviceStatus(id) == SDL_AUDIO_PLAYING;
        if (wasPlaying[id]) SDL_PauseAudioDevice(id, pause);
    }
}

bool ps4PauseMenu(void) {
    bool audioWasPlaying[8] = {0};
    pauseAudio(true, audioWasPlaying);
    GlState state;
    saveGlState(&state);
    initShader();

    // The finished frame is still in the back buffer: keep a copy to show, dimmed, behind the menu.
    GLuint frozen = 0;
    if (program) {
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        frozen = makeTexture(GL_LINEAR);
        glCopyTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, 0, 0, W, H, 0);
    }

    enum { RESUME, CONFIRM, PIXELS, GAME_SELECT, ITEMS };
    int selected = RESUME;
    bool leave = false;
    MenuInput input = {UINT32_MAX, 0};
    for (;;) {
        uint32_t released;
        uint32_t pressed = readMenuInput(&input, &released);
        selected = moveSelection(selected, ITEMS, pressed);
        bool toggle = (pressed & (ORBIS_PAD_BUTTON_LEFT | ORBIS_PAD_BUTTON_RIGHT)) || (released & confirmButton());
        if (toggle && selected == CONFIRM) {
            ps4Settings.swapConfirm = !ps4Settings.swapConfirm;
            input.armed = 0; // the button that did it now means the other thing
            saveSettings();
        } else if (toggle && selected == PIXELS) {
            ps4Settings.pixelPerfect = !ps4Settings.pixelPerfect;
            saveSettings();
        } else if (released & confirmButton()) {
            leave = selected == GAME_SELECT;
            break;
        } else if (released & (backButton() | ORBIS_PAD_BUTTON_TOUCH_PAD)) {
            break;
        }

        beginMenuFrame();
        if (frozen) drawQuad(0, 0, W, H, 0.45f, 0.45f, 0.5f, 1.0f, frozen, true);
        else fillRect(0, 0, W, H, (Color) {0.10f, 0.07f, 0.09f});
        const int panelW = 1120, panelH = 700, panelX = (W - panelW) / 2, panelY = (H - panelH) / 2;
        drawQuad(panelX, panelY, panelW, panelH, 0.06f, 0.04f, 0.06f, 0.72f, 0, false);
        drawQuad(panelX, panelY, panelW, 8, BUTTERSCOTCH.r, BUTTERSCOTCH.g, BUTTERSCOTCH.b, 0.9f, 0, false);
        drawText("PAUSED", -1, panelY + 50, 8, BUTTERSCOTCH);

        char confirmLabel[48], pixelsLabel[48];
        snprintf(confirmLabel, sizeof(confirmLabel), "CONFIRM BUTTON: %s", confirmName());
        snprintf(pixelsLabel, sizeof(pixelsLabel), "PIXEL PERFECT: %s", ps4Settings.pixelPerfect ? "ON" : "OFF");
        const char* labels[ITEMS] = {"RESUME", confirmLabel, pixelsLabel, "GAME SELECT"};
        for (int i = 0; i < ITEMS; i++) drawRow(labels[i], panelY + 190 + i * 100, 6, i == selected, panelX + 60, panelW - 120);

        char footer[96];
        snprintf(footer, sizeof(footer), "%s: SELECT   %s OR TOUCHPAD: RESUME", confirmName(), backName());
        drawText(footer, -1, panelY + panelH - 70, 3, GREY);
        ps4Present();
        sceKernelUsleep(16000);
    }

    // Put the game's frame back so the coming swap shows it rather than the menu.
    beginMenuFrame();
    if (frozen) {
        glDisable(GL_BLEND);
        drawQuad(0, 0, W, H, 1, 1, 1, 1, frozen, true);
        glDeleteTextures(1, &frozen);
    }
    restoreGlState(&state);
    pauseAudio(false, audioWasPlaying);
    if (leave) logInfo("PS4: back to game select\n");
    return leave;
}
