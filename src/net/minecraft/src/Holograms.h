#pragma once
// Floating name tags for 1.8 armor stands (BedWars NPC titles, holograms).
// Filled by NetClientHandler::handleChat from the protocol translator and
// drawn once per frame after the world entities.
#include <cstdlib>
#include <map>
#include <string>
#include <vector>

#include "FontRenderer.h"
#include "Minecraft.h"
#include "RenderManager.h"
#include "Tessellator.h"
#include "platform/RenderAPI.h"

namespace holograms
{
struct Entry
{
	double x = 0, y = 0, z = 0; // label position in world space
	std::string text;
	double off = 2.4;
};

inline std::map<int, Entry> &all()
{
	static std::map<int, Entry> m;
	return m;
}

// Message formats (after the \x01H prefix):
//   R<eid>
//   S<eid>\x02x\x02y\x02z\x02yoffCenti\x02text   (x/y/z in 1/32 block)
inline void handleMessage(const std::string &msg)
{
	if (msg.size() < 4)
		return;
	const char op = msg[2];
	if (op == 'C')
	{
		all().clear();
		return;
	}
	if (op == 'R')
	{
		all().erase(atoi(msg.c_str() + 3));
		return;
	}
	if (op != 'S')
		return;
	std::vector<std::string> parts;
	std::string cur;
	for (size_t i = 3; i < msg.size(); ++i)
	{
		if (msg[i] == '\x02' && parts.size() < 5)
		{
			parts.push_back(cur);
			cur.clear();
		}
		else
			cur += msg[i];
	}
	parts.push_back(cur);
	if (parts.size() != 6)
		return;
	Entry e;
	e.x = atoi(parts[1].c_str()) / 32.0;
	e.y = atoi(parts[2].c_str()) / 32.0;
	e.z = atoi(parts[3].c_str()) / 32.0;
	e.off = atoi(parts[4].c_str()) / 100.0;
	e.text = parts[5];
	if (all().size() > 512)
		all().clear();
	all()[atoi(parts[0].c_str())] = e;
}

inline void clear()
{
	all().clear();
}

inline void render(Minecraft *mc)
{
	if (all().empty() || mc == nullptr || mc->fontRenderer == nullptr || RenderManager::instance == nullptr ||
	    RenderManager::instance->livingPlayer == nullptr)
		return;
	RenderManager *rm = RenderManager::instance;
	FontRenderer *font = mc->fontRenderer;
	for (const auto &kv : all())
	{
		const Entry &e = kv.second;
		const double dx = e.x - RenderManager::renderPosX;
		const double dy = e.y + e.off - RenderManager::renderPosY;
		const double dz = e.z - RenderManager::renderPosZ;
		if (dx * dx + dy * dy + dz * dz > 48.0 * 48.0)
			continue;
		const float sc = (1.0f / 60.0f) * 1.6f;
		renderPushMatrix();
		renderTranslate(static_cast<float>(dx), static_cast<float>(dy), static_cast<float>(dz));
		renderNormal3f(0.0f, 1.0f, 0.0f);
		renderRotate(-rm->playerViewY, 0.0f, 1.0f, 0.0f);
		renderRotate(rm->playerViewX, 1.0f, 0.0f, 0.0f);
		renderScale(-sc, -sc, sc);
		renderDisable(RenderCapability::Lighting);
		renderDepthMask(false);
		renderDisable(RenderCapability::DepthTest);
		renderEnable(RenderCapability::Blend);
		renderBlendFunc(RenderBlendFactor::SrcAlpha, RenderBlendFactor::OneMinusSrcAlpha);
		Tessellator *tess = &Tessellator::instance;
		const int w = font->getStringWidth(e.text) / 2;
		renderDisable(RenderCapability::Texture2D);
		tess->startDrawingQuads();
		tess->setColorRGBA_F(0.0f, 0.0f, 0.0f, 0.25f);
		tess->addVertex(-w - 1, -1, 0.0f);
		tess->addVertex(-w - 1, 8, 0.0f);
		tess->addVertex(w + 1, 8, 0.0f);
		tess->addVertex(w + 1, -1, 0.0f);
		tess->draw();
		renderEnable(RenderCapability::Texture2D);
		font->drawString(e.text, -w, 0, -1);
		renderEnable(RenderCapability::DepthTest);
		renderDepthMask(true);
		renderEnable(RenderCapability::Lighting);
		renderDisable(RenderCapability::Blend);
		renderColor4f(1.0f, 1.0f, 1.0f, 1.0f);
		renderPopMatrix();
	}
}
} // namespace holograms
