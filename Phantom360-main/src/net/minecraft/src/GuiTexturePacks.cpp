#include "GuiTexturePacks.h"
#include "GuiTexturePackSlot.h"
#include "GuiButton.h"
#include "GuiYesNo.h"
#include "GuiLoadTexturePacksMenu.h"
#include "StringTranslate.h"
#include "TexturePackList.h"
#include "TexturePackBase.h"
#include "RenderEngine.h"
#include "FontRenderer.h"
#include "SoundManager.h"
#include "Minecraft.h"

#if PLATFORM_PS2 || PLATFORM_WII
#include "platform/Input.h"
#endif

GuiTexturePacks::GuiTexturePacks(GuiScreen *guiscreen)
	: guiScreen(guiscreen)
	, guiTexturePackSlot(nullptr)
	, screenTitle("Texture Pack Manager")
	, selectedPackIndex(-1)
	, initialPack(nullptr)
	, deleteButton(nullptr)
	, applyButton(nullptr)
{
}

GuiTexturePacks::~GuiTexturePacks()
{
	delete guiTexturePackSlot;
	guiTexturePackSlot = nullptr;
}

void GuiTexturePacks::setSelectedPackIndex(int_t index)
{
	selectedPackIndex = index;
	const auto &packs = mc->texturePackList->getAvailableTexturePacks();
	if (selectedPackIndex >= 0 && selectedPackIndex < static_cast<int_t>(packs.size()))
	{
		TexturePackBase *pack = packs[selectedPackIndex];
		if (deleteButton != nullptr)
			deleteButton->enabled = !pack->isDefault();
		if (applyButton != nullptr)
			applyButton->enabled = (mc->texturePackList->getSelectedTexturePack() != pack);
	}
	else
	{
		if (deleteButton != nullptr)
			deleteButton->enabled = false;
		if (applyButton != nullptr)
			applyButton->enabled = false;
	}
}

void GuiTexturePacks::applySelectedPack()
{
	const auto &packs = mc->texturePackList->getAvailableTexturePacks();
	if (selectedPackIndex >= 0 && selectedPackIndex < static_cast<int_t>(packs.size()))
	{
		TexturePackBase *pack = packs[selectedPackIndex];
		if (mc->texturePackList->getSelectedTexturePack() != pack)
		{
			mc->texturePackList->setTexturePack(pack);
			mc->refreshResources();
			if (mc->sndManager != nullptr)
				mc->sndManager->playSoundFX("random.click", 1.0f, 1.0f);
			setSelectedPackIndex(selectedPackIndex);
		}
	}
}

void GuiTexturePacks::initGui()
{
	StringTranslate *stringtranslate = StringTranslate::getInstance();
	screenTitle = "Texture Pack Manager";
	mc->texturePackList->updateAvailableTexturePacks();
	initialPack = mc->texturePackList->getSelectedTexturePack();

	controlList.clear();

	// Row 1 buttons (Y = height - 48)
	controlList.push_back(new GuiButton(101, width / 2 - 155, height - 48, 150, 20, "Load Packs"));
	deleteButton = new GuiButton(102, width / 2 + 5, height - 48, 150, 20, "Delete Pack");
	controlList.push_back(deleteButton);

	// Row 2 buttons (Y = height - 25)
	applyButton = new GuiButton(103, width / 2 - 155, height - 25, 150, 20, "Apply Pack");
	controlList.push_back(applyButton);
	controlList.push_back(new GuiButton(200, width / 2 + 5, height - 25, 150, 20, stringtranslate->translateKey("gui.done")));

	delete guiTexturePackSlot;
	guiTexturePackSlot = new GuiTexturePackSlot(this);
	guiTexturePackSlot->registerScrollButtons(controlList, 7, 8);

	// Determine initial selection index matching currently active pack
	const auto &packs = mc->texturePackList->getAvailableTexturePacks();
	selectedPackIndex = 0;
	for (size_t idx = 0; idx < packs.size(); ++idx)
	{
		if (packs[idx] == initialPack)
		{
			selectedPackIndex = static_cast<int_t>(idx);
			break;
		}
	}
	setSelectedPackIndex(selectedPackIndex);
}

void GuiTexturePacks::actionPerformed(GuiButton *guibutton)
{
	if (!guibutton->enabled)
		return;

	if (guibutton->id == 101) // Load Packs
	{
		mc->displayGuiScreen(new GuiLoadTexturePacksMenu(this));
	}
	else if (guibutton->id == 102) // Delete Pack
	{
		const auto &packs = mc->texturePackList->getAvailableTexturePacks();
		if (selectedPackIndex >= 0 && selectedPackIndex < static_cast<int_t>(packs.size()))
		{
			TexturePackBase *pack = packs[selectedPackIndex];
			if (!pack->isDefault())
			{
				std::string name = pack->texturePackFileName;
				mc->displayGuiScreen(new GuiYesNo(this, "Are you sure you want to delete this texture pack?", name, "Delete", "Cancel", 1));
			}
		}
	}
	else if (guibutton->id == 103) // Apply Pack
	{
		applySelectedPack();
	}
	else if (guibutton->id == 200) // Done
	{
		applySelectedPack();
		mc->displayGuiScreen(guiScreen);
	}
	else if (guiTexturePackSlot != nullptr)
	{
		guiTexturePackSlot->actionPerformed(guibutton);
	}
}

void GuiTexturePacks::confirmClicked(bool confirmed, int_t id)
{
	if (confirmed && id == 1)
	{
		const auto &packs = mc->texturePackList->getAvailableTexturePacks();
		if (selectedPackIndex >= 0 && selectedPackIndex < static_cast<int_t>(packs.size()))
		{
			TexturePackBase *pack = packs[selectedPackIndex];
			if (!pack->isDefault())
			{
				mc->texturePackList->deleteTexturePack(pack);
				mc->refreshResources();
				initialPack = mc->texturePackList->getSelectedTexturePack();
				setSelectedPackIndex(0);
			}
		}
	}
	mc->displayGuiScreen(this);
}

void GuiTexturePacks::handleSpecializedMenuInput()
{
#if PLATFORM_PS2 || PLATFORM_WII
	const PlatformTextInputSnapshot pad = platformTextInputSnapshot(platformMenuPad());
	if ((pad.pressed & (PLATFORM_TEXT_BACK | PLATFORM_TEXT_CLOSE)) != 0)
	{
		if (mc->texturePackList->getSelectedTexturePack() != initialPack)
		{
			mc->refreshResources();
		}
		mc->displayGuiScreen(guiScreen);
		return;
	}
#endif
}

void GuiTexturePacks::keyTyped(char_t c, int_t key)
{
	if (key == 1) // ESC
	{
		if (mc->texturePackList->getSelectedTexturePack() != initialPack)
		{
			mc->refreshResources();
		}
		mc->displayGuiScreen(guiScreen);
		return;
	}
	GuiScreen::keyTyped(c, key);
}

void GuiTexturePacks::drawScreen(int_t mouseX, int_t mouseY, float_t partialTick)
{
	if (guiTexturePackSlot != nullptr)
		guiTexturePackSlot->drawScreen(mouseX, mouseY, partialTick);

	drawCenteredString(fontRenderer, screenTitle, width / 2, 10, 0xFFFFFF);
	drawCenteredString(fontRenderer, std::string("\xc2\xa7") + "7OptiCraft Heritage Texture System (.ochpack / .zip)", width / 2, 23, 0x888888);

	GuiScreen::drawScreen(mouseX, mouseY, partialTick);
}
