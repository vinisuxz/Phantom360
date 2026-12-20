#include "platform/ScreenshotBackend.h"

// No screenshot path on the console yet; an empty name means "not saved".
namespace ScreenshotBackend
{
std::string save(const std::string &, int_t, int_t)
{
    return std::string();
}
}
