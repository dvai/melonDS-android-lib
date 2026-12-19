// SPDX-License-Identifier: GPL-3.0-or-later
#include "Platform.h"
#include "net/MPInterface.h"
#include <android/log.h>
#include <dlfcn.h>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <chrono>
#include <cstdarg>

namespace melonDS::Platform {
using namespace std::chrono;
void Log(LogLevel level, const char *fmt, ...) {
    if (level < Warn)
        return;
    va_list args;
    va_start(args, fmt);
    __android_log_vprint(ANDROID_LOG_WARN, "SaveDeckDS", fmt, args);
    va_end(args);
}

struct Thread : std::thread {
    using std::thread::thread;
};
Thread *Thread_Create(std::function<void()> fn) { return new Thread(std::move(fn)); }
void Thread_Wait(Thread *t) {
    if (t && t->joinable())
        t->join();
}
void Thread_Free(Thread *t) {
    Thread_Wait(t);
    delete t;
}

struct Mutex : std::mutex {};
Mutex *Mutex_Create() { return new Mutex; }
void Mutex_Free(Mutex *m) { delete m; }
void Mutex_Lock(Mutex *m) { m->lock(); }
void Mutex_Unlock(Mutex *m) { m->unlock(); }
bool Mutex_TryLock(Mutex *m) { return m->try_lock(); }

struct Semaphore {
    std::mutex lock;
    std::condition_variable ready;
    unsigned count = 0;
};
Semaphore *Semaphore_Create() { return new Semaphore; }
void Semaphore_Free(Semaphore *s) { delete s; }
void Semaphore_Reset(Semaphore *s) {
    std::lock_guard guard(s->lock);
    s->count = 0;
}
void Semaphore_Post(Semaphore *s, int count) {
    std::lock_guard guard(s->lock);
    s->count += count;
    s->ready.notify_all();
}
void Semaphore_Wait(Semaphore *s) {
    std::unique_lock guard(s->lock);
    s->ready.wait(guard, [&] { return s->count > 0; });
    --s->count;
}
bool Semaphore_TryWait(Semaphore *s, int timeout) {
    std::unique_lock guard(s->lock);
    if (!s->ready.wait_for(guard, milliseconds(timeout), [&] { return s->count > 0; }))
        return false;
    --s->count;
    return true;
}
void Sleep(u64 us) { std::this_thread::sleep_for(microseconds(us)); }
u64 GetUSCount() { return duration_cast<microseconds>(steady_clock::now().time_since_epoch()).count(); }
u64 GetMSCount() { return GetUSCount() / 1000; }

// ROM and SRAM live in frontend-managed memory. No host file access, DSi,
// networking, microphone or slot-2 peripherals in this DS-only frontend.
void SignalStop(StopReason reason, void *userdata) {}
std::string GetLocalFilePath(const std::string &filename) { return {}; }
FileHandle *OpenFile(const std::string &path, FileMode mode) { return {}; }
FileHandle *OpenLocalFile(const std::string &path, FileMode mode) { return {}; }
bool FileExists(const std::string &name) { return {}; }
bool LocalFileExists(const std::string &name) { return {}; }
bool CheckFileWritable(const std::string &filepath) { return {}; }
bool CheckLocalFileWritable(const std::string &filepath) { return {}; }
bool CloseFile(FileHandle *file) { return {}; }
bool IsEndOfFile(FileHandle *file) { return {}; }
bool FileReadLine(char *str, int count, FileHandle *file) { return {}; }
u64 FilePosition(FileHandle *file) { return {}; }
bool FileSeek(FileHandle *file, s64 offset, FileSeekOrigin origin) { return {}; }
void FileRewind(FileHandle *file) {}
u64 FileRead(void *data, u64 size, u64 count, FileHandle *file) { return {}; }
bool FileFlush(FileHandle *file) { return {}; }
u64 FileWrite(const void *data, u64 size, u64 count, FileHandle *file) { return {}; }
u64 FileWriteFormatted(FileHandle *file, const char *fmt, ...) { return {}; }
u64 FileLength(FileHandle *file) { return {}; }
void WriteNDSSave(const u8 *savedata, u32 savelen, u32 writeoffset, u32 writelen, void *userdata) {}
void WriteGBASave(const u8 *savedata, u32 savelen, u32 writeoffset, u32 writelen, void *userdata) {}
void WriteFirmware(const Firmware &firmware, u32 writeoffset, u32 writelen, void *userdata) {}
void WriteDateTime(int year, int month, int day, int hour, int minute, int second, void *userdata) {}
void MP_Begin(void *userdata) {}
void MP_End(void *userdata) {}
int MP_SendPacket(u8 *data, int len, u64 timestamp, void *userdata) { return {}; }
int MP_RecvPacket(u8 *data, u64 *timestamp, void *userdata) { return {}; }
int MP_SendCmd(u8 *data, int len, u64 timestamp, void *userdata) { return {}; }
int MP_SendReply(u8 *data, int len, u64 timestamp, u16 aid, void *userdata) { return {}; }
int MP_SendAck(u8 *data, int len, u64 timestamp, void *userdata) { return {}; }
int MP_SendProgress(u64 timestamp, void *userdata) { return {}; }
bool MP_ConservativeAck(void *userdata) { return {}; }
int MP_RecvHostPacket(u8 *data, u64 *timestamp, void *userdata) { return {}; }
u16 MP_RecvReplies(u8 *data, u64 timestamp, u16 aidmask, void *userdata) { return {}; }
WMServiceInfo MP_WMInfo(void *userdata) { return {}; }
void MP_WMAbort(void *userdata) {}
u16 MP_WMSend(u16 peers, const u8 *data, u16 length, void *userdata) { return {}; }
int MP_WMReceive(WMServicePacket &packet, void *userdata) { return {}; }
void MP_WMReset(void *userdata) {}
int Net_SendPacket(u8 *data, int len, void *userdata) { return {}; }
int Net_RecvPacket(u8 *data, void *userdata) { return {}; }
void Camera_Start(int num, void *userdata) {}
void Camera_Stop(int num, void *userdata) {}
void Camera_CaptureFrame(int num, u32 *frame, int width, int height, bool yuv, void *userdata) {}
void Mic_Start(void *userdata) {}
void Mic_Stop(void *userdata) {}
int Mic_ReadInput(s16 *data, int maxlength, void *userdata) { return {}; }
AACDecoder *AAC_Init() { return {}; }
void AAC_DeInit(AACDecoder *dec) {}
bool AAC_Configure(AACDecoder *dec, int frequency, int channels) { return {}; }
bool AAC_DecodeFrame(AACDecoder *dec, const void *input, int inputlen, void *output, int outputlen) {
    return {};
}
bool Addon_KeyDown(KeyType type, void *userdata) { return {}; }
void Addon_RumbleStart(u32 len, void *userdata) {}
void Addon_RumbleStop(void *userdata) {}
float Addon_MotionQuery(MotionQueryType type, void *userdata) { return {}; }
DynamicLibrary *DynamicLibrary_Load(const char *lib) {
    return reinterpret_cast<DynamicLibrary *>(dlopen(lib, RTLD_NOW | RTLD_LOCAL));
}
void DynamicLibrary_Unload(DynamicLibrary *lib) {
    if (lib)
        dlclose(reinterpret_cast<void *>(lib));
}
void *DynamicLibrary_LoadFunction(DynamicLibrary *lib, const char *name) {
    return lib ? dlsym(reinterpret_cast<void *>(lib), name) : nullptr;
}
} // namespace melonDS::Platform

// The standalone frontend supplies these layer overrides for its debugger.
namespace MelonDSAndroid {
bool areRendererDebugToolsEnabled() { return false; }
bool areRendererDebugBgObjLogsEnabled() { return false; }
int getRenderer2DDebugForcedMode(unsigned) { return -1; }
bool isRenderer2DDebugBgLayerEnabled(unsigned, unsigned) { return true; }
bool isRenderer2DDebugBgPriorityEnabled(unsigned, unsigned) { return true; }
bool isRenderer2DDebugBackgroundKindEnabled(unsigned) { return true; }
bool areRenderer2DDebugObjectsEnabled(unsigned) { return true; }
bool isRenderer2DDebugObjectPriorityEnabled(unsigned, unsigned) { return true; }
bool isRenderer2DDebugObjectOrderEnabled(unsigned, unsigned) { return true; }
bool isRenderer2DDebugObjectFeatureEnabled(unsigned) { return true; }
bool areRenderer2DDebugControlsActive() { return false; }
bool isVulkanGpu2DPerfLoggingEnabled() { return false; }
} // namespace MelonDSAndroid
