#include "PlayerControllerMP.h"

#include <cmath>

#include "Block.h"
#include "Container.h"
#include "Entity.h"
#include "EntityClientPlayerMP.h"
#include "EntityPlayer.h"
#include "GuiIngame.h"
#include "InventoryPlayer.h"
#include "ItemBlock.h"
#include "ItemStack.h"
#include "Minecraft.h"
#include "NetClientHandler.h"
#include "Packet102WindowClick.h"
#include "Packet107CreativeSetSlot.h"
#include "Packet108EnchantItem.h"
#include "Packet14BlockDig.h"
#include "Packet15Place.h"
#include "Packet16BlockItemSwitch.h"
#include "Packet7UseEntity.h"
#include "PlaceHit.h"
#include "MovingObjectPosition.h"
#include "Vec3D.h"
#include "platform/Log.h"
#include "PlayerControllerCreative.h"
#include "RenderGlobal.h"
#include "Session.h"
#include "SoundManager.h"
#include "StepSound.h"
#include "World.h"

PlayerControllerMP::PlayerControllerMP(Minecraft *minecraft, NetClientHandler *netclienthandler)
	: PlayerController(minecraft)
	, currentBlockX(-1)
	, currentBlockY(-1)
	, currentblockZ(-1)
	, curBlockDamageMP(0.0f)
	, prevBlockDamageMP(0.0f)
	, field_9441_h(0.0f)
	, blockHitDelay(0)
	, isHittingBlock(false)
	, creativeMode(false)
	, netClientHandler(netclienthandler)
	, currentPlayerItem(0)
{
}

PlayerControllerMP::~PlayerControllerMP()
{
	delete netClientHandler;
	netClientHandler = nullptr;
}

void PlayerControllerMP::setCreative(bool creative)
{
	creativeMode = creative;
	if (mc == nullptr || mc->thePlayer == nullptr)
		return;
	EntityPlayer *player = mc->thePlayer;
	player->capabilities.allowFlying = creative;
	player->capabilities.isCreativeMode = creative;
	player->capabilities.disableDamage = creative;
	if (!creative)
		player->capabilities.isFlying = false;
}

bool PlayerControllerMP::shouldDrawHUD()
{
	return !creativeMode;
}

void PlayerControllerMP::flipPlayer(EntityPlayer *entityplayer)
{
	entityplayer->rotationYaw = -180.0f;
}

bool PlayerControllerMP::sendBlockRemoved(int_t i, int_t j, int_t k, int_t l)
{
	if (creativeMode)
		return PlayerController::sendBlockRemoved(i, j, k, l);

	int_t i1 = mc->theWorld->getBlockId(i, j, k);
	bool flag = PlayerController::sendBlockRemoved(i, j, k, l);
	ItemStack *itemstack = mc->thePlayer->getCurrentEquippedItem();
	if (itemstack != nullptr)
	{
		itemstack->onDestroyBlock(i1, i, j, k, mc->thePlayer);
		if (itemstack->stackSize == 0)
		{
			itemstack->onItemDestroyedByUse(mc->thePlayer);
			mc->thePlayer->destroyCurrentEquippedItem();
		}
	}
	return flag;
}

void PlayerControllerMP::clickBlock(int_t i, int_t j, int_t k, int_t l)
{
	if (creativeMode)
	{
		netClientHandler->addToSendQueue(new Packet14BlockDig(0, i, j, k, l));
		PlayerControllerCreative::clickBlockCreative(mc, this, i, j, k, l);
		blockHitDelay = 5;
	}
	else if (!isHittingBlock || i != currentBlockX || j != currentBlockY || k != currentblockZ)
	{
		netClientHandler->addToSendQueue(new Packet14BlockDig(0, i, j, k, l));
		int_t i1 = mc->theWorld->getBlockId(i, j, k);
		if (i1 > 0 && i1 < Block::BLOCK_REGISTRY_SIZE && Block::blocksList[i1] != nullptr)
		{
			if (curBlockDamageMP == 0.0f)
				Block::blocksList[i1]->onBlockClicked(mc->theWorld, i, j, k, mc->thePlayer);
			if (Block::blocksList[i1]->blockStrength(mc->thePlayer) >= 1.0f)
				sendBlockRemoved(i, j, k, l);
			else
			{
				isHittingBlock = true;
				currentBlockX = i;
				currentBlockY = j;
				currentblockZ = k;
				curBlockDamageMP = 0.0f;
				prevBlockDamageMP = 0.0f;
				field_9441_h = 0.0f;
			}
		}
	}
}

void PlayerControllerMP::resetBlockRemoving()
{
	curBlockDamageMP = 0.0f;
	isHittingBlock = false;
}

