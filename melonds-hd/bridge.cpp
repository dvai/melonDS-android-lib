// SPDX-License-Identifier: GPL-3.0-or-later
#include "libretro.h"
#include "NDS.h"
#include "legacy_bios.h"
#include "save_compat.h"
#include "GPU3D_OpenGL.h"
#include <GLES3/gl32.h>
#include <android/log.h>
#include <sys/mman.h>
#include <algorithm>
#include <ctime>
#include <cstring>

namespace {
using namespace melonDS;
retro_environment_t env;
retro_input_poll_t pollInput;
retro_input_state_t input;
retro_video_refresh_t video;
retro_audio_sample_batch_t audio;
retro_audio_sample_t sample;
retro_hw_render_callback hw{};
std::unique_ptr<NDS> ds;
GLuint readFbo;
unsigned scale = 1;
// Upstream serializes all 16 MiB of RAM even in DS mode, plus VRAM,
// device registers and the entire game-specific battery memory.
size_t stateBytes = 0;
bool checkSaveBios = false;
bool dawnOfSorrow = false;
constexpr const char *option = "melonds_opengl_resolution";

bool canMapJitCode() {
    void *mem = mmap(nullptr, 4096, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (mem == MAP_FAILED)
        return false;
    munmap(mem, 4096);
    return true;
}

unsigned requestedScale() {
    retro_variable var{option, nullptr};
    if (env(RETRO_ENVIRONMENT_GET_VARIABLE, &var) && var.value && var.value[0] >= '1' &&
        var.value[0] <= '4' && !var.value[1])
        return var.value[0] - '0';
    return 2;
}
void geometry() {
    retro_game_geometry g{256 * scale, 384 * scale, 1024, 1536, 2.f / 3};
    env(RETRO_ENVIRONMENT_SET_GEOMETRY, &g);
}
void destroyContext() {
    if (readFbo) {
        if (ds)
            ds->GPU.SetRenderer3D(nullptr);
        glDeleteFramebuffers(1, &readFbo);
        readFbo = 0;
    }
    scale = 1;
}
void resetContext() {
    if (!ds)
        return;
    GLint major = 0, minor = 0;
    glGetIntegerv(GL_MAJOR_VERSION, &major);
    glGetIntegerv(GL_MINOR_VERSION, &minor);
    if ((major > 3 || (major == 3 && minor >= 2)) && hw.get_current_framebuffer &&
        hw.get_current_framebuffer()) {
        auto renderer = GLRenderer::New();
        if (renderer) {
            glGenFramebuffers(1, &readFbo);
            if (readFbo) {
                scale = requestedScale();
                renderer->SetRenderSettings(true, scale);
                ds->GPU.SetRenderer3D(std::move(renderer));
                __android_log_print(ANDROID_LOG_INFO, "SaveDeckDS", "GLES %d.%d: active at %ux", major, minor, scale);
            }
        }
    }
    if (!readFbo)
        __android_log_print(ANDROID_LOG_WARN, "SaveDeckDS", "GLES %d.%d: using software", major, minor);
    geometry();
}
void present() {
    auto &gpu = ds->GPU;
    if (!readFbo) {
        static uint32_t pixels[2][256 * 192];
        for (int i = 0; i < 2; ++i)
            memcpy(pixels[i], gpu.Framebuffer[gpu.FrontBuffer][i].get(), sizeof pixels[i]);
        video(pixels, 256, 384, 256 * 4);
        return;
    }
    glActiveTexture(GL_TEXTURE0);
    gpu.GetRenderer3D().BindOutputTexture(gpu.FrontBuffer);
    GLint tex = 0;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &tex);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, readFbo);
    glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, hw.get_current_framebuffer());
    if (!tex || glCheckFramebufferStatus(GL_READ_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE ||
        glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glBindVertexArray(0);
        destroyContext();
        geometry();
        video(nullptr, 256, 384, 0);
        return;
    }
    glDisable(GL_SCISSOR_TEST);
    // WatermelonDS puts two native padding lines between LCDs. Copy both
    // halves in GPU memory, with DS row zero at texture coordinate zero.
    const int w = 256 * scale, h = 192 * scale, gap = 2 * scale;
    glBlitFramebuffer(0, 0, w, h, 0, 0, w, h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    glBlitFramebuffer(0, h + gap, w, 2 * h + gap, 0, h, w, 2 * h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glBindVertexArray(0);
    glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
    glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
    video(RETRO_HW_FRAME_BUFFER_VALID, w, h * 2, 0);
}
void boot() {
    ds->Reset();
    time_t now = time(nullptr);
    tm t{};
    localtime_r(&now, &t);
    ds->RTC.SetDateTime(t.tm_year + 1900, t.tm_mon + 1, t.tm_mday, t.tm_hour, t.tm_min, t.tm_sec);
    ds->SetupDirectBoot("game.nds");
    ds->Start();
    checkSaveBios = dawnOfSorrow;
}

// libretro restores SRAM after retro_load_game. Select the ARM9 image before
// execution, including after a state load (BIOS bytes aren't serialized).
void selectSaveBios() {
    checkSaveBios = false;
    auto image = save_compat::usesPreviousHD(ds->GetNDSSave(), ds->GetNDSSaveLength())
            ? bios_arm9_bin : legacy_bios::arm9;
    const auto &logo = ds->GetNDSCart()->GetHeader().NintendoLogo;
    std::memcpy(image.data() + 0x20, logo, sizeof(logo)); // preserve SetupDirectBoot
    ds->SetARM9BIOS(image);
}
void controls() {
    pollInput();
    constexpr unsigned keys[] = {
        RETRO_DEVICE_ID_JOYPAD_A,     RETRO_DEVICE_ID_JOYPAD_B,     RETRO_DEVICE_ID_JOYPAD_SELECT,
        RETRO_DEVICE_ID_JOYPAD_START, RETRO_DEVICE_ID_JOYPAD_RIGHT, RETRO_DEVICE_ID_JOYPAD_LEFT,
        RETRO_DEVICE_ID_JOYPAD_UP,    RETRO_DEVICE_ID_JOYPAD_DOWN,  RETRO_DEVICE_ID_JOYPAD_R,
        RETRO_DEVICE_ID_JOYPAD_L,     RETRO_DEVICE_ID_JOYPAD_X,     RETRO_DEVICE_ID_JOYPAD_Y};
    unsigned mask = 0xfff;
    for (unsigned i = 0; i < 12; ++i)
        if (input(0, RETRO_DEVICE_JOYPAD, 0, keys[i]))
            mask &= ~(1u << i);
    ds->SetKeyMask(mask);
    auto pointer = [](unsigned id) { return int(input(0, RETRO_DEVICE_POINTER, 0, id)); };
    int y = pointer(RETRO_DEVICE_ID_POINTER_Y);
    if (pointer(RETRO_DEVICE_ID_POINTER_PRESSED) && y >= 0)
        ds->TouchScreen((pointer(RETRO_DEVICE_ID_POINTER_X) + 32768) / 256, y * 192 / 32768);
    else
        ds->ReleaseScreen();
}
} // namespace
extern "C" {
void retro_set_environment(retro_environment_t cb) {
    env = cb;
    static retro_core_option_definition options[] = {
        {option,
         "Internal Resolution",
         "3D resolution on OpenGL ES 3.2",
         {{"1", "1x"}, {"2", "2x"}, {"3", "3x"}, {"4", "4x"}},
         "2"},
        {}};
    env(RETRO_ENVIRONMENT_SET_CORE_OPTIONS, options);
}
void retro_set_video_refresh(retro_video_refresh_t cb) { video = cb; }
void retro_set_input_poll(retro_input_poll_t cb) { pollInput = cb; }
void retro_set_input_state(retro_input_state_t cb) { input = cb; }
void retro_set_audio_sample_batch(retro_audio_sample_batch_t cb) { audio = cb; }
void retro_set_audio_sample(retro_audio_sample_t cb) { sample = cb; }
void retro_set_controller_port_device(unsigned, unsigned) {}
void retro_init() {}
unsigned retro_api_version() { return RETRO_API_VERSION; }
void retro_get_system_info(retro_system_info *info) {
    *info = {"melonDS HD", "1.1-5462f4e-r2", "nds", false, false};
}
void retro_get_system_av_info(retro_system_av_info *info) {
    *info = {{256 * scale, 384 * scale, 1024, 1536, 2.f / 3}, {59.826098, 48000}};
}
bool retro_load_game(const retro_game_info *game) {
    if (!game || !game->data || game->size < 512 || game->size > 536870912 || ds)
        return false;
    retro_pixel_format fmt = RETRO_PIXEL_FORMAT_XRGB8888;
    if (!env(RETRO_ENVIRONMENT_SET_PIXEL_FORMAT, &fmt))
        return false;
    auto cart = NDSCart::ParseROM(static_cast<const u8 *>(game->data), game->size);
    if (!cart)
        return false;
    dawnOfSorrow = std::memcmp(cart->GetHeader().GameCode, "ACVJ", 4) == 0;
    NDSArgs args;
    if (!canMapJitCode()) {
        __android_log_print(ANDROID_LOG_WARN, "SaveDeckDS", "RWX mmap unavailable; disabling JIT");
        args.JIT = std::nullopt;
    } else if (args.JIT) {
        args.JIT->FastMemory = false;
    }
    ds = std::make_unique<NDS>(std::move(args));
    ds->SetNDSCart(std::move(cart));
    boot();
    stateBytes = 20 * 1024 * 1024 + ds->GetNDSSaveLength();
    hw = {};
    hw.context_type = RETRO_HW_CONTEXT_OPENGLES_VERSION;
    hw.version_major = 3;
    hw.version_minor = 2;
    hw.context_reset = resetContext;
    hw.context_destroy = destroyContext;
    env(RETRO_ENVIRONMENT_SET_HW_RENDER, &hw);
    return true;
}
void retro_reset() {
    if (ds)
        boot();
}
void retro_unload_game() {
    destroyContext();
    ds.reset();
}
void retro_deinit() { retro_unload_game(); }
void retro_run() {
    if (!ds)
        return;
    if (checkSaveBios)
        selectSaveBios();
    bool updated = false;
    if (readFbo && env(RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE, &updated) && updated) {
        scale = requestedScale();
        static_cast<GLRenderer &>(ds->GPU.GetRenderer3D()).SetRenderSettings(true, scale);
        geometry();
    }
    controls();
    ds->RunFrame();
    present();
    int16_t pcm[4096];
    int frames = ds->SPU.ReadOutput(pcm, 2048);
    if (frames > 0 && audio)
        audio(pcm, frames);
    else if (sample)
        for (int i = 0; i < frames; i++)
            sample(pcm[2 * i], pcm[2 * i + 1]);
}
size_t retro_serialize_size() { return ds ? stateBytes : 0; }
bool retro_serialize(void *data, size_t size) {
    if (!ds || !data || size < stateBytes)
        return false;
    Savestate state(data, stateBytes, true);
    if (!ds->DoSavestate(&state) || state.Error || state.Length() > stateBytes)
        return false;
    memset(static_cast<char *>(data) + state.Length(), 0, stateBytes - state.Length());
    return true;
}
bool retro_unserialize(const void *data, size_t size) {
    if (!ds || !data || size != stateBytes)
        return false;
    uint32_t len;
    memcpy(&len, static_cast<const char *>(data) + 8, 4);
    if (len < 16 || len > size)
        return false;
    Savestate state(const_cast<void *>(data), len, false);
    if (state.Error || !ds->DoSavestate(&state) || state.Error)
        return false;
    checkSaveBios = dawnOfSorrow;
    return true;
}
void *retro_get_memory_data(unsigned id) {
    return ds && id == RETRO_MEMORY_SAVE_RAM ? ds->GetNDSSave() : nullptr;
}
size_t retro_get_memory_size(unsigned id) {
    return ds && id == RETRO_MEMORY_SAVE_RAM ? ds->GetNDSSaveLength() : 0;
}
bool retro_load_game_special(unsigned, const retro_game_info *, size_t) { return false; }
unsigned retro_get_region() { return RETRO_REGION_NTSC; }
void retro_cheat_reset() {}
void retro_cheat_set(unsigned, bool, const char *) {}
}
