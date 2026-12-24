// X360CxxProbe.cpp - does the C++ runtime of the xsdk toolchain run what the game needs?
//
// OptiCraft is C++17 with STL containers, std::string, new/delete and (for its
// out-of-memory screen) std::bad_alloc. xsdk's own titles are C, so this is the
// first thing to learn on the console. Called from X360Bringup.c; every bit of
// the returned mask is one result, logged there.

#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

#if defined(X360_PROBE_EXCEPTIONS)
#include <new>
#include <stdexcept>
#endif

extern "C" {

enum {
    X360_PROBE_VECTOR = 1u << 0,
    X360_PROBE_STRING = 1u << 1,
    X360_PROBE_MAP = 1u << 2,
    X360_PROBE_BIG_ALLOC = 1u << 3,
    X360_PROBE_EXCEPTION = 1u << 4,
};

// Bits a title expects set when everything works (EXCEPTION only when probed).
uint32_t x360_cxx_probe_expected(void)
{
    uint32_t mask = X360_PROBE_VECTOR | X360_PROBE_STRING | X360_PROBE_MAP | X360_PROBE_BIG_ALLOC;
#if defined(X360_PROBE_EXCEPTIONS)
    mask |= X360_PROBE_EXCEPTION;
#endif
    return mask;
}

uint32_t x360_cxx_probe(void)
{
    uint32_t result = 0;

    {
        std::vector<int> v;
        for (int i = 0; i < 1000; i++)
            v.push_back(i * 3);
        long sum = 0;
        for (int x : v)
            sum += x;
        if (v.size() == 1000 && sum == 3L * 999 * 1000 / 2)
            result |= X360_PROBE_VECTOR;
    }

    {
        std::string s = "Opti";
        s += "Craft";
        s.append(" Heritage");
        if (s == "OptiCraft Heritage" && s.size() == 18)
            result |= X360_PROBE_STRING;
    }

    {
        std::map<int, int> m;
        for (int i = 0; i < 200; i++)
            m[i] = i * i;
        if (m.size() == 200 && m.at(12) == 144)
            result |= X360_PROBE_MAP;
    }

    {
        // 1 MiB through operator new: the chunk and asset code allocates far more.
        uint8_t* p = new uint8_t[1 << 20];
        for (size_t i = 0; i < (1u << 20); i += 4096)
            p[i] = static_cast<uint8_t>(i >> 12);
        bool ok = p[4096] == 1 && p[8192] == 2;
        delete[] p;
        if (ok)
            result |= X360_PROBE_BIG_ALLOC;
    }

#if defined(X360_PROBE_EXCEPTIONS)
    try {
        throw std::runtime_error("probe");
    } catch (const std::exception&) {
        result |= X360_PROBE_EXCEPTION;
    }
#endif

    return result;
}

}  // extern "C"
