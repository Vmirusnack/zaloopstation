// The WASI libc++ has no threads, hence no std::mutex. The worklet is single threaded, so a no-op lock is exact.
#pragma once
#include <memory>
namespace std
{
struct mutex { void lock() {} void unlock() {} bool try_lock() { return true; } };
}
