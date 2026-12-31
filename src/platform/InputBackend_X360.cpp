// InputBackend_X360.cpp -- controller 1 through XamInputGetState.
//
// Same design as InputBackend_PC (SDL gamepad): sticks are exposed as analog
// snapshots, and button/trigger edges are turned into the synthetic LWJGL
// key/mouse events the shared GUI and gameplay code already understand
// (D-pad -> arrows, A -> Return/jump, B -> Escape/sneak, RT attack, LT use...).
// platformPollGamepad() is called once per game tick by Minecraft.cpp.
#include "platform/Input.h"

#include <chrono>
#include <cmath>
#include <cstdint>

#include "lwjgl/Display.h"
#include "lwjgl/Keyboard.h"
#include "lwjgl/Mouse.h"

#include "xsdk/kernel.h"
#include "xsdk/log.h"

namespace
{
// Xbox 360 button bits (the XInput layout the console's kernel reports).
enum PadBit : std::uint32_t
{
    BIT_DPAD_UP = 0x0001,
    BIT_DPAD_DOWN = 0x0002,
    BIT_DPAD_LEFT = 0x0004,
    BIT_DPAD_RIGHT = 0x0008,
    BIT_START = 0x0010,
    BIT_BACK = 0x0020,
    BIT_LEFT_THUMB = 0x0040,
    BIT_RIGHT_THUMB = 0x0080,
    BIT_LB = 0x0100,
    BIT_RB = 0x0200,
    BIT_A = 0x1000,
    BIT_B = 0x2000,
    BIT_X = 0x4000,
    BIT_Y = 0x8000,
};

constexpr std::uint32_t kButtonBits[] = {
    BIT_DPAD_UP, BIT_DPAD_DOWN, BIT_DPAD_LEFT, BIT_DPAD_RIGHT, BIT_START, BIT_BACK,
    BIT_LEFT_THUMB, BIT_RIGHT_THUMB, BIT_LB, BIT_RB, BIT_A, BIT_B, BIT_X, BIT_Y,
};
constexpr int kTrackedButtons = static_cast<int>(sizeof(kButtonBits) / sizeof(kButtonBits[0]));
constexpr int kTrackedTriggers = 2;

constexpr float kStickDeadzone = 0.20f;
constexpr float kCursorSpeed = 42.0f; // framebuffer pixels per tick at full deflection (squared response)

// Menu cursor driven by the sticks. While the pointer owns the menu, A clicks
// instead of pressing Enter; any D-pad press hands the menu back to selection.
bool s_pointerMode = false;
bool s_cursorUsed = false; // menu cursor stays hidden until a mouse/stick moves it
int s_cursorX = 640;
int s_cursorY = 360;
constexpr int kTriggerPressThreshold = 64; // 0..255
constexpr int kMenuRepeatDelay = 8;
constexpr int kMenuRepeatRate = 3;
constexpr int kScrollRepeatDelay = 6;
constexpr int kScrollRepeatRate = 2;

struct PadReading
{
    bool connected = false;
    std::uint32_t buttons = 0;
    int leftTrigger = 0;
    int rightTrigger = 0;
    float lx = 0, ly = 0, rx = 0, ry = 0; // raw, -1..1, Y positive = down
};

float normalizeAxis(int value)
{
    float out = value >= 0 ? static_cast<float>(value) / 32767.0f
                           : static_cast<float>(value) / 32768.0f;
    if (out < -1.0f) out = -1.0f;
    if (out > 1.0f) out = 1.0f;
    return out;
}

float applyDeadzone(float value)
{
    if (value > -kStickDeadzone && value < kStickDeadzone)
        return 0.0f;
    const float sign = value < 0.0f ? -1.0f : 1.0f;
    float magnitude = (std::fabs(value) - kStickDeadzone) / (1.0f - kStickDeadzone);
    if (magnitude > 1.0f) magnitude = 1.0f;
    return magnitude * sign;
}

PadReading readPad()
{
    PadReading out;
    INPUT_STATE state = {};
    // Which user slot holds the pad depends on how the console assigned it; take the first that answers.
    static std::uint32_t s_lastResult = 0xFFFFFFFFu;
    static std::uint32_t s_lastButtons = 0xFFFFFFFFu;
    static int s_logged = 0;
    std::uint32_t result = 0xFFFFFFFFu;
    int found = -1;
    for (std::uint32_t user = 0; user < 4; ++user)
    {
        INPUT_STATE probe = {};
        result = XamInputGetState(user, 0, &probe);
        if (result == ERROR_SUCCESS)
        {
            state = probe;
            found = static_cast<int>(user);
            break;
        }
    }
    if (static_cast<std::uint32_t>(found) != s_lastResult && s_logged < 40)
    {
        xsdk_log_write("x360 input: pad user %d (last result 0x%08X)", found, (unsigned)result);
        s_lastResult = static_cast<std::uint32_t>(found);
        ++s_logged;
    }
    if (found < 0)
        return out;
    if (static_cast<std::uint32_t>(state.gamepad.buttons) != s_lastButtons && s_logged < 40)
    {
        xsdk_log_write("x360 input: buttons %04X", (unsigned)state.gamepad.buttons);
        s_lastButtons = static_cast<std::uint32_t>(state.gamepad.buttons);
        ++s_logged;
    }
    out.connected = true;
    out.buttons = static_cast<std::uint32_t>(state.gamepad.buttons);
    out.leftTrigger = state.gamepad.left_trigger;
    out.rightTrigger = state.gamepad.right_trigger;
    out.lx = normalizeAxis(state.gamepad.thumb_lx);
    out.ly = -normalizeAxis(state.gamepad.thumb_ly); // pad up is positive; the game wants down positive
    out.rx = normalizeAxis(state.gamepad.thumb_rx);
    out.ry = -normalizeAxis(state.gamepad.thumb_ry);
    return out;
}

PlatformGamepadSnapshot snapshotFrom(const PadReading &pad, bool cooked)
{
    PlatformGamepadSnapshot out;
    out.connected = pad.connected;
    if (!pad.connected)
        return out;
    out.leftX = cooked ? applyDeadzone(pad.lx) : pad.lx;
    out.leftY = cooked ? applyDeadzone(pad.ly) : pad.ly;
    out.rightX = cooked ? applyDeadzone(pad.rx) : pad.rx;
    out.rightY = cooked ? applyDeadzone(pad.ry) : pad.ry;
    return out;
}

enum class Kind : std::uint8_t { None, Key, MouseButton, Wheel };

struct PadAction
{
    Kind kind = Kind::None;
    int code = 0;
    bool repeat = false;
    bool menuContext = false;
};

PadAction keyAction(int key, bool repeat = false) { PadAction a; a.kind = Kind::Key; a.code = key; a.repeat = repeat; return a; }
PadAction mouseAction(int button) { PadAction a; a.kind = Kind::MouseButton; a.code = button; return a; }
PadAction wheelAction(int delta) { PadAction a; a.kind = Kind::Wheel; a.code = delta; a.repeat = true; return a; }

PadAction menuAction(std::uint32_t bit)
{
    switch (bit)
    {
    case BIT_A:        return s_pointerMode ? mouseAction(0) : keyAction(lwjgl::Keyboard::KEY_RETURN);
    case BIT_B:        return keyAction(lwjgl::Keyboard::KEY_ESCAPE);
    case BIT_BACK:     return keyAction(lwjgl::Keyboard::KEY_ESCAPE);
    case BIT_START:    return keyAction(lwjgl::Keyboard::KEY_ESCAPE);
    case BIT_DPAD_UP:    return keyAction(lwjgl::Keyboard::KEY_UP, true);
    case BIT_DPAD_DOWN:  return keyAction(lwjgl::Keyboard::KEY_DOWN, true);
    case BIT_DPAD_LEFT:  return keyAction(lwjgl::Keyboard::KEY_LEFT, true);
    case BIT_DPAD_RIGHT: return keyAction(lwjgl::Keyboard::KEY_RIGHT, true);
    case BIT_LB:       return keyAction(lwjgl::Keyboard::KEY_PRIOR, true);
    case BIT_RB:       return keyAction(lwjgl::Keyboard::KEY_NEXT, true);
    default:           return PadAction();
    }
}

PadAction gameplayAction(std::uint32_t bit)
{
    switch (bit)
    {
    case BIT_A:           return keyAction(lwjgl::Keyboard::KEY_SPACE);  // jump
    case BIT_B:           return keyAction(lwjgl::Keyboard::KEY_LSHIFT); // sneak
    case BIT_X:           return keyAction(lwjgl::Keyboard::KEY_E);      // inventory
    case BIT_Y:           return keyAction(lwjgl::Keyboard::KEY_Q);      // drop
    case BIT_BACK:        return keyAction(lwjgl::Keyboard::KEY_TAB);    // player list
    case BIT_DPAD_UP:     return keyAction(lwjgl::Keyboard::KEY_T);      // chat (opens the on-screen keyboard)
    case BIT_START:       return keyAction(lwjgl::Keyboard::KEY_ESCAPE); // pause
    case BIT_RIGHT_THUMB: return keyAction(lwjgl::Keyboard::KEY_F5);     // perspective
    case BIT_LB:          return wheelAction(1);                         // previous slot
    case BIT_RB:          return wheelAction(-1);                        // next slot
    case BIT_DPAD_LEFT:   return wheelAction(1);
    case BIT_DPAD_RIGHT:  return wheelAction(-1);
    default:              return PadAction();
    }
}

std::uint32_t textBitsFor(std::uint32_t bit)
{
    switch (bit)
    {
    case BIT_A:        return PLATFORM_TEXT_TYPE;
    case BIT_B:        return PLATFORM_TEXT_CLOSE;
    case BIT_X:        return PLATFORM_TEXT_BACK;
    case BIT_Y:        return PLATFORM_TEXT_SPACE;
    case BIT_BACK:     return PLATFORM_TEXT_CLOSE;
    case BIT_START:    return PLATFORM_TEXT_ENTER;
    case BIT_DPAD_UP:    return PLATFORM_TEXT_UP;
    case BIT_DPAD_DOWN:  return PLATFORM_TEXT_DOWN;
    case BIT_DPAD_LEFT:  return PLATFORM_TEXT_LEFT;
    case BIT_DPAD_RIGHT: return PLATFORM_TEXT_RIGHT;
    case BIT_LB:       return PLATFORM_TEXT_PREV_PAGE;
    case BIT_RB:       return PLATFORM_TEXT_NEXT_PAGE;
    default:           return 0;
    }
}

int repeatDelayFor(const PadAction &a) { return a.kind == Kind::Wheel ? kScrollRepeatDelay : kMenuRepeatDelay; }
int repeatRateFor(const PadAction &a) { return a.kind == Kind::Wheel ? kScrollRepeatRate : kMenuRepeatRate; }

bool s_prevButton[kTrackedButtons] = {};
bool s_prevTrigger[kTrackedTriggers] = {};
PadAction s_heldButton[kTrackedButtons];
PadAction s_heldTrigger[kTrackedTriggers];
int s_buttonRepeat[kTrackedButtons] = {};
int s_triggerRepeat[kTrackedTriggers] = {};
bool s_hadPad = false;
std::uint32_t s_textHeld = 0;
std::uint32_t s_textPressed = 0;


void emitPress(const PadAction &a)
{
    switch (a.kind)
    {
    case Kind::Key:         lwjgl::Keyboard::detail::pushKey(a.code, true); break;
    case Kind::MouseButton: lwjgl::Mouse::detail::pushButton(a.code, true, s_cursorX, s_cursorY); break;
    case Kind::Wheel:       lwjgl::Mouse::detail::pushWheel(a.code, 0, 0); break;
    case Kind::None:        break;
    }
}

void emitRelease(const PadAction &a)
{
    switch (a.kind)
    {
    case Kind::Key:         lwjgl::Keyboard::detail::pushKey(a.code, false); break;
    case Kind::MouseButton: lwjgl::Mouse::detail::pushButton(a.code, false, s_cursorX, s_cursorY); break;
    case Kind::Wheel:
    case Kind::None:        break;
    }
}

void clearTracked()
{
    s_textHeld = 0;
    s_textPressed = 0;
    for (int i = 0; i < kTrackedButtons; ++i)
    {
        s_prevButton[i] = false;
        s_heldButton[i] = PadAction();
        s_buttonRepeat[i] = 0;
    }
    for (int i = 0; i < kTrackedTriggers; ++i)
    {
        s_prevTrigger[i] = false;
        s_heldTrigger[i] = PadAction();
        s_triggerRepeat[i] = 0;
    }
}

void releaseAll()
{
    for (int i = 0; i < kTrackedButtons; ++i) emitRelease(s_heldButton[i]);
    for (int i = 0; i < kTrackedTriggers; ++i) emitRelease(s_heldTrigger[i]);
    clearTracked();
}

void processEdge(bool down, bool wasDown, PadAction &held, int &repeatTicks,
                 const PadAction &target, bool menuContext)
{
    if (down && !wasDown)
    {
        held = target;
        held.menuContext = menuContext;
        repeatTicks = held.repeat ? repeatDelayFor(held) : 0;
        emitPress(held);
        return;
    }
    if (!down && wasDown)
    {
        emitRelease(held);
        held = PadAction();
        repeatTicks = 0;
        return;
    }
    if (down && wasDown && held.kind != Kind::None && held.repeat && held.menuContext == menuContext)
    {
        if (repeatTicks > 0) --repeatTicks;
        if (repeatTicks == 0)
        {
            emitPress(held);
            repeatTicks = repeatRateFor(held);
        }
    }
}
} // namespace

