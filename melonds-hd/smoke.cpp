// SPDX-License-Identifier: GPL-3.0-or-later
#include <EGL/egl.h>
#include <GLES3/gl32.h>
#include "libretro.h"
#include "save_compat.h"
#include <vector>
#include <cstdio>
#include <cstring>
#include <cstdlib>
extern "C" {
void retro_set_environment(retro_environment_t);
void retro_init();
bool retro_load_game(const retro_game_info *);
void retro_set_input_state(retro_input_state_t);
void retro_set_input_poll(retro_input_poll_t);
void retro_set_video_refresh(retro_video_refresh_t);
void retro_set_audio_sample_batch(retro_audio_sample_batch_t);
void retro_run();
size_t retro_serialize_size();
bool retro_serialize(void *, size_t);
bool retro_unserialize(const void *, size_t);
void retro_unload_game();
void retro_deinit();
void retro_reset();
}
static int frames = 0, audio = 0;
static GLuint fbo;
static retro_hw_render_callback *hw;
static const char *factor = "2";
static bool changed = false, software = false;
static unsigned expected = 2;
static bool environment(unsigned cmd, void *data) {
    switch (cmd) {
    case RETRO_ENVIRONMENT_SET_HW_RENDER:
        if (software)
            return false;
        hw = static_cast<retro_hw_render_callback *>(data);
        hw->get_current_framebuffer = []() -> uintptr_t { return fbo; };
        return true;
    case RETRO_ENVIRONMENT_GET_VARIABLE:
        static_cast<retro_variable *>(data)->value = factor;
        return true;
    case RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE:
        *static_cast<bool *>(data) = changed;
        changed = false;
        return true;
    default:
        return true;
    }
}
static void receive(const void *data, unsigned w, unsigned h, size_t pitch) {
    if (!data || w != 256 * expected || h != 384 * expected) {
        fprintf(stderr, "bad frame %ux%u expected %u\n", w, h, expected);
        exit(5);
    }
    if (!software) {
        if (data != RETRO_HW_FRAME_BUFFER_VALID)
            exit(6);
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        unsigned c[2] = {};
        glReadPixels(w / 2, h / 4, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, c);
        glReadPixels(w / 2, 3 * h / 4, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, c + 1);
        GLenum e = glGetError();
        if (e)
            exit(14);
        if (frames % 4 == 3)
            fprintf(stderr, "%u x %u pixels %08x %08x GL error %x\n", w, h, c[0], c[1], e);
        if (frames % 8 == 7) {
            std::vector<uint32_t> pixels(w * h / 2);
            glReadPixels(0, 0, w, h / 2, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
            unsigned green = 0, edges = 0, prev = w;
            for (unsigned y = 0; y < h / 2; y++) {
                unsigned first = w;
                for (unsigned x = 0; x < w; x++) {
                    if ((pixels[y * w + x] & 0xff00) > 0xb000) {
                        ++green;
                        if (first == w)
                            first = x;
                    }
                }
                if (first != w && first != prev)
                    ++edges;
                prev = first;
            }
            if (edges < 94 * expected || edges > 98 * expected || (c[1] & 0xff0000) < 0xf00000)
                exit(15);
            fprintf(stderr, "green=%u edge steps=%u\n", green, edges);
        }
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
    } else if (data == RETRO_HW_FRAME_BUFFER_VALID || pitch != 1024)
        exit(7);
    ++frames;
}
int main() {
    // Synthetic ACVJ header with seed 0x12345678. Neither a ROM nor a
    // player's save is needed to exercise both BIOS decisions.
    uint8_t save[8192] = {0xdf, 0xc0, 0xad, 0xde, 2, 1};
    save[0x90] = 0x78;
    save[0x91] = 0x56;
    save[0x92] = 0x34;
    save[0x93] = 0x12;
    save[0x80] = 0x5e;
    save[0x81] = 0xb0;
    if (!save_compat::usesPreviousHD(save, sizeof save) ||
        save_compat::usesPreviousHD(save, 512) ||
        save_compat::usesPreviousHD(nullptr, sizeof save))
        return 11;
    save[0x80] = 0xc6;
    save[0x81] = 0xea;
    if (save_compat::usesPreviousHD(save, sizeof save))
        return 12;
    EGLDisplay display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    if (!eglInitialize(display, nullptr, nullptr))
        return 10;
    EGLint attr[] = {EGL_SURFACE_TYPE,
                     EGL_PBUFFER_BIT,
                     EGL_RENDERABLE_TYPE,
                     EGL_OPENGL_ES3_BIT,
                     EGL_RED_SIZE,
                     8,
                     EGL_GREEN_SIZE,
                     8,
                     EGL_BLUE_SIZE,
                     8,
                     EGL_NONE};
    EGLConfig config;
    EGLint count = 0;
    if (!eglChooseConfig(display, attr, &config, 1, &count) || !count)
        return 11;
    EGLint pb[] = {EGL_WIDTH, 16, EGL_HEIGHT, 16, EGL_NONE};
    EGLSurface surf = eglCreatePbufferSurface(display, config, pb);
    EGLint ctxAttr[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
    EGLContext ctx = eglCreateContext(display, config, EGL_NO_CONTEXT, ctxAttr);
    if (!eglMakeCurrent(display, surf, surf, ctx))
        return 12;
    fprintf(stderr, "%s %s\n", glGetString(GL_RENDERER), glGetString(GL_VERSION));
    GLuint tex;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, 1024, 1536);
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
        return 13;
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    retro_set_environment(environment);
    retro_set_input_state([](unsigned, unsigned, unsigned, unsigned) -> int16_t { return 0; });
    retro_set_input_poll([]() {});
    retro_set_video_refresh(receive);
    retro_set_audio_sample_batch([](const int16_t *, size_t count) {
        audio += count;
        return count;
    });
    retro_init();
    // A small, self-contained DS program sets two distinct LCD backdrop colors.
    std::vector<uint8_t> rom(131072);
    memcpy(rom.data(), "SAVEDECKTEST####", 16);
    auto word = [&](int offset, uint32_t value) { memcpy(rom.data() + offset, &value, 4); };
    for (int cpu = 0; cpu < 2; cpu++) {
        unsigned header = 32 + 16 * cpu, entry = cpu ? 0x03800000 : 0x02000000,
                 offset = 0x8000 + cpu * 0x4000;
        word(header, offset);
        word(header + 4, entry);
        word(header + 8, entry);
        unsigned pc = offset;
        auto emit = [&](unsigned op) {
            word(pc, op);
            pc += 4;
        };
        auto store = [&](unsigned address, unsigned value) {
            emit(0xe59f0008);
            emit(0xe59f1008);
            emit(0xe5801000);
            emit(0xea000001);
            emit(address);
            emit(value);
        };
        if (!cpu) {
            store(0x04000304, 0x820f);
            store(0x04000000, 0x10108);
            store(0x04001000, 0x10000);
            store(0x05000000, 0x001f);
            store(0x05000400, 0x7c00);
            // Identity projection, opaque green triangle over a red clear color.
            store(0x04000350, 0x001f001f);
            store(0x04000354, 0x7fff);
            store(0x04000440, 0);
            store(0x04000454, 0);
            store(0x04000440, 1);
            store(0x04000454, 0);
            store(0x04000580, 0xbfff0000);
            store(0x040004a4, 0x001f00c0);
            store(0x04000500, 0);
            store(0x04000480, 0x03e0);
            for (unsigned xy : {0xf400f400u, 0xf4000c00u, 0x0c000000u}) {
                store(0x0400048c, xy);
                store(0x0400048c, 0);
            }
            store(0x04000504, 0);
            store(0x04000540, 0);
        }
        emit(0xeafffffe);
        word(header + 12, pc - offset);
    }
    word(0x80, rom.size());
    word(0x84, 0x4000);
    retro_game_info info{"test.nds", rom.data(), rom.size(), nullptr};
    for (int mode = 0; mode < 2; mode++) {
        software = mode == 1;
        if (!retro_load_game(&info))
            return 1;
        if (!software)
            hw->context_reset();
        for (auto value : {"2", "1", "3", "4"}) {
            factor = value;
            changed = true;
            expected = software ? 1 : value[0] - '0';
            for (int j = 0; j < 8; j++)
                retro_run();
        }
        std::vector<uint8_t> state(retro_serialize_size());
        if (!retro_serialize(state.data(), state.size()))
            return 2;
        uint32_t len;
        memcpy(&len, state.data() + 8, 4);
        fprintf(stderr, "state length %u capacity %zu\n", len, state.size());
        retro_run();
        if (!retro_unserialize(state.data(), state.size()))
            return 3;
        retro_reset();
        retro_run();
        retro_unload_game();
        if (!software)
            hw->context_destroy();
    }
    retro_deinit();
    fprintf(stderr, "frames %d audio %d\n", frames, audio);
    return frames == 68 && audio > 0 ? 0 : 4;
}
