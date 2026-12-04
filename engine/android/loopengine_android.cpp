// Loop Engine on Android: AAudio output, worker threads on the fast CPU cores, and a small JNI surface for the app's LoopEngine plugin.
//   nStart()        opens the sound output and starts the engine
//   nCommand(line)  one JSON command from the page, returns zero or more JSON reply lines
//   nPoll()         the state message (levels, position) and a "hello" after the output was reopened
//   nStop()         closes the output
#include <jni.h>
#include <aaudio/AAudio.h>
#include <android/log.h>
#include <sched.h>
#include <sys/prctl.h>
#include <unistd.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <mutex>
#include <string>
#include <vector>
#include "../Source/Host.h"

#define LOGI(...) __android_log_print (ANDROID_LOG_INFO, "LoopEngine", __VA_ARGS__)
#define LOGW(...) __android_log_print (ANDROID_LOG_WARN, "LoopEngine", __VA_ARGS__)

namespace
{
le::Host gHost;
AAudioStream* gStream = nullptr;
std::mutex gMtx;                      // open / close of the stream
std::atomic<bool> gRestart { false };
std::vector<float> gL, gR;
int gBlock = 1024;
bool gReady = false;

// ---- which cores are the fast ones ----------------------------------------------------------------------------------------
struct Cpus { int n = 0; cpu_set_t big; int bigCount = 0; long maxFreq = 0; bool known = false; } gCpu;

long readFreq (int cpu)
{
    const char* names[] = { "cpuinfo_max_freq", "scaling_max_freq" };
    for (const char* nm : names)
    {
        char path[128]; std::snprintf (path, sizeof path, "/sys/devices/system/cpu/cpu%d/cpufreq/%s", cpu, nm);
        if (FILE* f = std::fopen (path, "r")) { long v = 0; const int ok = std::fscanf (f, "%ld", &v); std::fclose (f); if (ok == 1 && v > 0) return v; }
    }
    return 0;
}
void findCpus()
{
    gCpu.n = (int) std::max (1L, sysconf (_SC_NPROCESSORS_CONF));
    CPU_ZERO (&gCpu.big);
    long f[CPU_SETSIZE] = {}; long mx = 0;
    for (int i = 0; i < gCpu.n && i < CPU_SETSIZE; ++i) { f[i] = readFreq (i); mx = std::max (mx, f[i]); }
    gCpu.maxFreq = mx; gCpu.known = mx > 0;
    if (! gCpu.known) return;
    // "fast" = at least 70 % of the fastest core's top speed; the slow efficiency cores are left to the system
    for (int i = 0; i < gCpu.n && i < CPU_SETSIZE; ++i) if (f[i] * 10 >= mx * 7) { CPU_SET (i, &gCpu.big); ++gCpu.bigCount; }
}

// flush denormals to zero: tiny numbers in filters and reverb tails can make the processor many times slower
void flushDenormals()
{
#if defined(__aarch64__)
    uint64_t fpcr; __asm__ __volatile__ ("mrs %0, fpcr" : "=r" (fpcr)); fpcr |= (1ull << 24); __asm__ __volatile__ ("msr fpcr, %0" : : "r" (fpcr));
#endif
}
void setupRealtimeThread (const char* name)
{
    flushDenormals();
    if (gCpu.known && gCpu.bigCount > 0) sched_setaffinity (0, sizeof (cpu_set_t), &gCpu.big);
    prctl (PR_SET_NAME, name, 0, 0, 0);
}
void workerInit() { setupRealtimeThread ("le-worker"); }

// ---- AAudio -----------------------------------------------------------------------------------------------------------------
aaudio_data_callback_result_t onAudio (AAudioStream*, void*, void* data, int32_t frames)
{
    thread_local bool init = false;
    if (! init) { init = true; setupRealtimeThread ("le-audio"); }
    float* out = static_cast<float*> (data);
    for (int done = 0; done < frames;)
    {
        const int k = std::min (gBlock, (int) frames - done);
        gHost.renderer.process (gL.data(), gR.data(), k);
        for (int i = 0; i < k; ++i)
        {
            out[2 * (done + i)]     = std::max (-1.0f, std::min (1.0f, gL[(size_t) i]));
            out[2 * (done + i) + 1] = std::max (-1.0f, std::min (1.0f, gR[(size_t) i]));
        }
        done += k;
    }
    return AAUDIO_CALLBACK_RESULT_CONTINUE;
}
void onError (AAudioStream*, void*, aaudio_result_t err)
{
    LOGW ("audio stream error %d", (int) err);
    if (err == AAUDIO_ERROR_DISCONNECTED) gRestart.store (true);      // headphones unplugged, route changed: reopen from the polling thread
}

bool openStream (std::string& why)
{
    AAudioStreamBuilder* b = nullptr;
    if (AAudio_createStreamBuilder (&b) != AAUDIO_OK || b == nullptr) { why = "AAudio is not available"; return false; }
    AAudioStreamBuilder_setDirection (b, AAUDIO_DIRECTION_OUTPUT);
    AAudioStreamBuilder_setPerformanceMode (b, AAUDIO_PERFORMANCE_MODE_LOW_LATENCY);
    AAudioStreamBuilder_setSharingMode (b, AAUDIO_SHARING_MODE_SHARED);
    AAudioStreamBuilder_setFormat (b, AAUDIO_FORMAT_PCM_FLOAT);
    AAudioStreamBuilder_setChannelCount (b, 2);
    AAudioStreamBuilder_setDataCallback (b, onAudio, nullptr);
    AAudioStreamBuilder_setErrorCallback (b, onError, nullptr);
    const aaudio_result_t r = AAudioStreamBuilder_openStream (b, &gStream);
    AAudioStreamBuilder_delete (b);
    if (r != AAUDIO_OK || gStream == nullptr) { why = std::string ("could not open the audio output: ") + AAudio_convertResultToText (r); gStream = nullptr; return false; }

    const int sr = AAudioStream_getSampleRate (gStream), burst = std::max (1, (int) AAudioStream_getFramesPerBurst (gStream));
    AAudioStream_setBufferSizeInFrames (gStream, burst * 2);                 // two bursts: low delay, still some room for a late render
    const int buf = (int) AAudioStream_getBufferSizeInFrames (gStream);
    gBlock = std::max (1024, burst * 4);
    gL.assign ((size_t) gBlock, 0.0f); gR.assign ((size_t) gBlock, 0.0f);
    gHost.dev.name = "Android audio (AAudio)"; gHost.dev.sampleRate = sr; gHost.dev.buffer = buf; gHost.dev.latencyMs = 1000.0 * buf / std::max (1, sr);
    gHost.prepare (sr, gBlock);
    if (AAudioStream_requestStart (gStream) != AAUDIO_OK) { why = "could not start the audio output"; AAudioStream_close (gStream); gStream = nullptr; return false; }
    LOGI ("audio %d Hz, burst %d, buffer %d frames, %d threads", sr, burst, buf, gHost.renderer.threads() + 1);
    return true;
}
void closeStream()
{
    if (gStream) { AAudioStream_requestStop (gStream); AAudioStream_close (gStream); gStream = nullptr; }
}

std::string clean (const std::string& s)    // JNI strings are modified UTF-8: keep replies plain ASCII
{
    std::string o = s; for (auto& c : o) if ((unsigned char) c >= 0x80) c = '?'; return o;
}
std::string fromJava (JNIEnv* env, jstring js)
{
    if (js == nullptr) return {};
    const char* c = env->GetStringUTFChars (js, nullptr); if (c == nullptr) return {};
    std::string s (c); env->ReleaseStringUTFChars (js, c); return s;
}
}