PlatformTextInputSnapshot platformTextInputSnapshot(int port)
{
    PlatformTextInputSnapshot out;
    if (port != 0)
        return out;
    out.connected = s_hadPad;
    out.held = s_textHeld;
    out.pressed = s_textPressed;
    s_textPressed = 0; // one consumer per tick sees each edge once
    return out;
}

PlatformGamepadSnapshot platformGamepadSnapshot(int port)
{
    return port == 0 ? snapshotFrom(readPad(), true) : PlatformGamepadSnapshot();
}

PlatformGamepadSnapshot platformRawGamepadSnapshot(int port)
{
    return port == 0 ? snapshotFrom(readPad(), false) : PlatformGamepadSnapshot();
}

void platformPollGamepad(bool menuContext)
{
    const PadReading pad = readPad();
    if (!pad.connected)
    {
        if (s_hadPad)
            releaseAll();
        s_hadPad = false;
        return;
    }

    // First poll with a pad (or after a reconnect): adopt its state without
    // emitting edges, so a button held during the handshake cannot fire.
    const bool freshPad = !s_hadPad;
    if (freshPad)
    {
        clearTracked();
        s_hadPad = true;
    }

    s_textHeld = 0;
    s_textPressed = 0;
    for (int i = 0; i < kTrackedButtons; ++i)
    {
        const std::uint32_t bit = kButtonBits[i];
        const bool down = (pad.buttons & bit) != 0;
        const std::uint32_t textBits = down ? textBitsFor(bit) : 0;
        s_textHeld |= textBits;
        if (!freshPad && down && !s_prevButton[i])
            s_textPressed |= textBits;
        if (!freshPad)
        {
            // While the on-screen keyboard owns the pad its own handler reads the text
            // bits: A types a letter, Start confirms. Synthetic Enter/Escape on top of that
            // would submit or close the field behind the player's back.
            if (menuContext && down && !s_prevButton[i] && (bit & (BIT_DPAD_UP | BIT_DPAD_DOWN | BIT_DPAD_LEFT | BIT_DPAD_RIGHT)))
                s_pointerMode = false;
            const PadAction target = menuContext ? (platformTextInputExclusive() ? PadAction() : menuAction(bit))
                                                 : gameplayAction(bit);
            processEdge(down, s_prevButton[i], s_heldButton[i], s_buttonRepeat[i], target, menuContext);
        }
        s_prevButton[i] = down;
    }

    if (menuContext && !platformTextInputExclusive() && !freshPad)
    {
        // Left or right stick (whichever is pushed further) moves the cursor.
        float sx = applyDeadzone(pad.lx), sy = applyDeadzone(pad.ly);
        const float rx = applyDeadzone(pad.rx), ry = applyDeadzone(pad.ry);
        if (std::fabs(rx) + std::fabs(ry) > std::fabs(sx) + std::fabs(sy))
        {
            sx = rx;
            sy = ry;
        }
        if (sx != 0.0f || sy != 0.0f)
        {
            const int w = static_cast<int>(lwjgl::Display::getWidth());
            const int h = static_cast<int>(lwjgl::Display::getHeight());
            const int dx = static_cast<int>(sx * std::fabs(sx) * kCursorSpeed);
            const int dy = static_cast<int>(sy * std::fabs(sy) * kCursorSpeed);
            int nx = s_cursorX + dx, ny = s_cursorY + dy;
            if (nx < 0) nx = 0;
            if (ny < 0) ny = 0;
            if (nx > w - 1) nx = w - 1;
            if (ny > h - 1) ny = h - 1;
            if (nx != s_cursorX || ny != s_cursorY)
            {
                lwjgl::Mouse::detail::pushMotion(nx, ny, nx - s_cursorX, ny - s_cursorY);
                s_cursorX = nx;
                s_cursorY = ny;
            }
            s_pointerMode = true;
            s_cursorUsed = true;
        }
    }
    if (!menuContext)
        s_pointerMode = false;

    const int triggers[kTrackedTriggers] = { pad.leftTrigger, pad.rightTrigger };
    for (int i = 0; i < kTrackedTriggers; ++i)
    {
        const bool down = triggers[i] >= kTriggerPressThreshold;
        if (i == 1 && down)
        {
            // RT held = capital letters on the on-screen keyboard.
            s_textHeld |= PLATFORM_TEXT_SHIFT;
            if (!freshPad && !s_prevTrigger[i])
                s_textPressed |= PLATFORM_TEXT_SHIFT;
        }
        if (!freshPad)
        {
            // RT (1) attacks with the left mouse button, LT (0) uses with the right one.
            const PadAction target = (!menuContext && down) ? mouseAction(i == 1 ? 0 : 1) : PadAction();
            processEdge(down, s_prevTrigger[i], s_heldTrigger[i], s_triggerRepeat[i], target, menuContext);
        }
        s_prevTrigger[i] = down;
    }
}

