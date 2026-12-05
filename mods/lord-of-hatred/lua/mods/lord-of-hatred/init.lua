-- Lord of Hatred
--
-- Same Soulstone quest as the soulstone mod, with a different ending:
--   - Defines the Soulstone with the custom items API (no TSV, no custom sprite).
--   - When Diablo is killed, skips his victory sequence and drops the Soulstone.
--     Diablo's body is left behind as the wounded townsman sprite.
--   - Speaking to Cain while carrying the Soulstone adds a "Travel to Kurast"
--     option. Choosing it moves you to Kurast.
--   - In Kurast, Cain offers "Return to Tristram" instead.
--
-- Kurast is the city in levels/kurast. It is a separate town: its own visit,
-- and the dungeon stairs there return you to Kurast.
--
-- Turn the soulstone mod off while this one is on. Both drop a Soulstone when
-- Diablo dies.

local events   = require("devilutionx.events")
local items    = require("devilutionx.items")
local monsters = require("devilutionx.monsters")
local player   = require("devilutionx.player")
local game     = require("devilutionx.game")
local towns    = require("devilutionx.towns")
local towners  = require("devilutionx.towners")

local TRISTRAM_TOWN_ID = 0
local KURAST_TOWN_ID = 1

local SOULSTONE_MAPPING_ID = 10002
-- Reuses the Blood Stone inventory graphic (ICURS_BLOOD_STONE).
local SOULSTONE_CURSOR = 25

local BODY_SPRITE = "towners\\butch\\deadguy"
local BODY_SPRITE_WIDTH = 96
-- Only show the first frame, so the body lies still instead of playing the
-- townsman's animation.
local BODY_SPRITE_FRAMES = 1

local CAIN_TOWNER = "cain"
local TRAVEL_TO_KURAST_LABEL = "Travel to Kurast"
local RETURN_TO_TRISTRAM_LABEL = "Return to Tristram"

-- Sub-tiles per mega-tile. Kurast uses the same 64x256 town pillars as Tristram.
local TOWN_PILLAR_MICRO_TILES = 16

-- Playable area inside the Kurast map border.
local KURAST_BOUNDS_MIN_X = 22
local KURAST_BOUNDS_MIN_Y = 22
local KURAST_BOUNDS_MAX_X = 89
local KURAST_BOUNDS_MAX_Y = 89

-- Where you appear when arriving from Tristram, and the matching walk-in tile.
local KURAST_ARRIVE_X = 56
local KURAST_ARRIVE_Y = 77
local KURAST_MAIN_X = 55
local KURAST_MAIN_Y = 77

local KURAST_ASSET = "levels\\kurast\\kurast"

local soulstoneItemIdx = nil

-- Jungle temple in the north-west. Leads down to the cathedral.
local KURAST_DUNGEON_X = 31
local KURAST_DUNGEON_TRIGGER_Y = 28
local KURAST_DUNGEON_RETURN_Y = 31

-- Collapsed well. Leads down to the catacombs.
local KURAST_CATACOMBS_X = 31
local KURAST_CATACOMBS_TRIGGER_Y = 60
local KURAST_CATACOMBS_RETURN_Y = 61

local DUNGEON_PLACE_NAME = "dungeon"
local CATACOMBS_PLACE_NAME = "catacombs"
local TRAVINCAL_PLACE_NAME = "Travincal"
local HELL_PLACE_NAME = "hell"

-- ─── Kurast ──────────────────────────────────────────────────────────────────
--
-- The jungle temple opens the cathedral, the collapsed well opens the catacombs,
-- the carved gateway on the north-east islet opens Travincal, and the hellmouth
-- on the south-east islet opens Hell.