void PlayerControllerMP::sendBlockRemoving(int_t i, int_t j, int_t k, int_t l)
{
	syncCurrentPlayItem();
	if (blockHitDelay > 0)
	{
		blockHitDelay--;
		return;
	}
	if (creativeMode)
	{
		blockHitDelay = 5;
		netClientHandler->addToSendQueue(new Packet14BlockDig(0, i, j, k, l));
		PlayerControllerCreative::clickBlockCreative(mc, this, i, j, k, l);
	}
	else if (i == currentBlockX && j == currentBlockY && k == currentblockZ)
	{
		int_t i1 = mc->theWorld->getBlockId(i, j, k);
		if (i1 <= 0 || i1 >= Block::BLOCK_REGISTRY_SIZE)
		{
			isHittingBlock = false;
			return;
		}
		Block *block = Block::blocksList[i1];
		if (block == nullptr)
		{
			isHittingBlock = false;
			return;
		}
		curBlockDamageMP += block->blockStrength(mc->thePlayer);
		if (std::fmod(field_9441_h, 4.0f) == 0.0f)
			mc->sndManager->playSound(block->stepSound->getStepSound(), (float)i + 0.5f, (float)j + 0.5f, (float)k + 0.5f, (block->stepSound->getVolume() + 1.0f) / 8.0f, block->stepSound->getPitch() * 0.5f);
		field_9441_h++;
		if (curBlockDamageMP >= 1.0f)
		{
			isHittingBlock = false;
			netClientHandler->addToSendQueue(new Packet14BlockDig(2, i, j, k, l));
			sendBlockRemoved(i, j, k, l);
			curBlockDamageMP = 0.0f;
			prevBlockDamageMP = 0.0f;
			field_9441_h = 0.0f;
			blockHitDelay = 5;
		}
	}
	else
	{
		clickBlock(i, j, k, l);
	}
}

void PlayerControllerMP::setPartialTime(float f)
{
	if (curBlockDamageMP <= 0.0f)
	{
		mc->ingameGUI->damageGuiPartialTime = 0.0f;
		mc->renderGlobal->damagePartialTime = 0.0f; // drives the block-cracking overlay in drawBlockBreaking
	}
	else
	{
		float f1 = prevBlockDamageMP + (curBlockDamageMP - prevBlockDamageMP) * f;
		mc->ingameGUI->damageGuiPartialTime = f1;
		mc->renderGlobal->damagePartialTime = f1;
	}
}

float PlayerControllerMP::getBlockReachDistance()
{
	return creativeMode ? 5.0f : 4.5f;
}

void PlayerControllerMP::onWorldChanged(World *world)
{
	PlayerController::onWorldChanged(world);
}

void PlayerControllerMP::updateController()
{
	syncCurrentPlayItem();
	prevBlockDamageMP = curBlockDamageMP;
	mc->sndManager->playRandomMusicIfReady();
}

void PlayerControllerMP::syncCurrentPlayItem()
{
	int_t i = mc->thePlayer->inventory->currentItem;
	if (i != currentPlayerItem)
	{
		currentPlayerItem = i;
		netClientHandler->addToSendQueue(new Packet16BlockItemSwitch(currentPlayerItem));
	}
}

bool PlayerControllerMP::sendPlaceBlock(EntityPlayer *entityplayer, World *world, ItemStack *itemstack, int_t i, int_t j, int_t k, int_t l)
{
#ifdef X360_PLATFORM
	// The server judges a placement with the player's position one tick old.
	// If the new block would touch the player's box (widened by the current
	// motion to cover that lag), drop the click instead of sending it: the
	// server would reject it or the block would land inside the player and get
	// him pulled back. Holding the button just places it a tick later.
	if (itemstack != nullptr && dynamic_cast<ItemBlock *>(itemstack->getItem()) != nullptr &&
		entityplayer != nullptr && entityplayer->boundingBox != nullptr)
	{
		int_t tx = i, ty = j, tz = k;
		switch (l)
		{
		case 0: --ty; break;
		case 1: ++ty; break;
		case 2: --tz; break;
		case 3: ++tz; break;
		case 4: --tx; break;
		case 5: ++tx; break;
		default: break;
		}
		// Only a rising player is lower on the server than here (one tick old).
		const double lag = entityplayer->motionY > 0.0 ? entityplayer->motionY + 0.05 : 0.0;
		const AxisAlignedBB *bb = entityplayer->boundingBox;
		if (bb->maxX > tx && bb->minX < tx + 1.0 &&
			bb->maxZ > tz && bb->minZ < tz + 1.0 &&
			bb->maxY > ty + 0.001 && bb->minY - lag < ty + 1.0 - 0.001)
		{
			static int blockedLogs = 0;
			if (blockedLogs < 30)
			{
				++blockedLogs;
				MC_LOG_INFO("place", "click skipped: cell %d,%d,%d box x%.2f-%.2f y%.2f-%.2f z%.2f-%.2f motionY %.2f\n", tx, ty, tz,
				            bb->minX, bb->maxX, bb->minY, bb->maxY, bb->minZ, bb->maxZ, entityplayer->motionY);
			}
			return false;
		}
	}
#endif
	syncCurrentPlayItem();
#ifdef X360_PLATFORM
	{
		// Cursor position on the clicked face, like the vanilla 1.8 client.
		int cx = 8, cy = 8, cz = 8;
		const MovingObjectPosition *mop = mc != nullptr ? mc->objectMouseOver : nullptr;
		if (mop != nullptr && mop->hitVec != nullptr && mop->blockX == i && mop->blockY == j && mop->blockZ == k)
		{
			auto q = [](double v) { int r = static_cast<int>(v * 16.0); return r < 0 ? 0 : (r > 16 ? 16 : r); };
			cx = q(mop->hitVec->xCoord - i);
			cy = q(mop->hitVec->yCoord - j);
			cz = q(mop->hitVec->zCoord - k);
		}
		placehit::push(static_cast<std::uint8_t>(cx), static_cast<std::uint8_t>(cy), static_cast<std::uint8_t>(cz));
	}
#endif
	netClientHandler->addToSendQueue(new Packet15Place(i, j, k, l, entityplayer->inventory->getCurrentItem()));
	if (!creativeMode || itemstack == nullptr)
		return PlayerController::sendPlaceBlock(entityplayer, world, itemstack, i, j, k, l);

	int_t damage = itemstack->getItemDamage();
	int_t count = itemstack->stackSize;
	bool result = PlayerController::sendPlaceBlock(entityplayer, world, itemstack, i, j, k, l);
	itemstack->setItemDamage(damage);
	itemstack->stackSize = count;
	return result;
}