int platformMenuPad() { return 0; }
bool x360CursorUsed() { return s_cursorUsed; }
void x360GetCursorPos(int &x, int &y) { x = s_cursorX; y = s_cursorY; }
bool platformMenuPointerActive() { return s_pointerMode && !platformTextInputExclusive(); }
bool platformMenuMouseActive() { return s_pointerMode && !platformTextInputExclusive(); }
bool platformMenuCursorVisible() { return true; }

void platformSetMenuCursor(int x, int y)
{
    s_cursorX = x;
    s_cursorY = y;
    lwjgl::Mouse::setCursorPosition(x, lwjgl::Display::getHeight() - y - 1);
}

bool platformConsumeTouchCraftRequest() { return false; }
bool platformConsumeTouchPadTap() { return false; }

namespace
{
bool g_crosshairTargetsBlock = false;
}
void platformSetCrosshairTargetsBlock(bool targetsBlock) { g_crosshairTargetsBlock = targetsBlock; }
bool platformCrosshairTargetsBlock() { return g_crosshairTargetsBlock; }


const PlatformKeyboardHints& platformKeyboardHints()
{
    static const PlatformKeyboardHints hints = {
        { "A:type X:del D-pad:move", "LB/RB:page Y:shift", "Start:ok B:close" }, 3
    };
    return hints;
}

