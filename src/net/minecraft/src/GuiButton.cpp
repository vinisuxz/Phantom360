#include "GuiButton.h"
#include "FontRenderer.h"
#include "RenderEngine.h"
#include "Minecraft.h"
#include "platform/RenderAPI.h"

GuiButton::GuiButton(int_t id_, int_t x, int_t y, const std::string &text)
	: GuiButton(id_, x, y, 200, 20, text)
{
}

GuiButton::GuiButton(int_t id_, int_t x, int_t y, int_t w, int_t h, const std::string &text)
	: width(w)
	, height(h)
	, xPosition(x)
	, yPosition(y)
	, displayString(text)
	, id(id_)
	, enabled(true)
	, enabled2(true)
	, keyboardSelected(false)
{
}

int_t GuiButton::getHoverState(bool hovered)
{
	// Heritage button art in /gui/gui.png: row 0 is the gray button, row 1 the
	// green one, row 2 the gray again for disabled. Map the states onto that:
	// idle -> gray, hovered/selected -> green, disabled -> gray.
	int_t state = 0;
	if (!enabled)
	{
		state = 2;
	}
	else if (hovered)
	{
		state = 1;
	}
	return state;
}

void GuiButton::drawButton(Minecraft *mc, int_t mouseX, int_t mouseY)
{
	if (!enabled2) return;

	FontRenderer *fontrenderer = mc->fontRenderer;
	renderBindTexture(mc->renderEngine->getTexture("/gui/gui.png"));
	renderColor4f(1.0f, 1.0f, 1.0f, 1.0f);
	bool hovered = keyboardSelected || (mouseX >= xPosition && mouseY >= yPosition
	            && mouseX < xPosition + width && mouseY < yPosition + height);
	int_t k = getHoverState(hovered);
	drawTexturedModalRect(xPosition,              yPosition, 0,               46 + k * 20, width / 2,       height);
	drawTexturedModalRect(xPosition + width / 2,  yPosition, 200 - width / 2, 46 + k * 20, width / 2,       height);
	mouseDragged(mc, mouseX, mouseY);
    const std::string label = fontrenderer->trimStringToWidth(displayString, width - 8);
	if (!enabled)
	{
		drawCenteredString(fontrenderer, label, xPosition + width / 2, yPosition + (height - 8) / 2, 0xffa0a0a0);
	}
	else if (hovered)
	{
		// Green Heritage button: white text.
		drawCenteredString(fontrenderer, label, xPosition + width / 2, yPosition + (height - 8) / 2, 0xffffffff);
	}
	else
	{
		// Gray Heritage button: slightly dark gray text.
		drawCenteredString(fontrenderer, label, xPosition + width / 2, yPosition + (height - 8) / 2, 0xff303030);
	}
}

void GuiButton::mouseDragged(Minecraft *mc, int_t mouseX, int_t mouseY)
{
}

void GuiButton::mouseReleased(int_t mouseX, int_t mouseY)
{
}

bool GuiButton::mousePressed(Minecraft *mc, int_t mouseX, int_t mouseY)
{
	return enabled && enabled2
	    && mouseX >= xPosition && mouseY >= yPosition
	    && mouseX < xPosition + width && mouseY < yPosition + height;
}

void GuiButton::setKeyboardSelected(bool selected)
{
	keyboardSelected = selected;
}