bool PlayerControllerMP::sendUseItem(EntityPlayer *entityplayer, World *world, ItemStack *itemstack)
{
	syncCurrentPlayItem();
	netClientHandler->addToSendQueue(new Packet15Place(-1, -1, -1, 255, entityplayer->inventory->getCurrentItem()));
	return PlayerController::sendUseItem(entityplayer, world, itemstack);
}

void PlayerControllerMP::onStoppedUsingItem(EntityPlayer *entityplayer)
{
	syncCurrentPlayItem();
	netClientHandler->addToSendQueue(new Packet14BlockDig(5, 0, 0, 0, 255));
	PlayerController::onStoppedUsingItem(entityplayer);
}

EntityPlayer *PlayerControllerMP::createPlayer(World *world)
{
	return new EntityClientPlayerMP(mc, world, mc->session, netClientHandler);
}

void PlayerControllerMP::attackEntity(EntityPlayer *entityplayer, Entity *entity)
{
	if (entityplayer == nullptr || entity == nullptr)
		return;
	syncCurrentPlayItem();
	netClientHandler->addToSendQueue(new Packet7UseEntity(entityplayer->entityId, entity->entityId, 1));
	entityplayer->attackTargetEntityWithCurrentItem(entity);
}

void PlayerControllerMP::interactWithEntity(EntityPlayer *entityplayer, Entity *entity)
{
	if (entityplayer == nullptr || entity == nullptr)
		return;
	syncCurrentPlayItem();
	netClientHandler->addToSendQueue(new Packet7UseEntity(entityplayer->entityId, entity->entityId, 0));
	entityplayer->useCurrentItemOnEntity(entity);
}

ItemStack *PlayerControllerMP::handleWindowClick(int_t i, int_t j, int_t k, bool flag, EntityPlayer *entityplayer)
{
	short_t word0 = entityplayer->craftingInventory->getNextTransactionID(entityplayer->inventory);
	ItemStack *itemstack = PlayerController::handleWindowClick(i, j, k, flag, entityplayer);
	netClientHandler->addToSendQueue(new Packet102WindowClick(i, j, k, flag, itemstack, word0));
	return itemstack;
}

void PlayerControllerMP::closeWindow(int_t i, EntityPlayer *)
{
	if (i == -9999)
		return;
}

void PlayerControllerMP::sendEnchantPacket(int_t windowId, int_t enchantment)
{
	if (netClientHandler != nullptr)
		netClientHandler->addToSendQueue(new Packet108EnchantItem(windowId, enchantment));
}

void PlayerControllerMP::sendSlotPacket(ItemStack *itemstack, int_t slot)
{
	if (creativeMode && netClientHandler != nullptr)
		netClientHandler->addToSendQueue(new Packet107CreativeSetSlot(slot, itemstack));
}

void PlayerControllerMP::sendPacketDropItem(ItemStack *itemstack)
{
	if (creativeMode && itemstack != nullptr && netClientHandler != nullptr)
		netClientHandler->addToSendQueue(new Packet107CreativeSetSlot(-1, itemstack));
}


bool PlayerControllerMP::func_35642_f()
{
	return true;
}

bool PlayerControllerMP::isNotCreative()
{
	return !creativeMode;
}

bool PlayerControllerMP::isInCreativeMode()
{
	return creativeMode;
}

bool PlayerControllerMP::extendedReach()
{
	return creativeMode;
}
