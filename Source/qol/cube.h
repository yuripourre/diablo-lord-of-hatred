/**
 * @file qol/cube.h
 *
 * Personal Horadric Cube: a 3x4 item container opened from a usable inventory item.
 */
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "engine/point.hpp"
#include "items.h"
#include "utils/attributes.h"

namespace devilution {

/** @brief Columns in the cube grid. */
inline constexpr int CubeColumns = 3;
/** @brief Rows in the cube grid. */
inline constexpr int CubeRows = 4;

struct CubeData {
	std::vector<Item> items;
	/**
	 * @brief Grid of 1-based indexes into `items`. 0 is an empty cell.
	 * Every cell an item covers stores the same index. `items[n].position` is the bottom-left cell.
	 */
	std::array<std::array<uint8_t, CubeRows>, CubeColumns> grid {};
	bool dirty = false;

	void Clear()
	{
		items.clear();
		grid = {};
	}

	[[nodiscard]] uint8_t ItemIdAt(Point position) const
	{
		if (position.x < 0 || position.y < 0 || position.x >= CubeColumns || position.y >= CubeRows)
			return 0;
		return grid[static_cast<size_t>(position.x)][static_cast<size_t>(position.y)];
	}
};

extern DVL_API_FOR_TEST bool IsCubeOpen;
extern DVL_API_FOR_TEST CubeData Cube;

Point GetCubeSlotCoord(Point slot);
/** @brief Closes the cube. Returns false when a held item could not be put down, leaving the cube open. */
bool CloseCube();
void ToggleCube();
void DrawCube(const Surface &out);
void CheckCubeItem(Point mousePosition, bool isShiftHeld);
int CheckCubeHLight(Point mousePosition);
void CheckCubeButtonPress(Point mousePosition);
void CheckCubeButtonRelease(Point mousePosition);
void RefreshCubeItemStatFlags(const Player &player);
bool AutoPlaceItemInCube(const Item &item);
void RebuildCubeGrid();

} // namespace devilution