towns.register({
  townId = KURAST_TOWN_ID,
  name = "Kurast",
  assets = {
    dungeonCel = KURAST_ASSET .. ".cel",
    megaTile = KURAST_ASSET .. ".til",
    min = KURAST_ASSET .. ".min",
    sol = KURAST_ASSET .. ".sol",
    palette = KURAST_ASSET .. ".pal",
    microTileLen = TOWN_PILLAR_MICRO_TILES,
  },
  sectors = {
    { path = KURAST_ASSET .. ".dun", x = 0, y = 0 },
  },
  bounds = {
    min = { x = KURAST_BOUNDS_MIN_X, y = KURAST_BOUNDS_MIN_Y },
    max = { x = KURAST_BOUNDS_MAX_X, y = KURAST_BOUNDS_MAX_Y },
  },
  entries = {
    { type = "main", x = KURAST_MAIN_X, y = KURAST_MAIN_Y },
    { type = "townswitch", x = KURAST_ARRIVE_X, y = KURAST_ARRIVE_Y },
    { type = "prev", x = KURAST_DUNGEON_X, y = KURAST_DUNGEON_RETURN_Y },
    { type = "twarpup", x = KURAST_CATACOMBS_X, y = KURAST_CATACOMBS_RETURN_Y, warpFrom = 5 },
    { type = "twarpup", x = 75, y = 38, warpFrom = 9 },
    { type = "twarpup", x = 82, y = 78, warpFrom = 13 },
  },
  portals = {
    { x = 53, y = 57 },
    { x = 59, y = 57 },
    { x = 56, y = 54 },
    { x = 56, y = 60 },
  },
  triggers = {
    { x = KURAST_DUNGEON_X, y = KURAST_DUNGEON_TRIGGER_Y, kind = "nextlevel", name = DUNGEON_PLACE_NAME },
    { x = KURAST_CATACOMBS_X, y = KURAST_CATACOMBS_TRIGGER_Y, kind = "townwarp", level = 5, warp = "catacombs", name = CATACOMBS_PLACE_NAME },
    { x = 75, y = 37, kind = "townwarp", level = 9, warp = "caves", name = TRAVINCAL_PLACE_NAME },
    { x = 82, y = 77, kind = "townwarp", level = 13, warp = "hell", name = HELL_PLACE_NAME },
  },
  npcs = {
    { role = "storyteller", x = 54, y = 55 },
    { role = "drunk", x = 49, y = 77 },
    { role = "tavern", x = 48, y = 37 },
    { role = "healer", x = 57, y = 58 },
    { role = "witch", x = 74, y = 60 },
    { role = "smith", x = 60, y = 54 },
    { role = "barmaid", x = 37, y = 56 },
    { role = "boy", x = 48, y = 26 },
  },
})

-- ─── Item definition ─────────────────────────────────────────────────────────

events.ItemDataLoaded.add(function()
  items.addItemData({
    {
      name          = "Soulstone",
      description   = "Essence of Prime Evil\nSpeak to Cain.",
      itemType      = items.ItemType.Misc,
      class         = items.ItemClass.Quest,
      equipType     = items.ItemEquipType.Unequipable,
      cursorGraphic = SOULSTONE_CURSOR,
      usable        = false,
      value         = 0,
      dropRate      = 0,
    },
  }, SOULSTONE_MAPPING_ID)
  soulstoneItemIdx = items.getItemIndex(SOULSTONE_MAPPING_ID)
end)

local function isDiablo(monster)
  return monster.typeId == monsters.MonsterID.Diablo
end

local function playerHasSoulstone()
  if soulstoneItemIdx == nil then
    return false
  end
  local self = player.self()
  if self == nil then
    return false
  end
  return self:hasItem(soulstoneItemIdx)
end

-- ─── Diablo death ────────────────────────────────────────────────────────────

-- Fires once when Diablo is killed. Returning true skips the built-in victory
-- sequence; Diablo then dies like a regular monster.
events.OnMonsterDeath.add(function(monster, sendmsg)
  if not isDiablo(monster) or soulstoneItemIdx == nil then
    return false
  end

  local pos = monster.position
  game.addMissile(game.MissileID.ResurrectBeam, pos)
  -- Only the client that owns the kill spawns the item; it is synced to the others.
  if sendmsg then
    items.spawnQuestItem(soulstoneItemIdx, pos, true)
  end

  local self = player.self()
  if self ~= nil then
    self:say(player.HeroSpeech.VengeanceIsMine)
  end
  return true
end)

-- Fires when Diablo's death animation has finished. Returning true keeps him on
-- the map, shown as a body instead of a corpse.
events.OnMonsterDeathFinished.add(function(monster)
  if not isDiablo(monster) or soulstoneItemIdx == nil then
    return false
  end
  monster:setSprite(BODY_SPRITE, BODY_SPRITE_WIDTH, BODY_SPRITE_FRAMES)
  return true
end)

-- ─── Cain ────────────────────────────────────────────────────────────────────

-- Empty string hides the option. Shown on Cain's "Would you like to:" menu.
local function cainTravelLabel()
  local townId = towns.current()
  if townId == KURAST_TOWN_ID then
    return RETURN_TO_TRISTRAM_LABEL
  end
  if townId == TRISTRAM_TOWN_ID and playerHasSoulstone() then
    return TRAVEL_TO_KURAST_LABEL
  end
  return ""
end

local function cainTravel()
  local townId = towns.current()
  if townId == KURAST_TOWN_ID then
    towns.travel(TRISTRAM_TOWN_ID)
    return
  end
  if townId == TRISTRAM_TOWN_ID and playerHasSoulstone() then
    towns.travel(KURAST_TOWN_ID)
  end
end

towners.addDialogOption(CAIN_TOWNER, cainTravelLabel, cainTravel)
