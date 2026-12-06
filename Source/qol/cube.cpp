/**
 * @file qol/cube.cpp
 *
 * Personal Horadric Cube container and transmute button.
 */
#include "qol/cube.h"

#include <algorithm>
#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

#include <sol/sol.hpp>

#include "control/control.hpp"
#include "cursor.h"
#include "effects.h"
#include "engine/points_in_rectangle_range.hpp"
#include "engine/random.hpp"
#include "engine/rectangle.hpp"
#include "engine/render/clx_render.hpp"
#include "engine/render/primitive_render.hpp"
#include "engine/render/text_render.hpp"
#include "inv.h"
#include "lua/lua_global.hpp"
#include "msg.h"
#include "panels/quest_log.hpp"
#include "player.h"
#include "qol/stash.h"
#include "qol/visual_store.h"
#include "sound_effect_enums.h"
#include "stores.h"
#include "tables/itemdat.h"
#include "utils/language.h"
#include "utils/log.hpp"

namespace devilution {

bool IsCubeOpen;
CubeData Cube;

namespace {

constexpr int CubeCellPitch = INV_SLOT_SIZE_PX + 1;
constexpr int CubeGridOriginX = 116;
constexpr int CubeGridOriginY = 72;
constexpr int CubeTransmuteX = 96;
constexpr int CubeTransmuteY = 210;
constexpr Size CubeTransmuteSize { 128, 24 };
constexpr int CubeFrameInset = 8;
constexpr int CubeTitleY = 28;
constexpr int CubeTitleHeight = 18;
constexpr uint8_t CubePanelColor = PAL16_BLUE + 14;
constexpr uint8_t CubeSlotColor = PAL16_BLUE + 10;
constexpr uint8_t CubeFrameColor = PAL16_YELLOW + 4;
constexpr uint8_t CubeButtonColor = PAL16_BEIGE + 6;
constexpr uint8_t CubeButtonPressedColor = PAL16_YELLOW + 6;
constexpr Size CubeGridSize { CubeColumns, CubeRows };
constexpr PointsInRectangle<int> CubeGridRange { { { 0, 0 }, CubeGridSize } };
constexpr Displacement CubeSlotDrawOffset { 0, INV_SLOT_SIZE_PX - 1 };

bool CubeTransmutePressed = false;

Rectangle TransmuteButtonRect()
{
	return {
		GetLeftPanel().position + Displacement { CubeTransmuteX, CubeTransmuteY },
		CubeTransmuteSize,
	};
}

bool ItemFitsInCube(const Item &item)
{
	if (item._iMiscId == IMISC_ARENAPOT)
		return false;
	const Size itemSize = GetInventorySize(item);
	return itemSize.width >= 1 && itemSize.height >= 1
	    && itemSize.width <= CubeColumns && itemSize.height <= CubeRows;
}

bool RegionIsEmpty(const CubeData &cube, Point topLeft, Size itemSize)
{
	if (topLeft.x < 0 || topLeft.y < 0)
		return false;
	if (topLeft.x + itemSize.width > CubeColumns || topLeft.y + itemSize.height > CubeRows)
		return false;
	for (const Point point : PointsInRectangle(Rectangle { topLeft, itemSize })) {
		if (cube.ItemIdAt(point) != 0)
			return false;
	}
	return true;
}

void StampItem(CubeData &cube, size_t index)
{
	const Item &item = cube.items[index];
	const Size itemSize = GetInventorySize(item);
	const Point topLeft { item.position.x, item.position.y - (itemSize.height - 1) };
	const auto id = static_cast<uint8_t>(index + 1);
	for (const Point point : PointsInRectangle(Rectangle { topLeft, itemSize })) {
		cube.grid[static_cast<size_t>(point.x)][static_cast<size_t>(point.y)] = id;
	}
}

void ClearItemCells(CubeData &cube, size_t index)
{
	const auto id = static_cast<uint8_t>(index + 1);
	for (auto &column : cube.grid) {
		for (uint8_t &cell : column) {
			if (cell == id)
				cell = 0;
		}
	}
}

bool PlaceNewItem(CubeData &cube, Item item, Point topLeft)
{
	const Size itemSize = GetInventorySize(item);
	if (itemSize.width < 1 || itemSize.height < 1)
		return false;
	if (!RegionIsEmpty(cube, topLeft, itemSize))
		return false;
	item.position = topLeft + Displacement { 0, itemSize.height - 1 };
	cube.items.push_back(std::move(item));
	StampItem(cube, cube.items.size() - 1);
	return true;
}

bool AutoPlaceInCubeData(CubeData &cube, const Item &item)
{
	if (!ItemFitsInCube(item))
		return false;
	const Size itemSize = GetInventorySize(item);
	for (int y = 0; y <= CubeRows - itemSize.height; ++y) {
		for (int x = 0; x <= CubeColumns - itemSize.width; ++x) {
			if (PlaceNewItem(cube, item, { x, y }))
				return true;
		}
	}
	return false;
}

void RemoveCubeItem(size_t index)
{
	ClearItemCells(Cube, index);
	const size_t lastIndex = Cube.items.size() - 1;
	if (index != lastIndex) {
		Cube.items[index] = std::move(Cube.items[lastIndex]);
		const auto lastId = static_cast<uint8_t>(lastIndex + 1);
		const auto newId = static_cast<uint8_t>(index + 1);
		for (auto &column : Cube.grid) {
			for (uint8_t &cell : column) {
				if (cell == lastId)
					cell = newId;
			}
		}
	}
	Cube.items.pop_back();
	Cube.dirty = true;
}

std::optional<Point> FindTargetSlotUnderItemCursor(Point cursorPosition, Size itemSize)
{
	for (Point point : CubeGridRange) {
		const Rectangle cell {
			GetCubeSlotCoord(point),
			InventorySlotSizeInPixels + 1
		};
		if (!cell.contains(cursorPosition))
			continue;

		if (itemSize.height <= 1 && itemSize.width <= 1)
			return point;

		Displacement hotPixelCellOffset = { (itemSize.width - 1) / 2, (itemSize.height - 1) / 2 };
		if (itemSize.width % 2 == 0 && cell.contains(cursorPosition + Displacement { INV_SLOT_HALF_SIZE_PX, 0 }))
			hotPixelCellOffset.deltaX++;
		if (itemSize.height % 2 == 0 && cell.contains(cursorPosition + Displacement { 0, INV_SLOT_HALF_SIZE_PX }))
			hotPixelCellOffset.deltaY++;
		point.y = std::clamp(point.y - hotPixelCellOffset.deltaY, 0, CubeRows - itemSize.height);
		point.x = std::clamp(point.x - hotPixelCellOffset.deltaX, 0, CubeColumns - itemSize.width);
		return point;
	}
	return std::nullopt;
}

struct CubeOverlap {
	bool blocked = false;
	int itemIndex = -1;
};

CubeOverlap FindOverlap(Point topLeft, Size itemSize)
{
	CubeOverlap overlap;
	for (const Point point : PointsInRectangle(Rectangle { topLeft, itemSize })) {
		const uint8_t id = Cube.ItemIdAt(point);
		if (id == 0)
			continue;
		const int index = static_cast<int>(id) - 1;
		if (overlap.itemIndex == -1 || overlap.itemIndex == index) {
			overlap.itemIndex = index;
			continue;
		}
		overlap.blocked = true;
		return overlap;
	}
	return overlap;
}

void CheckCubePaste(Point cursorPosition)
{
	Player &player = *MyPlayer;
	if (!ItemFitsInCube(player.HoldItem))
		return;

	const Size itemSize = GetInventorySize(player.HoldItem);
	const std::optional<Point> targetSlot = FindTargetSlotUnderItemCursor(cursorPosition, itemSize);
	if (!targetSlot.has_value())
		return;

	const Point topLeft = *targetSlot;
	const CubeOverlap overlap = FindOverlap(topLeft, itemSize);
	if (overlap.blocked)
		return;

	PlaySFX(GetItemInvSnd(player.HoldItem));
	player.HoldItem.position = topLeft + Displacement { 0, itemSize.height - 1 };

	if (overlap.itemIndex == -1) {
		Cube.items.push_back(player.HoldItem.pop());
		StampItem(Cube, Cube.items.size() - 1);
	} else {
		const auto index = static_cast<size_t>(overlap.itemIndex);
		ClearItemCells(Cube, index);
		std::swap(Cube.items[index], player.HoldItem);
		StampItem(Cube, index);
	}

	Cube.dirty = true;
	NewCursor(player.HoldItem);
}

void CheckCubeCut(Point cursorPosition, bool automaticMove)
{
	std::optional<Point> slot;
	for (const Point point : CubeGridRange) {
		const Rectangle cell {
			GetCubeSlotCoord(point),
			InventorySlotSizeInPixels + 1
		};
		if (cell.contains(cursorPosition)) {
			slot = point;
			break;
		}
	}
	if (!slot.has_value())
		return;

	const uint8_t id = Cube.ItemIdAt(*slot);
	if (id == 0)
		return;

	Player &player = *MyPlayer;
	Item &holdItem = player.HoldItem;
	const auto index = static_cast<size_t>(id - 1);
	holdItem = Cube.items[index];

	bool moved = false;
	if (automaticMove) {
		if (CanBePlacedOnBelt(player, holdItem))
			moved = AutoPlaceItemInBelt(player, holdItem, true, true);
		else if (holdItem.isEquipment())
			moved = AutoEquip(player, holdItem, true, true);
		if (!moved)
			moved = AutoPlaceItemInInventory(player, holdItem, true);
	}

	if (!automaticMove || moved)
		RemoveCubeItem(index);

	if (holdItem.isEmpty())
		return;

	CalcPlrInv(player, true);
	holdItem._iStatFlag = player.CanUseItem(holdItem);
	if (automaticMove) {
		if (!moved)
			player.Say(HeroSpeech::IHaveNoRoom);
		holdItem.clear();
	} else {
		PlaySFX(SfxID::GrabItem);
		NewCursor(holdItem);
	}
}

std::optional<int> ReadOutputItemIndex(const sol::table &entry)
{
	const sol::object itemIndex = entry["itemIndex"];
	if (itemIndex.is<_item_indexes>())
		return static_cast<int>(itemIndex.as<_item_indexes>());
	if (itemIndex.is<int>())
		return itemIndex.as<int>();

	const sol::object mappingId = entry["mappingId"];
	if (!mappingId.is<int>())
		return std::nullopt;
	const auto found = ItemMappingIdsToIndices.find(mappingId.as<int>());
	if (found == ItemMappingIdsToIndices.end()) {
		LogError("OnCubeTransmute: no item with mapping id {}", mappingId.as<int>());
		return std::nullopt;
	}
	return found->second;
}

bool CollectCubeTransmuteOutputs(std::vector<Item> &outputs)
{
	outputs.clear();
	if (Cube.items.empty() || MyPlayer == nullptr)
		return false;

	sol::table *events = GetLuaEvents();
	if (events == nullptr)
		return false;

	const auto trigger = events->traverse_get<std::optional<sol::object>>("OnCubeTransmute", "trigger");
	if (!trigger.has_value() || !trigger->is<sol::protected_function>())
		return false;

	sol::state &lua = GetLuaState();
	sol::table contents = lua.create_table(static_cast<int>(Cube.items.size()), 0);
	for (size_t i = 0; i < Cube.items.size(); ++i)
		contents[i + 1] = Cube.items[i];

	const sol::protected_function function = trigger->as<sol::protected_function>();
	const sol::object result = SafeCallResult(function(contents), /*optional=*/true);
	if (!result.valid() || result.get_type() != sol::type::table)
		return false;

	const sol::table resultTable = result.as<sol::table>();
	const size_t outputCount = resultTable.size();
	if (outputCount == 0)
		return false;

	Player &player = *MyPlayer;
	outputs.reserve(outputCount);
	for (size_t i = 1; i <= outputCount; ++i) {
		const sol::object entryObject = resultTable[i];
		if (entryObject.get_type() != sol::type::table)
			return false;
		const std::optional<int> rawIndex = ReadOutputItemIndex(entryObject.as<sol::table>());
		if (!rawIndex.has_value() || *rawIndex < 0 || static_cast<size_t>(*rawIndex) >= AllItemsList.size()) {
			LogError("OnCubeTransmute: item index is missing or out of range");
			return false;
		}
		Item item;
		SetupAllItems(player, item, static_cast<_item_indexes>(*rawIndex), AdvanceRndSeed(), player.getCharacterLevel(), 1, false, false);
		outputs.push_back(std::move(item));
	}
	return true;
}

void TransmuteCube()
{
	if (MyPlayer == nullptr || Cube.items.empty())
		return;

	std::vector<Item> outputs;
	if (!CollectCubeTransmuteOutputs(outputs)) {
		MyPlayer->Say(HeroSpeech::ThatDidntDoAnything);
		return;
	}

	CubeData trial;
	for (const Item &item : outputs) {
		if (!AutoPlaceInCubeData(trial, item)) {
			MyPlayer->Say(HeroSpeech::IHaveNoRoom);
			return;
		}
	}

	Cube.items = std::move(trial.items);
	Cube.grid = trial.grid;
	Cube.dirty = true;
	RefreshCubeItemStatFlags(*MyPlayer);
	PlaySFX(SfxID::OperateShrine);
}

void OpenCube()
{
	if (IsStashOpen)
		CloseStash();
	if (IsVisualStoreOpen)
		CloseVisualStore();
	QuestLogIsOpen = false;
	if (CharFlag)
		CloseCharPanel();
	SpellbookFlag = false;
	IsCubeOpen = true;
	invflag = true;
	RefreshCubeItemStatFlags(*MyPlayer);
	PlaySFX(SfxID::ItemRock);
}

void DrawCubeFrame(const Surface &out, Rectangle panel)
{
	const Point topLeft = panel.position + Displacement { CubeFrameInset, CubeFrameInset };
	const int innerWidth = panel.size.width - (CubeFrameInset * 2);
	const int innerHeight = panel.size.height - (CubeFrameInset * 2);
	DrawHorizontalLine(out, topLeft, innerWidth, CubeFrameColor);
	DrawHorizontalLine(out, topLeft + Displacement { 0, innerHeight - 1 }, innerWidth, CubeFrameColor);
	DrawVerticalLine(out, topLeft, innerHeight, CubeFrameColor);
	DrawVerticalLine(out, topLeft + Displacement { innerWidth - 1, 0 }, innerHeight, CubeFrameColor);
}

} // namespace

Point GetCubeSlotCoord(Point slot)
{
	const Point local = (slot * CubeCellPitch) + Displacement { CubeGridOriginX, CubeGridOriginY };
	return GetLeftPanel().position + Displacement { local.x, local.y };
}

bool AutoPlaceItemInCube(const Item &item)
{
	if (!AutoPlaceInCubeData(Cube, item))
		return false;
	Cube.dirty = true;
	return true;
}

void RebuildCubeGrid()
{
	const std::vector<Item> loaded = std::move(Cube.items);
	Cube.Clear();
	for (const Item &item : loaded) {
		if (item.isEmpty())
			continue;
		const Size itemSize = GetInventorySize(item);
		const Point topLeft { item.position.x, item.position.y - (itemSize.height - 1) };
		if (PlaceNewItem(Cube, item, topLeft))
			continue;
		if (!AutoPlaceInCubeData(Cube, item))
			LogError("Cube: dropped an item that no longer fits");
	}
	Cube.dirty = false;
}

void RefreshCubeItemStatFlags(const Player &player)
{
	for (Item &item : Cube.items)
		item._iStatFlag = player.CanUseItem(item);
}

bool CloseCube()
{
	if (!IsCubeOpen)
		return true;

	Player &player = *MyPlayer;
	if (!player.HoldItem.isEmpty()) {
		const std::optional<Point> itemTile = FindAdjacentPositionForItem(player.position.future, player._pdir);
		if (itemTile.has_value()) {
			NetSendCmdPItem(true, CMD_PUTITEM, *itemTile, player.HoldItem);
		} else if (!AutoPlaceItemInBelt(player, player.HoldItem, true, true)
		    && !AutoPlaceItemInInventory(player, player.HoldItem, true)
		    && !AutoPlaceItemInCube(player.HoldItem)) {
			player.Say(HeroSpeech::IHaveNoRoom);
			return false;
		} else {
			PlaySFX(GetItemInvSnd(player.HoldItem));
		}
		player.HoldItem.clear();
		NewCursor(CURSOR_HAND);
	}

	IsCubeOpen = false;
	pcursCubeItem = -1;
	CubeTransmutePressed = false;
	return true;
}

void ToggleCube()
{
	if (MyPlayer == nullptr || IsPlayerInStore())
		return;
	if (IsCubeOpen)
		CloseCube();
	else
		OpenCube();
}

void DrawCube(const Surface &out)
{
	const Rectangle panel = GetLeftPanel();
	FillRect(out, panel.position.x, panel.position.y, panel.size.width, panel.size.height, CubePanelColor);
	DrawCubeFrame(out, panel);

	for (const Point slot : CubeGridRange) {
		const Point position = GetCubeSlotCoord(slot);
		FillRect(out, position.x, position.y, InventorySlotSizeInPixels.width, InventorySlotSizeInPixels.height, CubeSlotColor);
	}

	for (const Point slot : CubeGridRange) {
		const uint8_t itemId = Cube.ItemIdAt(slot);
		if (itemId == 0)
			continue;
		const Item &item = Cube.items[itemId - 1];
		InvDrawSlotBack(out, GetCubeSlotCoord(slot) + CubeSlotDrawOffset, InventorySlotSizeInPixels, item._iMagical);
	}

	for (const Point slot : CubeGridRange) {
		const uint8_t itemId = Cube.ItemIdAt(slot);
		if (itemId == 0)
			continue;
		const Item &item = Cube.items[itemId - 1];
		if (item.position != slot)
			continue;

		const int frame = item._iCurs + CURSOR_FIRSTITEM;
		const Point position = GetCubeSlotCoord(item.position) + CubeSlotDrawOffset;
		const ClxSprite sprite = GetInvItemSprite(frame);
		if (pcursCubeItem == static_cast<int>(itemId) - 1)
			ClxDrawOutline(out, GetOutlineColor(item, true), position, sprite);
		DrawItem(item, out, position, sprite);
	}

	const Point panelPosition = panel.position;
	DrawString(out, _("Horadric Cube"), { panelPosition + Displacement { 0, CubeTitleY }, { panel.size.width, CubeTitleHeight } },
	    { .flags = UiFlags::AlignCenter | UiFlags::ColorWhitegold });

	const Rectangle button = TransmuteButtonRect();
	const uint8_t buttonColor = CubeTransmutePressed ? CubeButtonPressedColor : CubeButtonColor;
	FillRect(out, button.position.x, button.position.y, button.size.width, button.size.height, buttonColor);
	DrawString(out, _("Transmute"), button, { .flags = UiFlags::AlignCenter | UiFlags::VerticalCenter | UiFlags::ColorWhite });
}

void CheckCubeItem(Point mousePosition, bool isShiftHeld)
{
	if (TransmuteButtonRect().contains(mousePosition))
		return;
	if (!MyPlayer->HoldItem.isEmpty())
		CheckCubePaste(mousePosition);
	else
		CheckCubeCut(mousePosition, isShiftHeld);
}

int CheckCubeHLight(Point mousePosition)
{
	for (const Point point : CubeGridRange) {
		const Rectangle cell {
			GetCubeSlotCoord(point),
			InventorySlotSizeInPixels + 1
		};
		if (!cell.contains(mousePosition))
			continue;

		const uint8_t itemId = Cube.ItemIdAt(point);
		if (itemId == 0)
			return -1;

		const Item &item = Cube.items[itemId - 1];
		if (item.isEmpty())
			return -1;

		InfoColor = item.getTextColor();
		InfoString = item.getName();
		FloatingInfoString = item.getName();
		if (item._iIdentified)
			PrintItemDetails(item);
		else
			PrintItemDur(item);
		return static_cast<int>(itemId) - 1;
	}
	return -1;
}

void CheckCubeButtonPress(Point mousePosition)
{
	CubeTransmutePressed = TransmuteButtonRect().contains(mousePosition);
}

void CheckCubeButtonRelease(Point mousePosition)
{
	if (CubeTransmutePressed && TransmuteButtonRect().contains(mousePosition))
		TransmuteCube();
	CubeTransmutePressed = false;
}

} // namespace devilution
