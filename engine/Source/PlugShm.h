// The channel between the engine and a plug-in host process (Bitwig-style plug-in isolation). JUCE-free, so it can be tested without a plug-in.
// The engine and the host map the same file. A block of audio goes over like this:
//   engine: copies the input into `in`, sets nFrames and the MIDI events, then req++ and wakes the host (Signal::post)
//   host:   wakes up, runs the plug-in, writes `out`, then ack = req
//   engine: waits (spins) until ack == req, but not longer than a fraction of the buffer. A host that is late or dead only costs that one block.
#pragma once
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <string>
#include <thread>
#if defined (_WIN32)
 #ifndef WIN32_LEAN_AND_MEAN
  #define WIN32_LEAN_AND_MEAN
 #endif
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #include <windows.h>
 #include <intrin.h>
#else
 #include <fcntl.h>
 #include <semaphore.h>
 #include <errno.h>
#endif

namespace le
{
constexpr int kShmBlock = 4096;       // frames per block in the shared buffers; longer blocks go over in pieces
constexpr int kShmMidi = 512;         // MIDI events per block
constexpr uint32_t kShmMagic = 0x5A4C5350u, kShmVersion = 3;

struct ShmMidi { int32_t offset; uint8_t d[4]; int32_t len; };

enum ShmCmd : int32_t { CmdNone = 0, CmdOpenEditor = 1, CmdCloseEditor = 2, CmdSendState = 3 };

struct Shm
{
    uint32_t magic, version;
    std::atomic<uint32_t> req, ack;            // the block counter of the engine and the answer of the host
    std::atomic<uint32_t> engineBeat, hostBeat;   // both sides count up now and then: the other side sees that it is alive
    std::atomic<int32_t> cmd;                  // a command for the host's message thread (ShmCmd)
    std::atomic<int32_t> quit;                 // 1: the host leaves
    std::atomic<int32_t> hostReady;            // 1: the plug-in is loaded and the host listens
    std::atomic<int32_t> latency;              // of the plug-in, in samples
    int32_t nFrames, nMidi, isInst, pad;
    double sampleRate;
    ShmMidi midi[kShmMidi];
    float in[2][kShmBlock];
    float out[2][kShmBlock];
};

inline void cpuPause()
{
#if defined (_MSC_VER) && (defined (_M_X64) || defined (_M_IX86))
    _mm_pause();
#elif defined (__x86_64__) || defined (__i386__)
    __builtin_ia32_pause();
#elif defined (__aarch64__)
    asm volatile ("yield");
#endif
}

// a wake-up that works between two processes: a named event (Windows) or a named semaphore (macOS and Linux)
class Signal
{
public:
    Signal() = default;
    Signal (const Signal&) = delete; Signal& operator= (const Signal&) = delete;
    ~Signal() { close(); }
    static std::string nameFor (const std::string& tag) { return "zls" + tag; }   // short, macOS limits a semaphore name to 31 characters
    bool create (const std::string& tag)
    {
        close(); name = nameFor (tag); owner = true;
#if defined (_WIN32)
        h = CreateEventA (nullptr, FALSE, FALSE, name.c_str()); return h != nullptr;
#else
        posixName = "/" + name; sem_unlink (posixName.c_str());
        s = sem_open (posixName.c_str(), O_CREAT | O_EXCL, 0600, 0); return s != SEM_FAILED;
#endif
    }
    bool open (const std::string& tag)
    {
        close(); name = nameFor (tag); owner = false;
#if defined (_WIN32)
        h = OpenEventA (EVENT_ALL_ACCESS, FALSE, name.c_str()); return h != nullptr;
#else
        posixName = "/" + name; s = sem_open (posixName.c_str(), 0); return s != SEM_FAILED;
#endif
    }
    void post()
    {
#if defined (_WIN32)
        if (h != nullptr) SetEvent (h);
#else
        if (s != SEM_FAILED && s != nullptr) sem_post (s);
#endif
    }
    // blocks until posted; false after a timeout (a negative time waits for good, except on macOS, where it polls)
    bool wait (int timeoutMs)
    {
#if defined (_WIN32)
        return h != nullptr && WaitForSingleObject (h, timeoutMs < 0 ? INFINITE : (DWORD) timeoutMs) == WAIT_OBJECT_0;
#elif defined (__APPLE__)
        if (s == SEM_FAILED || s == nullptr) return false;
        if (timeoutMs < 0) { for (;;) { if (sem_wait (s) == 0) return true; if (errno != EINTR) return false; } }
        const auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds (timeoutMs);
        for (;;)
        {
            if (sem_trywait (s) == 0) return true;
            if (std::chrono::steady_clock::now() >= end) return false;
            std::this_thread::sleep_for (std::chrono::microseconds (200));
        }
#else
        if (s == SEM_FAILED || s == nullptr) return false;
        if (timeoutMs < 0) { for (;;) { if (sem_wait (s) == 0) return true; if (errno != EINTR) return false; } }
        timespec ts; clock_gettime (CLOCK_REALTIME, &ts);
        ts.tv_sec += timeoutMs / 1000; ts.tv_nsec += (long) (timeoutMs % 1000) * 1000000L; if (ts.tv_nsec >= 1000000000L) { ts.tv_sec++; ts.tv_nsec -= 1000000000L; }
        for (;;) { if (sem_timedwait (s, &ts) == 0) return true; if (errno != EINTR) return false; }
#endif
    }
    void close()
    {
#if defined (_WIN32)
        if (h != nullptr) { CloseHandle (h); h = nullptr; }
#else
        if (s != SEM_FAILED && s != nullptr) { sem_close (s); s = SEM_FAILED; if (owner) sem_unlink (posixName.c_str()); }
#endif
    }
private:
    std::string name; bool owner = false;
#if defined (_WIN32)
    HANDLE h = nullptr;
#else
    sem_t* s = SEM_FAILED; std::string posixName;
#endif
};

// the engine's side of one block. Everything here is for the audio thread: no allocation, no lock.
struct ShmEngineSide
{
    Shm* m = nullptr; Signal* sig = nullptr; double timeoutMs = 4.0;
    uint32_t missed = 0;       // blocks that went without the plug-in (the host was busy or late)