const char* platformInputDebugLine() { return ""; }

// ---------------------------------------------------------------------------
// Mouse USB, lido pelo plugin mouse360.xex
// ---------------------------------------------------------------------------
namespace
{
// Tem que ser igual a struct do plugin.
struct Mouse360
{
    std::uint32_t magica1, magica2;
    volatile std::uint32_t versao, conectado;
    volatile std::int32_t x, y, roda; // somas acumuladas
    volatile std::uint32_t botoes;
    volatile std::uint32_t apertos[3]; // conta cada clique, mesmo os rapidos
};

const Mouse360 *procurarMouse360()
{
    for (std::uint32_t a = 0x91440000u; a < 0x91480000u; a += 16)
    {
        if ((a & 0xFFFu) == 0 && !MmIsAddressValid(reinterpret_cast<const void *>(a)))
        {
            a += 0x1000 - 16;
            continue;
        }
        const Mouse360 *m = reinterpret_cast<const Mouse360 *>(a);
        if (m->magica1 == 0x4D4F5553u && m->magica2 == 0x33363021u && m->versao == 1)
            return m;
    }
    return nullptr;
}
} // namespace

// Chamado uma vez por quadro por Display_x360.cpp.
void x360PollUsbMouse()
{
    static const Mouse360 *m = nullptr;
    static int espera = 0;
    static std::int32_t ultX = 0, ultY = 0, ultRoda = 0;
    static std::uint32_t ultApertos[3] = {};
    static bool baixo[3] = {};

    if (m == nullptr)
    {
        if (espera-- > 0)
            return;
        espera = 120;
        m = procurarMouse360();
        if (m == nullptr)
            return;
        ultX = m->x;
        ultY = m->y;
        ultRoda = m->roda;
        for (int i = 0; i < 3; ++i)
            ultApertos[i] = m->apertos[i];
        xsdk_log_write("x360 input: plugin mouse360 encontrado");
    }

    const std::int32_t x = m->x, y = m->y, roda = m->roda;
    const int dx = x - ultX, dy = y - ultY, dw = roda - ultRoda;
    ultX = x;
    ultY = y;
    ultRoda = roda;

    if (dx != 0 || dy != 0)
    {
        if (lwjgl::Mouse::isGrabbed())
        {
            lwjgl::Mouse::detail::pushMotion(s_cursorX, s_cursorY, dx, dy);
        }
        else
        {
            const int w = static_cast<int>(lwjgl::Display::getWidth());
            const int h = static_cast<int>(lwjgl::Display::getHeight());
            int nx = s_cursorX + dx, ny = s_cursorY + dy;
            if (nx < 0) nx = 0;
            if (ny < 0) ny = 0;
            if (nx > w - 1) nx = w - 1;
            if (ny > h - 1) ny = h - 1;
            lwjgl::Mouse::detail::pushMotion(nx, ny, nx - s_cursorX, ny - s_cursorY);
            s_cursorX = nx;
            s_cursorY = ny;
            s_pointerMode = true;
            s_cursorUsed = true;
        }
    }

    if (dw != 0)
        lwjgl::Mouse::detail::pushWheel(dw > 0 ? 1 : -1, s_cursorX, s_cursorY);

    const std::uint32_t botoes = m->botoes;
    for (int i = 0; i < 3; ++i)
    {
        const std::uint32_t apertos = m->apertos[i];
        const bool agora = (botoes >> i) & 1u;
        if (apertos != ultApertos[i] && !baixo[i])
        {
            lwjgl::Mouse::detail::pushButton(i, true, s_cursorX, s_cursorY);
            baixo[i] = true;
        }
        ultApertos[i] = apertos;
        if (baixo[i] && !agora)
        {
            lwjgl::Mouse::detail::pushButton(i, false, s_cursorX, s_cursorY);
            baixo[i] = false;
        }
    }
}

