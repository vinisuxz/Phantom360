#include "platform/LegacyControlPromptBackend.h"

// Xbox 360 pad glyph names come with the input backend; until then the prompts
// stay empty (the callers already treat an empty label as "show nothing").
std::string legacyControlPromptLabel(const GameSettings &, LegacyControlAction)
{
    return std::string();
}