    // in: L/R (in place); returns true when the host answered in time and the output is in `out`
    bool exchange (const float* inL, const float* inR, int n, const ShmMidi* ev, int nev)
    {
        if (m == nullptr) return false;
        if (m->req.load (std::memory_order_acquire) != m->ack.load (std::memory_order_acquire)) { ++missed; return false; }   // the host is still on the last block
        std::memcpy (m->in[0], inL, sizeof (float) * (size_t) n);
        std::memcpy (m->in[1], inR, sizeof (float) * (size_t) n);
        m->nFrames = n; m->nMidi = nev > kShmMidi ? kShmMidi : nev;
        if (m->nMidi > 0) std::memcpy (m->midi, ev, sizeof (ShmMidi) * (size_t) m->nMidi);
        const uint32_t r = m->req.load (std::memory_order_relaxed) + 1;
        m->req.store (r, std::memory_order_release);
        sig->post();
        const auto t0 = std::chrono::steady_clock::now();
        for (int spin = 0;; ++spin)
        {
            if (m->ack.load (std::memory_order_acquire) == r) return true;
            if (spin < 4000) cpuPause();
            else
            {
                std::this_thread::yield();
                if (std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t0).count() > timeoutMs) { ++missed; return false; }
            }
        }
    }
};

// the host's side of one block: call after the wake-up; true when there was a new block
template <class Process>
inline bool shmHostStep (Shm* m, uint32_t& done, Process&& process)
{
    const uint32_t r = m->req.load (std::memory_order_acquire);
    if (r == done) return false;
    process (m->nFrames > kShmBlock ? kShmBlock : (m->nFrames < 0 ? 0 : m->nFrames));
    done = r; m->ack.store (r, std::memory_order_release);
    return true;
}
}
