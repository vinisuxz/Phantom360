// Display_x360.cpp -- Xbox 360 implementation of lwjgl::Display.
//
// The surface is the 1280x720 one the bring-up title opened through
// xsdk_present_open. Opening the GPU/present chain and the per-frame
// resolve+present belong to the Xenos renderer (RenderAPI_X360, next step); until
// then create()/swapBuffers() only keep the bookkeeping the game loop needs.
#ifdef X360_PLATFORM

#include "lwjgl/Display.h"

#include "x360/render/X360Render.h"
#include "client/Minecraft.h"
#include "net/minecraft/src/GuiScreen.h"

namespace
{
constexpr int kWidth = 1280;
constexpr int kHeight = 720;
bool g_created = false;
}

void x360PollUsbMouse(); // InputBackend_X360.cpp
void x360PollUsbKeyboard(); // InputBackend_X360.cpp

namespace lwjgl
{
namespace Display
{

void create() { g_created = xr::init(); }

void setDisplayMode(const DisplayMode &) {}
DisplayMode getDisplayMode() { return DisplayMode(kWidth, kHeight); }

void setTitle(const jstring &) {}
void setFullscreen(bool) {}

bool isCloseRequested() { return false; }
bool isVisible() { return true; }
bool isActive() { return true; }
bool isMinimized() { return false; }

void processMessages()
{
	// The pad is polled once per game tick (platformPollGamepad); here we only
	// make sure gameplay owns the "mouse" when no screen is open.
	Minecraft *mc = Minecraft::getMinecraft();
	const bool inMenu = (mc != nullptr && mc->currentScreen != nullptr);
	if (!inMenu && mc != nullptr && mc->theWorld != nullptr && !mc->inGameHasFocus)
		mc->setIngameFocus();
}

void swapBuffers()
{
	if (g_created)
		xr::present();
}

void update(bool doProcessMessages)
{
	swapBuffers();
	x360PollUsbMouse();
	x360PollUsbKeyboard();
	if (doProcessMessages)
		processMessages();
}

int_t getX() { return 0; }
int_t getY() { return 0; }
int_t getWidth() { return kWidth; }
int_t getHeight() { return kHeight; }

} // namespace Display
} // namespace lwjgl

#endif // X360_PLATFORM
