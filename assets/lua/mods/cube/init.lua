-- Cube Mod
-- Adds a usable Cube item that opens a personal 12-slot container (3 columns x 4 rows).
-- Right-click the Cube in inventory to open/close it.
-- Put items in the cube and press Transmute. Recipes below replace the contents.

local events = require("devilutionx.events")
local items  = require("devilutionx.items")
local game   = require("devilutionx.game")

local CUBE_MAPPING_ID = 10002
-- Frame 23 of objcurs.cel is reused as the cube cursor.
local CUBE_CURSOR = 23

events.ItemDataLoaded.add(function()
  items.addItem({
    mappingId     = CUBE_MAPPING_ID,
    name          = "Cube",
    shortName     = "Cube",
    type          = items.ItemType.Misc,
    class         = items.ItemClass.Misc,
    equipType     = items.ItemEquipType.Unequipable,
    cursorGraphic = CUBE_CURSOR,
    usable        = true,
    value         = 100,
    dropRate      = 10,
  })
end)

events.OnItemUse.add(function(p, item)
  if item.curs ~= CUBE_CURSOR then
    return false
  end
  game.toggleCube()
  return true
end)

local function countMatching(contents, miscId)
  local count = 0
  for _, item in ipairs(contents) do
    if item.miscId ~= miscId then
      return nil
    end
    count = count + 1
  end
  return count
end

-- OnCubeTransmute receives the items in the cube.
-- Return nil to leave them alone.
-- Return a list of new items, each { itemIndex = items.ItemIndex.X } or { mappingId = n }.
-- The list replaces the cube contents when every result fits.
events.OnCubeTransmute.add(function(contents)
  if countMatching(contents, items.ItemMiscID.Heal) == 3 then
    return { { itemIndex = items.ItemIndex.FullHeal } }
  end
  if countMatching(contents, items.ItemMiscID.Mana) == 3 then
    return { { itemIndex = items.ItemIndex.FullMana } }
  end
  return nil
end)