// ---------------------------------------------------------------------------
// Teclado USB, lido pelo plugin mouse360.xex (mesma ideia do mouse)
// ---------------------------------------------------------------------------
namespace
{
// Tem que ser igual a struct do plugin.
struct Teclado360
{
    std::uint32_t magica1, magica2;
    volatile std::uint32_t versao, conectado, escrita;
    volatile std::uint16_t fila[64];
};

const Teclado360 *procurarTeclado360()
{
    for (std::uint32_t a = 0x91440000u; a < 0x91480000u; a += 16)
    {
        if ((a & 0xFFFu) == 0 && !MmIsAddressValid(reinterpret_cast<const void *>(a)))
        {
            a += 0x1000 - 16;
            continue;
        }
        const Teclado360 *k = reinterpret_cast<const Teclado360 *>(a);
        if (k->magica1 == 0x4B455942u && k->magica2 == 0x33363021u && k->versao == 1)
            return k;
    }
    return nullptr;
}

// Uso HID (pagina 7) -> codigo de tecla do LWJGL 1 (o mesmo do enum Keyboard::Key).
int hidParaLwjgl(int u)
{
    static const std::uint8_t letras[26] = {30, 48, 46, 32, 18, 33, 34, 35, 23, 36, 37, 38, 50,
                                            49, 24, 25, 16, 19, 31, 20, 22, 47, 17, 45, 21, 44};
    if (u >= 0x04 && u <= 0x1D) return letras[u - 0x04];
    if (u >= 0x1E && u <= 0x26) return 2 + (u - 0x1E);   // 1..9
    if (u == 0x27) return 11;                            // 0
    if (u >= 0x3A && u <= 0x43) return 59 + (u - 0x3A);  // F1..F10
    switch (u)
    {
    case 0x28: return 28;  // Enter
    case 0x29: return 1;   // Esc
    case 0x2A: return 14;  // Backspace
    case 0x2B: return 15;  // Tab
    case 0x2C: return 57;  // Espaco
    case 0x2D: return 12;  // -
    case 0x2E: return 13;  // =
    case 0x2F: return 26;  // [
    case 0x30: return 27;  // ]
    case 0x31: return 43;  // barra invertida
    case 0x33: return 39;  // ;
    case 0x34: return 40;  // '
    case 0x35: return 41;  // `
    case 0x36: return 51;  // ,
    case 0x37: return 52;  // .
    case 0x38: return 53;  // /
    case 0x39: return 58;  // CapsLock
    case 0x44: return 87;  // F11
    case 0x45: return 88;  // F12
    case 0x46: return 183; // PrintScreen
    case 0x47: return 70;  // ScrollLock
    case 0x48: return 197; // Pause
    case 0x49: return 210; // Insert
    case 0x4A: return 199; // Home
    case 0x4B: return 201; // PageUp
    case 0x4C: return 211; // Delete
    case 0x4D: return 207; // End
    case 0x4E: return 209; // PageDown
    case 0x4F: return 205; // Direita
    case 0x50: return 203; // Esquerda
    case 0x51: return 208; // Baixo
    case 0x52: return 200; // Cima
    case 0x53: return 69;  // NumLock
    case 0x54: return 181; // KP /
    case 0x55: return 55;  // KP *
    case 0x56: return 74;  // KP -
    case 0x57: return 78;  // KP +
    case 0x58: return 156; // KP Enter
    case 0x59: return 79;  // KP 1
    case 0x5A: return 80;
    case 0x5B: return 81;
    case 0x5C: return 75;
    case 0x5D: return 76;
    case 0x5E: return 77;
    case 0x5F: return 71;
    case 0x60: return 72;
    case 0x61: return 73;  // KP 9
    case 0x62: return 82;  // KP 0
    case 0x63: return 83;  // KP .
    case 0xE0: return 29;  // Ctrl esq.
    case 0xE1: return 42;  // Shift esq.
    case 0xE2: return 56;  // Alt esq.
    case 0xE3: return 219; // Win esq.
    case 0xE4: return 157; // Ctrl dir.
    case 0xE5: return 54;  // Shift dir.
    case 0xE6: return 184; // Alt dir.
    case 0xE7: return 220; // Win dir.
    default: return 0;
    }
}

// Caractere digitado (layout americano). 0 = tecla sem caractere.
int hidParaChar(int u, bool shift, bool caps)
{
    if (u >= 0x04 && u <= 0x1D)
    {
        const char c = static_cast<char>('a' + (u - 0x04));
        return (shift != caps) ? (c - 'a' + 'A') : c;
    }
    if (u >= 0x1E && u <= 0x27)
    {
        static const char normal[] = "1234567890";
        static const char shifted[] = "!@#$%^&*()";
        return (shift ? shifted : normal)[u - 0x1E];
    }
    static const struct { int uso; char n, s; } tab[] = {
        {0x2C, ' ', ' '}, {0x2D, '-', '_'}, {0x2E, '=', '+'}, {0x2F, '[', '{'}, {0x30, ']', '}'},
        {0x31, '\\', '|'}, {0x33, ';', ':'}, {0x34, '\'', '"'}, {0x35, '`', '~'}, {0x36, ',', '<'},
        {0x37, '.', '>'}, {0x38, '/', '?'},
        {0x54, '/', '/'}, {0x55, '*', '*'}, {0x56, '-', '-'}, {0x57, '+', '+'},
    };
    for (const auto &e : tab)
        if (e.uso == u)
            return shift ? e.s : e.n;
    if (u >= 0x59 && u <= 0x62) // teclado numerico
        return "1234567890"[u == 0x62 ? 9 : u - 0x59];
    return 0;
}

std::int64_t agoraMs()
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::steady_clock::now().time_since_epoch()).count();
}

