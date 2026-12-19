#pragma once

#include "GuiScreen.h"
#include <string>

class GuiTexturePackSlot;
class GuiButton;
class TexturePackBase;

class GuiTexturePacks : public GuiScreen
{
	friend class GuiTexturePackSlot;

public:
	GuiTexturePacks(GuiScreen *guiscreen);
	~GuiTexturePacks() override;

	void initGui() override;
	void actionPerformed(GuiButton *guibutton) override;
	void confirmClicked(bool confirmed, int_t id) override;
	void drawScreen(int_t mouseX, int_t mouseY, float_t partialTick) override;
	void keyTyped(char_t c, int_t key) override;
	void handleSpecializedMenuInput() override;
	bool allowsPlatformPointerInput() const override { return true; }

	FontRenderer *getFont() { return fontRenderer; }
	int_t getSelectedPackIndex() const { return selectedPackIndex; }
	void setSelectedPackIndex(int_t index);
	void applySelectedPack();

protected:
	GuiScreen *guiScreen;

private:
	GuiTexturePackSlot *guiTexturePackSlot = nullptr;
	std::string screenTitle;
	int_t selectedPackIndex = -1;
	TexturePackBase *initialPack = nullptr;
	GuiButton *deleteButton = nullptr;
	GuiButton *applyButton = nullptr;
};
