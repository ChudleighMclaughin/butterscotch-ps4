// Counts the renderer's GL calls per frame by wrapping glad's function pointers, to find what makes Piglet's GPU slow.
// Its own file because glad.h and the Piglet GLES2 headers ps4.c uses can't be included together.
#include <glad/glad.h>
#include <stdio.h>

static PFNGLDRAWELEMENTSPROC realDrawElements;
static PFNGLDRAWARRAYSPROC realDrawArrays;
static PFNGLBUFFERDATAPROC realBufferData;
static PFNGLBINDFRAMEBUFFERPROC realBindFramebuffer;
static PFNGLCLEARPROC realClear;
static PFNGLTEXIMAGE2DPROC realTexImage2D;
static PFNGLTEXSUBIMAGE2DPROC realTexSubImage2D;
static PFNGLREADPIXELSPROC realReadPixels;
static PFNGLUSEPROGRAMPROC realUseProgram;

static unsigned long draws, vertices, uploadBytes, framebufferBinds, clears, textureUploads, readPixels, programs;

static void APIENTRY countDrawElements(GLenum mode, GLsizei count, GLenum type, const void* indices) {
    draws++, vertices += (unsigned long) count;
    realDrawElements(mode, count, type, indices);
}
static void APIENTRY countDrawArrays(GLenum mode, GLint first, GLsizei count) {
    draws++, vertices += (unsigned long) count;
    realDrawArrays(mode, first, count);
}
static void APIENTRY countBufferData(GLenum target, GLsizeiptr size, const void* data, GLenum usage) {
    uploadBytes += (unsigned long) size;
    realBufferData(target, size, data, usage);
}
static void APIENTRY countBindFramebuffer(GLenum target, GLuint framebuffer) {
    framebufferBinds++;
    realBindFramebuffer(target, framebuffer);
}
static void APIENTRY countClear(GLbitfield mask) {
    clears++;
    realClear(mask);
}
static void APIENTRY countTexImage2D(GLenum target, GLint level, GLint internalformat, GLsizei width, GLsizei height,
                                     GLint border, GLenum format, GLenum type, const void* pixels) {
    textureUploads++;
    realTexImage2D(target, level, internalformat, width, height, border, format, type, pixels);
}
static void APIENTRY countTexSubImage2D(GLenum target, GLint level, GLint x, GLint y, GLsizei width, GLsizei height,
                                        GLenum format, GLenum type, const void* pixels) {
    textureUploads++;
    realTexSubImage2D(target, level, x, y, width, height, format, type, pixels);
}
static void APIENTRY countReadPixels(GLint x, GLint y, GLsizei width, GLsizei height, GLenum format, GLenum type,
                                     void* pixels) {
    readPixels++;
    realReadPixels(x, y, width, height, format, type, pixels);
}
static void APIENTRY countUseProgram(GLuint program) {
    programs++;
    realUseProgram(program);
}

// Called every frame: glad is (re)loaded after the first frames, and again if the GL context is ever recreated.
void ps4GlStatsInstall(void) {
    if (!glad_glDrawElements) return;
    if (glad_glDrawElements != countDrawElements) realDrawElements = glad_glDrawElements, glad_glDrawElements = countDrawElements;
    if (glad_glDrawArrays != countDrawArrays) realDrawArrays = glad_glDrawArrays, glad_glDrawArrays = countDrawArrays;
    if (glad_glBufferData != countBufferData) realBufferData = glad_glBufferData, glad_glBufferData = countBufferData;
    if (glad_glBindFramebuffer != countBindFramebuffer)
        realBindFramebuffer = glad_glBindFramebuffer, glad_glBindFramebuffer = countBindFramebuffer;
    if (glad_glClear != countClear) realClear = glad_glClear, glad_glClear = countClear;
    if (glad_glTexImage2D != countTexImage2D) realTexImage2D = glad_glTexImage2D, glad_glTexImage2D = countTexImage2D;
    if (glad_glTexSubImage2D != countTexSubImage2D)
        realTexSubImage2D = glad_glTexSubImage2D, glad_glTexSubImage2D = countTexSubImage2D;
    if (glad_glReadPixels != countReadPixels) realReadPixels = glad_glReadPixels, glad_glReadPixels = countReadPixels;
    if (glad_glUseProgram != countUseProgram) realUseProgram = glad_glUseProgram, glad_glUseProgram = countUseProgram;
}

// Per-frame averages since the last call, then resets.
void ps4GlStatsFormat(char* out, size_t size, int frames) {
    if (frames < 1) frames = 1;
    snprintf(out, size,
             "per frame: %lu draws, %lu vertices, %lu KB uploaded, %lu framebuffer binds, %lu clears, %lu texture "
             "uploads, %lu readPixels, %lu program switches",
             draws / frames, vertices / frames, uploadBytes / 1024 / frames, framebufferBinds / frames, clears / frames,
             textureUploads / frames, readPixels / frames, programs / frames);
    draws = vertices = uploadBytes = framebufferBinds = clears = textureUploads = readPixels = programs = 0;
}