std::int64_t s_ultimaDigitacaoMs = -100000;
bool s_tecladoConectado = false;
} // namespace

bool x360KeyboardConnected() { return s_tecladoConectado; }

bool platformUsbKeyboardTypingRecently(int windowMs)
{
    return s_tecladoConectado && agoraMs() - s_ultimaDigitacaoMs <= windowMs;
}

// Chamado uma vez por quadro por Display_x360.cpp.
void x360PollUsbKeyboard()
{
    static const Teclado360 *k = nullptr;
    static int espera = 0;
    static std::uint32_t lido = 0;
    static bool shift = false, ctrl = false, caps = false;
    static bool apertada[256] = {};
    static int segurando = -1; // uso HID da tecla que repete
    static std::int64_t proxRepeticao = 0;

    if (k == nullptr)
    {
        if (espera-- > 0)
            return;
        espera = 120;
        k = procurarTeclado360();
        if (k == nullptr)
            return;
        lido = k->escrita;
        xsdk_log_write("x360 input: plugin teclado encontrado");
    }

    s_tecladoConectado = k->conectado != 0;

    const std::uint32_t w = k->escrita;
    __sync_synchronize();
    if (w - lido > 64)
        lido = w - 64; // perdeu eventos: pula para os mais novos
    while (lido != w)
    {
        const std::uint16_t ev = k->fila[lido & 63];
        ++lido;
        const int uso = ev & 0xFF;
        const bool desceu = (ev >> 8) & 1;
        if (uso == 0)
        {
            // teclado removido: solta tudo
            for (int c = 0; c < 256; ++c)
                if (apertada[c])
                {
                    lwjgl::Keyboard::detail::pushKey(c, false);
                    apertada[c] = false;
                }
            shift = ctrl = false;
            segurando = -1;
            continue;
        }
        const int code = hidParaLwjgl(uso);
        if (code == 0 || code >= 256)
            continue;
        if (uso == 0xE1 || uso == 0xE5)
            shift = desceu;
        if (uso == 0xE0 || uso == 0xE4)
            ctrl = desceu;
        if (uso == 0x39 && desceu)
            caps = !caps;
        if (desceu)
        {
            const int ch = ctrl ? 0 : hidParaChar(uso, shift, caps);
            lwjgl::Keyboard::detail::pushKeyChar(code, ch, true);
            apertada[code] = true;
            s_ultimaDigitacaoMs = agoraMs();
            if (ch != 0 || uso == 0x2A || uso == 0x4C || (uso >= 0x4F && uso <= 0x52))
            {
                segurando = uso;
                proxRepeticao = agoraMs() + 400;
            }
        }
        else
        {
            lwjgl::Keyboard::detail::pushKeyChar(code, 0, false);
            apertada[code] = false;
            if (segurando == uso)
                segurando = -1;
        }
    }

    // Repeticao de tecla (so quando a tela pede, como o LWJGL faz).
    if (segurando >= 0 && lwjgl::Keyboard::areRepeatEventsEnabled() && agoraMs() >= proxRepeticao)
    {
        proxRepeticao = agoraMs() + 35;
        const int code = hidParaLwjgl(segurando);
        const int ch = ctrl ? 0 : hidParaChar(segurando, shift, caps);
        lwjgl::Keyboard::detail::pushKeyChar(code, ch, true);
        s_ultimaDigitacaoMs = agoraMs();
    }
}
