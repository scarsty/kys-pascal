#include "kys_random.h"

#include <atomic>
#include <chrono>
#include <random>

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

namespace kysppc
{

uint32_t systemRandomSeed()
{
#ifdef __EMSCRIPTEN__
    return EM_ASM_INT({
        try { return globalThis.crypto.getRandomValues(new Uint32Array(1))[0]; }
        catch (error) {
            // No cryptographic source (for example an older, insecure browser).
            // Mix wall time, high-resolution time and a per-process serial.
            Module.kysSeedSerial = ((Module.kysSeedSerial || 0) + 1) >>> 0;
            return (Date.now() ^ Math.floor(performance.now() * 1000000) ^
                Math.imul(Module.kysSeedSerial, 0x9e3779b9)) >>> 0;
        }
    });
#else
    try
    {
        std::random_device source;
        return (uint32_t(source()) << 16) ^ uint32_t(source());
    }
    catch (...)
    {
        static std::atomic<uint32_t> serial{0};
        const auto ticks = std::chrono::high_resolution_clock::now().time_since_epoch().count();
        return uint32_t(ticks) ^ uint32_t(uint64_t(ticks) >> 32) ^ (++serial * 0x9e3779b9u);
    }
#endif
}

int GameplayRandom::next()
{
    state_ = state_ * 1664525u + 1013904223u;
    return static_cast<int>(state_ >> 1);
}

} // namespace kysppc
