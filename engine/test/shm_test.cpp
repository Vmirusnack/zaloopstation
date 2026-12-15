// The channel between the engine and a plug-in host process, tested with a "host" thread (no plug-in, no second process needed).
#include <cmath>
#include <cstdio>
#include <vector>
#include "../Source/PlugShm.h"
static int fails = 0;
#define CHECK(c, m) do { if (!(c)) { std::printf ("FAIL: %s\n", m); ++fails; } else std::printf ("ok   %s\n", m); } while (0)

int main()
{
    auto* m = new le::Shm(); std::memset ((void*) m, 0, sizeof (le::Shm)); m->magic = le::kShmMagic; m->version = le::kShmVersion;
    le::Signal eng, host;
    const std::string tag = "t" + std::to_string ((long long) std::chrono::steady_clock::now().time_since_epoch().count() % 1000000007LL);
    CHECK (eng.create (tag), "the engine makes the wake-up signal");
    CHECK (host.open (tag), "the host opens it by name");

    std::atomic<bool> stop { false }; std::atomic<int> delayUs { 0 }; std::atomic<int> blocks { 0 }; std::atomic<int> midiSeen { 0 };
    std::thread hostThread ([&]
    {
        uint32_t done = 0;
        while (! stop.load())
        {
            if (! host.wait (50)) continue;
            le::shmHostStep (m, done, [&] (int n)
            {
                if (delayUs.load() > 0) std::this_thread::sleep_for (std::chrono::microseconds (delayUs.load()));
                midiSeen += m->nMidi;
                for (int i = 0; i < n; ++i) { m->out[0][i] = m->in[0][i] * 0.5f; m->out[1][i] = m->in[1][i] * 0.25f + (m->nMidi ? 0.1f : 0.0f); }
                ++blocks;
            });
        }
    });

    le::ShmEngineSide es; es.m = m; es.sig = &eng; es.timeoutMs = 20.0;
    std::vector<float> L (512), R (512);
    for (int i = 0; i < 512; ++i) { L[(size_t) i] = std::sin ((float) i * 0.1f); R[(size_t) i] = 1.0f; }

    bool allOk = true; double maxErr = 0;
    for (int k = 0; k < 300; ++k)
    {
        if (! es.exchange (L.data(), R.data(), 512, nullptr, 0)) { allOk = false; continue; }
        for (int i = 0; i < 512; ++i) maxErr = std::max (maxErr, (double) std::fabs (m->out[0][i] - L[(size_t) i] * 0.5f) + std::fabs (m->out[1][i] - 0.25f));
    }
    CHECK (allOk, "300 blocks all come back in time");
    CHECK (maxErr < 1e-6, "the audio that comes back is what the host wrote");
    CHECK (blocks.load() == 300, "the host ran exactly one pass per block");

    le::ShmMidi ev[2] {}; ev[0].len = 3; ev[0].d[0] = 0x90; ev[0].d[1] = 60; ev[0].d[2] = 100; ev[1].len = 3; ev[1].d[0] = 0x80; ev[1].d[1] = 60;
    CHECK (es.exchange (L.data(), R.data(), 512, ev, 2) && midiSeen.load() == 2 && m->out[1][0] > 0.34f, "MIDI events go over with the block");

    delayUs = 60000;   // a host that takes 60 ms: the engine must not wait for it
    const auto t0 = std::chrono::steady_clock::now();
    const bool late = es.exchange (L.data(), R.data(), 512, nullptr, 0);
    const double waited = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t0).count();
    std::printf ("      a late host: gave up after %.1f ms\n", waited);
    CHECK (! late && waited < 40.0, "a late host costs one block, not more than the timeout");
    CHECK (! es.exchange (L.data(), R.data(), 512, nullptr, 0), "while the host is still on the old block the engine does not touch the buffers");
    delayUs = 0; std::this_thread::sleep_for (std::chrono::milliseconds (120));
    CHECK (es.exchange (L.data(), R.data(), 512, nullptr, 0), "the host catches up and the next block works again");
    CHECK (es.missed >= 2, "late blocks are counted");

    stop = true; m->quit = 1; eng.post(); hostThread.join(); eng.close(); host.close(); delete m;
    std::printf (fails ? "FAILED\n" : "all passed\n");
    return fails ? 1 : 0;
}