extern "C"
{
// Starts the engine. Result: "" when it is running, otherwise the reason it is not.
JNIEXPORT jstring JNICALL Java_com_loopstudio_app_LoopEnginePlugin_nStart (JNIEnv* env, jclass)
{
    std::lock_guard<std::mutex> lk (gMtx);
    std::string why;
    if (gStream == nullptr)
    {
        if (! gReady)
        {
            findCpus();
            // the audio thread plus up to three workers, all on the fast cores
            int total = gCpu.known ? std::min (4, gCpu.bigCount) : std::min (4, std::max (1, gCpu.n / 2));
            total = std::max (1, total);
            le::WorkPool::workerInit = &workerInit;
            gHost.renderer.setThreads (total - 1);
            LOGI ("%d cpus, %d fast (max %ld kHz), %d render threads", gCpu.n, gCpu.bigCount, gCpu.maxFreq, total);
            gReady = true;
        }
        if (! openStream (why)) return env->NewStringUTF (clean (why).c_str());
    }
    return env->NewStringUTF ("");
}

JNIEXPORT jstring JNICALL Java_com_loopstudio_app_LoopEnginePlugin_nCommand (JNIEnv* env, jclass, jstring line)
{
    const std::string reply = gHost.handle (fromJava (env, line));
    return env->NewStringUTF (clean (reply).c_str());
}

JNIEXPORT jstring JNICALL Java_com_loopstudio_app_LoopEnginePlugin_nPoll (JNIEnv* env, jclass)
{
    std::string out;
    static std::chrono::steady_clock::time_point retryAt;
    if (gRestart.load() && std::chrono::steady_clock::now() >= retryAt)
    {
        gRestart.store (false);
        std::lock_guard<std::mutex> lk (gMtx);
        closeStream();
        std::string why;
        if (openStream (why)) out += gHost.handle ("{\"cmd\":\"hello\"}");      // the page re-sends the project after a hello
        else { LOGW ("restart failed: %s", why.c_str()); gRestart.store (true); retryAt = std::chrono::steady_clock::now() + std::chrono::seconds (2); }
    }
    out += gHost.stateLine();
    return env->NewStringUTF (clean (out).c_str());
}

JNIEXPORT void JNICALL Java_com_loopstudio_app_LoopEnginePlugin_nStop (JNIEnv*, jclass)
{
    std::lock_guard<std::mutex> lk (gMtx);
    closeStream();
}
}
