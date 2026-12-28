// render/rendering.c - Core rendering functions
#include "../game_state.h"
#include "fast_draw.h"
#include "../world/cell_defs.h"
#include "../world/material.h"
#include "../world/biome.h"
#include "../world/designations.h"
#include "../core/input_mode.h"
#include "../core/time.h"
#include "../simulation/vapour.h"
#include "../simulation/moisture.h"
#include "../world/soil_mix.h"
#include "../entities/notice.h"
#include "../entities/talk.h"
#include "../entities/chase.h"
#include "../entities/workshops.h"
#include "../entities/furniture.h"
#include "../entities/item_defs.h"
#include "../simulation/floordirt.h"
#include "../simulation/lighting.h"
#include "../simulation/plants.h"
#include "../simulation/farming.h"
#include "../simulation/mood.h"
#include "../core/sim_manager.h"
#include "../core/effects.h"
#include "../entities/trains.h"
#include "../entities/belts.h"
#include "../entities/throwing.h"
#include "../entities/elevators.h"
#include "../simulation/balance.h"
#include "../world/pipes.h"
#include "../world/pumps.h"
#include "../world/mechanisms.h"
#include "../entities/work_motion.h"
#include <math.h>

#define MAX_VISIBLE_DEPTH    9
#define SOURCE_MARKER_INSET  0.3f
#define RAMP_OVERLAY_ALPHA   96
#define FRONT_VIEW_DEPTH_LAYERS  5

// Helper: calculate visible cell range with view frustum culling
static void GetVisibleCellRange(float size, int* minX, int* minY, int* maxX, int* maxY) {
    *minX = 0;
    *minY = 0;
    *maxX = gridWidth;
    *maxY = gridHeight;
    
    if (cullDrawing) {
        int screenW = GetScreenWidth();
        int screenH = GetScreenHeight();

        *minX = (int)((-offset.x) / size);
        *maxX = (int)((-offset.x + screenW) / size) + 1;
        *minY = (int)((-offset.y) / size);
        *maxY = (int)((-offset.y + screenH) / size) + 1;

        if (*minX < 0) *minX = 0;
        if (*minY < 0) *minY = 0;
        if (*maxX > gridWidth) *maxX = gridWidth;
        if (*maxY > gridHeight) *maxY = gridHeight;
    }
}

static void DrawLineToTile(float msx, float msy, int tx, int ty, int tz, Color color) {
    if (tz != currentViewZ) return;
    float ex = offset.x + (tx * CELL_SIZE + CELL_SIZE * 0.5f) * zoom;
    float ey = offset.y + (ty * CELL_SIZE + CELL_SIZE * 0.5f) * zoom;
    DrawLineEx((Vector2){msx, msy}, (Vector2){ex, ey}, 2.0f, color);
}

static Color MultiplyColor(Color a, Color b) {
    return (Color){
        (unsigned char)((a.r * b.r) / 255),
        (unsigned char)((a.g * b.g) / 255),
        (unsigned char)((a.b * b.b) / 255),
        (unsigned char)((a.a * b.a) / 255)
    };
}

static Color FireLevelColor(int level) {
    int r, g, b, alpha;
    if (level <= 2) {
        r = 180; g = 60; b = 20;
        alpha = 120 + level * 20;
    } else if (level <= 4) {
        r = 220; g = 100; b = 30;
        alpha = 150 + (level - 2) * 15;
    } else {
        r = 255; g = 150 + (level - 4) * 20; b = 50;
        alpha = 180 + (level - 4) * 15;
    }
    if (alpha > 230) alpha = 230;
    return (Color){r, g, b, alpha};
}

// A full-height wall for the cutaway fill: blocks walking, but a railing is waist high, a
// window shows its glass (the window sprite) and a locked door its door rather than a cut wall top
static bool IsCutawayWall(CellType c) {
    return CellBlocksMovement(c) && c != CELL_RAILING && c != CELL_WINDOW && !CellIsDoor(c);
}

// What a cut wall joins up to (no edge drawn on that side): walls, and windows set in them
static bool CutawayJoins(CellType c) {
    return IsCutawayWall(c) || c == CELL_WINDOW;
}

// A closed door is solid, so no light reaches its own cell: under a roof it would draw black. It takes
// the light of the brightest open cell beside it (the room it leads into).
static Color DoorLightColor(int x, int y, int z, Color skyColor) {
    Color best = GetLightColor(x, y, z, skyColor);
    int bestSum = best.r + best.g + best.b;
    static const int dx[4] = {0, 1, 0, -1}, dy[4] = {-1, 0, 1, 0};
    for (int i = 0; i < 4; i++) {
        int nx = x + dx[i], ny = y + dy[i];
        if (nx < 0 || ny < 0 || nx >= gridWidth || ny >= gridHeight) continue;
        if (CellIsSolid(GRID(nx, ny, z))) continue;
        Color c = GetLightColor(nx, ny, z, skyColor);
        int sum = c.r + c.g + c.b;
        if (sum > bestSum) { best = c; bestSum = sum; }
    }
    return best;
}

static Color FloorDarkenTint(Color base) {
    base.r = (unsigned char)((base.r * 75) / 100);
    base.g = (unsigned char)((base.g * 75) / 100);
    base.b = (unsigned char)((base.b * 75) / 100);
    return base;
}

static Color MaterialTint(MaterialType mat) {
    switch (mat) {
        case MAT_OAK: return (Color){139, 90, 43, 255};
        case MAT_PINE: return (Color){180, 140, 100, 255};
        case MAT_BIRCH: return (Color){220, 210, 190, 255};
        case MAT_WILLOW: return (Color){160, 140, 100, 255};
        case MAT_CONCRETE: return (Color){170, 170, 165, 255};   // placeholder grey until it has a sprite
        default: return WHITE;
    }
}

// The rail-* sprites are white: every material needs a colour (MaterialTint leaves stone
// and metal white, their wall sprites carry the colour)
static Color RailingTint(MaterialType mat) {
    switch (mat) {
        case MAT_IRON:    return (Color){120, 125, 135, 255};
        case MAT_GRANITE: return (Color){165, 160, 155, 255};
        case MAT_BRICK:   return (Color){170, 85, 60, 255};
        case MAT_NONE:    return WHITE;
        default: {
            Color t = MaterialTint(mat);
            return (t.r == 255 && t.g == 255 && t.b == 255) ? (Color){200, 200, 200, 255} : t;
        }
    }
}

// Sprite and tint per furniture type (top-down and side views). New types without art yet
// get an existing sprite and a tint, so each still reads as itself.
static int FurnitureSprite(FurnitureType type) {
    switch (type) {
        case FURNITURE_LEAF_PILE:   return SPRITE_grass_tall;
        case FURNITURE_GRASS_PILE:  return SPRITE_grass_tall;
        case FURNITURE_PLANK_BED:   return SPRITE_bed;
        case FURNITURE_CHAIR:       return SPRITE_chair;
        case FURNITURE_TOILET:      return SPRITE_toilet;
        case FURNITURE_TABLE:       return SPRITE_table;
        case FURNITURE_TAP:         return SPRITE_counter;      // placeholder, tinted blue
        case FURNITURE_HEAT_GRATE:  return SPRITE_floor;        // placeholder, tinted grey
        case FURNITURE_FIRE_BARREL: return SPRITE_generic;      // placeholder, tinted orange
        case FURNITURE_SINK:        return SPRITE_counter;      // placeholder, tinted white-blue
        case FURNITURE_DOUBLE_BED:  return SPRITE_bed;          // placeholder, tinted rose
        case FURNITURE_FRIDGE:      return SPRITE_full_block;   // placeholder, tinted pale
        case FURNITURE_DESK:        return SPRITE_table;        // placeholder, tinted dark wood
        case FURNITURE_SHELF:       return SPRITE_upper_half;   // placeholder, tinted brown
        case FURNITURE_SOFA:        return SPRITE_chair;        // placeholder, tinted red
        case FURNITURE_TILL:        return SPRITE_counter;      // placeholder, tinted yellow
        case FURNITURE_BOTTLE_MACHINE: return SPRITE_counter;   // placeholder, tinted green
        case FURNITURE_BATH:        return SPRITE_lower_half;   // placeholder, tinted white-blue
        case FURNITURE_SHOWER:      return SPRITE_tile_border;  // placeholder, tinted light blue
        case FURNITURE_PIT_LATRINE: return SPRITE_toilet;       // placeholder, tinted earth brown
        case FURNITURE_TROUGH:      return SPRITE_lower_half;   // placeholder, tinted wood
        default:                    return SPRITE_generic;
    }
}

static Color FurnitureTint(FurnitureType type) {
    switch (type) {
        case FURNITURE_TAP:         return (Color){150, 200, 255, 255};
        case FURNITURE_HEAT_GRATE:  return (Color){130, 130, 140, 255};
        case FURNITURE_FIRE_BARREL: return (Color){255, 140, 60, 255};
        case FURNITURE_SINK:        return (Color){215, 235, 255, 255};
        case FURNITURE_DOUBLE_BED:  return (Color){240, 170, 190, 255};
        case FURNITURE_FRIDGE:      return (Color){225, 240, 240, 255};
        case FURNITURE_DESK:        return (Color){150, 105, 70, 255};
        case FURNITURE_SHELF:       return (Color){170, 120, 70, 255};
        case FURNITURE_SOFA:        return (Color){200, 70, 70, 255};
        case FURNITURE_TILL:        return (Color){240, 210, 90, 255};
        case FURNITURE_BOTTLE_MACHINE: return (Color){110, 200, 120, 255};
        case FURNITURE_BATH:        return (Color){230, 240, 255, 255};
        case FURNITURE_SHOWER:      return (Color){150, 210, 240, 255};
        case FURNITURE_PIT_LATRINE: return (Color){140, 100, 60, 255};
        case FURNITURE_TROUGH:      return (Color){160, 120, 70, 255};
        default:                    return WHITE;
    }
}

// The bottom bar's small picture before a tool's label (play_hud.c): the sprite of what the tool
// places, where one says something. False: no picture (the label alone).
bool BarToolSprite(InputAction a, int recipe, int* sprite, Color* tint) {
    *tint = WHITE;
    if (recipe >= 0) {
        FurnitureType ft = FURNITURE_NONE;
        switch (recipe) {
            case CONSTRUCTION_LEAF_PILE:      ft = FURNITURE_LEAF_PILE; break;
            case CONSTRUCTION_GRASS_PILE:     ft = FURNITURE_GRASS_PILE; break;
            case CONSTRUCTION_PLANK_BED:      ft = FURNITURE_PLANK_BED; break;
            case CONSTRUCTION_CHAIR:          ft = FURNITURE_CHAIR; break;
            case CONSTRUCTION_TABLE:          ft = FURNITURE_TABLE; break;
            case CONSTRUCTION_PIT_LATRINE:    ft = FURNITURE_PIT_LATRINE; break;
            case CONSTRUCTION_TOILET:         ft = FURNITURE_TOILET; break;
            case CONSTRUCTION_FIRE_BARREL:    ft = FURNITURE_FIRE_BARREL; break;
            case CONSTRUCTION_TROUGH:         ft = FURNITURE_TROUGH; break;
            case CONSTRUCTION_LEVER:          *sprite = SPRITE_lever_on; return true;
            case CONSTRUCTION_PRESSURE_PLATE: *sprite = SPRITE_plate_up; return true;
            default: return false;
        }
        *sprite = FurnitureSprite(ft);
        *tint = FurnitureTint(ft);
        return true;
    }
    switch (a) {
        case ACTION_DRAW_WALL:   case ACTION_WORK_CONSTRUCT: *sprite = SPRITE_wall; return true;
        case ACTION_DRAW_FLOOR:  case ACTION_WORK_FLOOR:     *sprite = SPRITE_floor_wood; return true;
        case ACTION_DRAW_LADDER: case ACTION_WORK_LADDER:    *sprite = SPRITE_ladder; return true;
        case ACTION_DRAW_RAMP:   case ACTION_WORK_RAMP:      *sprite = SPRITE_ramp_n; return true;
        case ACTION_WORK_DOOR:            *sprite = SPRITE_door; return true;
        case ACTION_WORK_FENCE:           *sprite = SPRITE_rail_ew; return true;
        case ACTION_WORK_OPERATE_DOOR:    *sprite = SPRITE_door_open_ew; return true;
        case ACTION_DRAW_STOCKPILE:       *sprite = SPRITE_stockpile; return true;
        case ACTION_DRAW_TRACK:           *sprite = SPRITE_track_ew; return true;
        case ACTION_DRAW_TRAIN:           *sprite = SPRITE_train_loc; return true;
        case ACTION_DRAW_WIDETRACK:       *sprite = SPRITE_wtrack_ew; return true;
        case ACTION_WORK_BELT:            *sprite = SPRITE_belt_ew1; return true;
        case ACTION_WORK_DRAIN:           *sprite = SPRITE_pipe_ew; return true;
        case ACTION_WORK_DRAIN_OUTLET:    *sprite = SPRITE_pipe_stack; return true;
        case ACTION_DRAW_WORKSHOP_STOVE:   case ACTION_WORK_WORKSHOP_STOVE:   *sprite = SPRITE_stove; return true;
        case ACTION_DRAW_WORKSHOP_COUNTER: case ACTION_WORK_WORKSHOP_COUNTER: *sprite = SPRITE_counter; return true;
        case ACTION_DRAW_SOIL_DIRT:       *sprite = SPRITE_full_block; *tint = (Color){125, 90, 60, 255}; return true;   // the dirt sprite reads near black
        case ACTION_DRAW_SOIL_CLAY:       *sprite = SPRITE_clay; return true;
        case ACTION_DRAW_SOIL_GRAVEL:     *sprite = SPRITE_gravel; return true;
        case ACTION_DRAW_SOIL_SAND:       *sprite = SPRITE_sand; return true;
        case ACTION_DRAW_SOIL_PEAT:       *sprite = SPRITE_peat; return true;
        case ACTION_DRAW_SOIL_ROCK:       *sprite = SPRITE_granite; return true;
        case ACTION_WORK_CHOP:            *sprite = SPRITE_tree_leaves_oak; return true;
        case ACTION_WORK_GATHER_SAPLING:
        case ACTION_WORK_PLANT_SAPLING:   *sprite = SPRITE_tree_sapling_oak; return true;
        case ACTION_WORK_GATHER_GRASS:    *sprite = SPRITE_grass_tall; return true;
        case ACTION_WORK_FARM:            *sprite = SPRITE_tilled; return true;
        case ACTION_SANDBOX_GRASS:        *sprite = SPRITE_grass; return true;
        case ACTION_SANDBOX_TREE:         *sprite = SPRITE_tree_sapling_oak; return true;
        case ACTION_SANDBOX_BUSH:         *sprite = SPRITE_bush; return true;
        // Stand-ins from the atlas until these get their own icons (docs/todo/ui/icon-list.md)
        case ACTION_WORK_GATHER_REEDS:    *sprite = SPRITE_grass_taller; return true;
        case ACTION_WORK_CHOP_FELLED:     *sprite = SPRITE_tree_trunk_oak; return true;
        case ACTION_WORK_GATHER_TREE:     *sprite = SPRITE_tree_stick; return true;
        case ACTION_WORK_HARVEST_BERRY:   *sprite = SPRITE_bush; return true;
        case ACTION_WORK_KNAP:            *sprite = SPRITE_loose_rock; return true;
        case ACTION_WORK_DIG_ROOTS:       *sprite = SPRITE_dirt; return true;
        case ACTION_WORK_MINE:            *sprite = SPRITE_loose_rock; *tint = (Color){200, 200, 210, 255}; return true;
        case ACTION_WORK_CHANNEL:         *sprite = SPRITE_ladder_down; return true;
        case ACTION_WORK_DIG_RAMP:        *sprite = SPRITE_ramp_s; return true;
        case ACTION_WORK_CLEAN:           *sprite = SPRITE_finish_messy; return true;
        case ACTION_WORK_EXPLORE:         *sprite = SPRITE_at_sign; return true;
        case ACTION_WORK_GATHER:          *sprite = SPRITE_crate_green; return true;
        case ACTION_DRAW_ROAD:            *sprite = SPRITE_full_block; *tint = (Color){95, 95, 100, 255}; return true;
        case ACTION_SANDBOX_WATER:        *sprite = SPRITE_medium_shade; *tint = (Color){70, 130, 230, 255}; return true;
        case ACTION_SANDBOX_FIRE:         *sprite = SPRITE_medium_shade; *tint = (Color){240, 120, 40, 255}; return true;
        case ACTION_SANDBOX_HEAT:         *sprite = SPRITE_light_shade; *tint = (Color){230, 70, 50, 255}; return true;
        case ACTION_SANDBOX_COLD:         *sprite = SPRITE_light_shade; *tint = (Color){150, 210, 255, 255}; return true;
        case ACTION_SANDBOX_SMOKE:        *sprite = SPRITE_medium_shade; *tint = (Color){120, 120, 120, 255}; return true;
        case ACTION_SANDBOX_STEAM:        *sprite = SPRITE_light_shade; *tint = (Color){235, 235, 235, 255}; return true;
        case ACTION_SANDBOX_LIGHT:        *sprite = SPRITE_middle_dot; *tint = (Color){255, 230, 120, 255}; return true;
        case ACTION_SANDBOX_SCULPT:       *sprite = SPRITE_ramp_n; *tint = (Color){150, 110, 70, 255}; return true;
        case ACTION_SANDBOX_MOVER:        *sprite = SPRITE_head; return true;
        case ACTION_WORK_BLAST:           *sprite = SPRITE_loose_rock; *tint = (Color){230, 80, 60, 255}; return true;
        case ACTION_DRAW_WORKSHOP_CAMPFIRE:    case ACTION_WORK_WORKSHOP_CAMPFIRE:
        case ACTION_DRAW_WORKSHOP_GROUND_FIRE: case ACTION_WORK_WORKSHOP_GROUND_FIRE:
            *sprite = SPRITE_tree_stick; *tint = (Color){240, 130, 50, 255}; return true;
        default: return false;
    }
}

static int MaterialFloorSprite(MaterialType mat) {
    if (IsWoodMaterial(mat)) return SPRITE_floor_wood;
    int sprite = MaterialSprite(mat);
    return sprite ? sprite : SPRITE_floor;
}

static int FinishSprite(SurfaceFinish finish) {
    switch (finish) {
        case FINISH_SMOOTH: return SPRITE_finish_smooth;
        case FINISH_POLISHED: return SPRITE_finish_polished;
        case FINISH_ENGRAVED: return SPRITE_finish_engraved;
        case FINISH_ROUGH:
        default: return SPRITE_finish_rough;
    }
}

static Color FinishOverlayTint(SurfaceFinish finish, Color base) {
    Color tint = base;
    if (finish == FINISH_ROUGH) {
        tint = (Color){30, 30, 30, base.a};  // "kinda black"
    }
    tint.a = (unsigned char)((tint.a * 20) / 100);
    return tint;
}

static void DrawFinishOverlay(Rectangle dest, SurfaceFinish finish, Color tint) {
    int finishSprite = FinishSprite(finish);
    Rectangle finishSrc = SpriteGetRect(finishSprite);
    FastSprite(atlas, finishSrc, dest, FinishOverlayTint(finish, tint));
}

static void DrawSourceMarker(Rectangle dest, float size, Color color) {
    float inset = size * SOURCE_MARKER_INSET;
    Rectangle inner = {dest.x + inset, dest.y + inset, size - inset*2, size - inset*2};
    FastRect(inner, color);
}

static bool ItemUsesBorder(ItemType type) {
    return type == ITEM_DIRT || type == ITEM_CLAY || type == ITEM_GRAVEL ||
           type == ITEM_SAND || type == ITEM_PEAT ||
           type == ITEM_BRICKS || type == ITEM_BLOCKS || type == ITEM_LOG;
}

static Color ItemBorderTint(ItemType type) {
    switch (type) {
        case ITEM_BLOCKS:
        case ITEM_BRICKS:
            return (Color){220, 220, 220, 255};  // processed
        case ITEM_LOG:
            return (Color){70, 55, 40, 255};     // raw wood
        default:
            return (Color){30, 30, 30, 255};     // raw materials
    }
}

// Per-item-type tint override (for items with MAT_NONE that need color)
static Color ItemTypeTint(ItemType type) {
    switch (type) {
        case ITEM_BERRIES:      return (Color){220, 50, 50, 255};   // Red like on the bush
        case ITEM_DRIED_BERRIES: return (Color){140, 40, 60, 255};  // Darker, dried
        case ITEM_WATER:        return (Color){80, 140, 220, 255};  // Blue water
        case ITEM_HERBAL_TEA:   return (Color){80, 180, 80, 255};   // Green tea
        case ITEM_BERRY_JUICE:  return (Color){160, 50, 160, 255};  // Purple juice
        case ITEM_MILK:         return (Color){240, 238, 228, 255}; // Milk white
        default:                return WHITE;
    }
}

static void DrawItemWithBorder(int sprite, Rectangle frameDest, Color tint, Color borderTint) {
    Rectangle borderSrc = SpriteGetRect(SPRITE_tile_border);
    FastSprite(atlas, borderSrc, frameDest, borderTint);

    float inset = frameDest.width * (1.0f / (float)TILE_SIZE);
    Rectangle itemDest = {
        frameDest.x + inset,
        frameDest.y + inset,
        frameDest.width - inset * 2.0f,
        frameDest.height - inset * 2.0f
    };
    Rectangle src = SpriteGetRect(sprite);
    FastSprite(atlas, src, itemDest, tint);
}

static int ItemSpriteForTypeMaterial(ItemType type, uint8_t material) {
    if (type == ITEM_LOG) {
        switch ((MaterialType)material) {
            case MAT_PINE: return SPRITE_tree_trunk_pine;
            case MAT_BIRCH: return SPRITE_tree_trunk_birch;
            case MAT_WILLOW: return SPRITE_tree_trunk_willow;
            case MAT_OAK:
            default: return SPRITE_tree_trunk_oak;
        }
    }
    if (type == ITEM_PLANKS) {
        switch ((MaterialType)material) {
            case MAT_PINE: return SPRITE_tree_planks_pine;
            case MAT_BIRCH: return SPRITE_tree_planks_birch;
            case MAT_WILLOW: return SPRITE_tree_planks_willow;
            case MAT_OAK:
            default: return SPRITE_tree_planks_oak;
        }
    }
    if (type == ITEM_BLOCKS) {
        return MaterialFloorSprite((MaterialType)material);
    }
    if (type == ITEM_SAPLING) {
        switch ((MaterialType)material) {
            case MAT_PINE: return SPRITE_tree_sapling_pine;
            case MAT_BIRCH: return SPRITE_tree_sapling_birch;
            case MAT_WILLOW: return SPRITE_tree_sapling_willow;
            case MAT_OAK:
            default: return SPRITE_tree_sapling_oak;
        }
    }
    if (type == ITEM_LEAVES) {
        switch ((MaterialType)material) {
            case MAT_PINE: return SPRITE_tree_leaves_pine;
            case MAT_BIRCH: return SPRITE_tree_leaves_birch;
            case MAT_WILLOW: return SPRITE_tree_leaves_willow;
            case MAT_OAK:
            default: return SPRITE_tree_leaves_oak;
        }
    }
    if (type == ITEM_BARK) {
        switch ((MaterialType)material) {
            case MAT_PINE: return SPRITE_tree_bark_pine;
            case MAT_BIRCH: return SPRITE_tree_bark_birch;
            case MAT_WILLOW: return SPRITE_tree_bark_willow;
            case MAT_OAK:
            default: return SPRITE_tree_bark_oak;
        }
    }
    if (type == ITEM_STRIPPED_LOG) {
        switch ((MaterialType)material) {
            case MAT_PINE: return SPRITE_tree_stripped_log_pine;
            case MAT_BIRCH: return SPRITE_tree_stripped_log_birch;
            case MAT_WILLOW: return SPRITE_tree_stripped_log_willow;
            case MAT_OAK:
            default: return SPRITE_tree_stripped_log_oak;
        }
    }
    return ItemSprite(type);
}

static void DrawInsetSprite(int sprite, Rectangle dest, float inset, Color tint) {
    if (sprite < 0) return;
    float insetW = dest.width - inset * 2.0f;
    float insetH = dest.height - inset * 2.0f;
    if (insetW <= 0 || insetH <= 0) return;
    Rectangle src = SpriteGetRect(sprite);
    Rectangle insetDest = { dest.x + inset, dest.y + inset, insetW, insetH };
    FastSprite(atlas, src, insetDest, tint);
}

static int PlankSpriteForMaterial(MaterialType mat) {
    switch (mat) {
        case MAT_PINE:   return SPRITE_tree_planks_pine;
        case MAT_BIRCH:  return SPRITE_tree_planks_birch;
        case MAT_WILLOW: return SPRITE_tree_planks_willow;
        case MAT_OAK:
        default:         return SPRITE_tree_planks_oak;
    }
}

// A railing joins its railing neighbours: one rail-* tile per N/E/S/W mask (corners,
// T-junctions, cross). With no railing neighbour it joins the walls it butts against.
// A dead end draws straight; a lone railing draws east-west.
static bool RailingLinksTo(int x, int y, int z, bool walls) {
    if (x < 0 || y < 0 || x >= gridWidth || y >= gridHeight) return false;
    CellType c = GRID(x, y, z);
    return walls ? CellBlocksMovement(c) && c != CELL_RAILING : c == CELL_RAILING || c == CELL_GATE;
}

static int RailingSpriteAt(int x, int y, int z) {
    static const int railSprites[16] = {   // bit 1 N, 2 E, 4 S, 8 W
        [0]  = SPRITE_rail_ew,   [1]  = SPRITE_rail_ns,   [2]  = SPRITE_rail_ew,   [3]  = SPRITE_rail_ne,
        [4]  = SPRITE_rail_ns,   [5]  = SPRITE_rail_ns,   [6]  = SPRITE_rail_es,   [7]  = SPRITE_rail_nes,
        [8]  = SPRITE_rail_ew,   [9]  = SPRITE_rail_nw,   [10] = SPRITE_rail_ew,   [11] = SPRITE_rail_new,
        [12] = SPRITE_rail_sw,   [13] = SPRITE_rail_nsw,  [14] = SPRITE_rail_esw,  [15] = SPRITE_rail_nesw,
    };
    int mask = 0;
    for (int walls = 0; walls < 2 && mask == 0; walls++) {
        mask = (RailingLinksTo(x, y - 1, z, walls) ? 1 : 0) | (RailingLinksTo(x + 1, y, z, walls) ? 2 : 0)
             | (RailingLinksTo(x, y + 1, z, walls) ? 4 : 0) | (RailingLinksTo(x - 1, y, z, walls) ? 8 : 0);
    }
    return railSprites[mask];
}

// A gate is a gap in the railing (or wall) line with a bar across it: the straight rail piece
// turned crosswise (a north-south line gets rail-ew), tinted warmer than its railing.
static int GateSpriteAt(int x, int y, int z) {
    bool w = RailingLinksTo(x - 1, y, z, false) || RailingLinksTo(x - 1, y, z, true);
    bool e = RailingLinksTo(x + 1, y, z, false) || RailingLinksTo(x + 1, y, z, true);
    bool n = RailingLinksTo(x, y - 1, z, false) || RailingLinksTo(x, y - 1, z, true);
    bool s = RailingLinksTo(x, y + 1, z, false) || RailingLinksTo(x, y + 1, z, true);
    if (w && e) return SPRITE_rail_ns;
    return (n || s) ? SPRITE_rail_ew : SPRITE_rail_ns;
}

// A door turns to fit the wall it sits in, named after the walls it hangs between: walls north
// and south (a vertical wall line) draw door-ns, walls west and east door-ew. No wall: the plain door.
static bool DoorWallAt(int x, int y, int z) {
    if (x < 0 || y < 0 || x >= gridWidth || y >= gridHeight) return false;
    CellType c = GRID(x, y, z);
    return CellBlocksMovement(c) || CellIsDoor(c);
}

static int DoorSpriteAt(int x, int y, int z) {
    bool open = GRID(x, y, z) == CELL_DOOR_OPEN;
    int spriteNS = open ? SPRITE_door_open_ns : SPRITE_door_ns;
    int spriteEW = open ? SPRITE_door_open_ew : SPRITE_door_ew;
    bool we = DoorWallAt(x - 1, y, z) && DoorWallAt(x + 1, y, z);
    bool ns = DoorWallAt(x, y - 1, z) && DoorWallAt(x, y + 1, z);
    if (ns && !we) return spriteNS;
    if (we && !ns) return spriteEW;
    if (DoorWallAt(x, y - 1, z) || DoorWallAt(x, y + 1, z)) return spriteNS;
    if (DoorWallAt(x - 1, y, z) || DoorWallAt(x + 1, y, z)) return spriteEW;
    return open ? SPRITE_door_open_ns : SPRITE_door;
}

static int GetWallSpriteAt(int x, int y, int z, CellType cell) {
    if (cell == CELL_PLATFORM) return SPRITE_dark_shade;
    if (CellIsDoor(cell)) return DoorSpriteAt(x, y, z);
    if (cell == CELL_RAILING) return RailingSpriteAt(x, y, z);   // never a material's wall sprite
    if (cell == CELL_GATE) return GateSpriteAt(x, y, z);
    if (cell == CELL_TRACK) return GetTrackSpriteAt(x, y, z);
    MaterialType mat = GetWallMaterial(x, y, z);
    if (cell == CELL_WALL && GetWallSourceItem(x, y, z) == ITEM_PLANKS) {
        return PlankSpriteForMaterial(mat);
    }
    return GetSpriteForCellMat(cell, mat);
}

static int GetFloorSpriteAt(int x, int y, int z) {
    MaterialType mat = GetFloorMaterial(x, y, z);
    if (GetFloorSourceItem(x, y, z) == ITEM_PLANKS) {
        return PlankSpriteForMaterial(mat);
    }
    return MaterialFloorSprite(mat);
}

// Helper: get depth tint for a given z-level relative to view
static Color GetDepthTint(int itemZ, int viewZ) {
    static const Color depthTints[] = {
        {255, 255, 255, 255},  // index 0: z-1 (no tint)
        {235, 225, 215, 255},  // index 1: z-2
        {220, 205, 190, 255},  // index 2: z-3
        {200, 180, 160, 255},  // index 3: z-4
        {180, 155, 130, 255},  // index 4: z-5
        {160, 130, 100, 255},  // index 5: z-6
        {140, 110, 80, 255},   // index 6: z-7
        {110, 85, 60, 255},    // index 7: z-8
        {80, 60, 40, 255}      // index 8: z-9
    };
    int depthIndex = viewZ - itemZ - 1;
    if (depthIndex >= 0 && depthIndex < MAX_VISIBLE_DEPTH) {
        return depthTints[depthIndex];
    }
    return WHITE;
}

// Helper: get depth tint with floor darkening pre-applied (avoids separate FloorDarkenTint call)
static Color GetDepthTintDarkened(int itemZ, int viewZ) {
    static const Color depthTintsDarkened[] = {
        {191, 191, 191, 255},  // index 0: z-1 (WHITE * 75%)
        {176, 168, 161, 255},  // index 1: z-2
        {165, 153, 142, 255},  // index 2: z-3
        {150, 135, 120, 255},  // index 3: z-4
        {135, 116,  97, 255},  // index 4: z-5
        {120,  97,  75, 255},  // index 5: z-6
        {105,  82,  60, 255},  // index 6: z-7
        { 82,  63,  45, 255},  // index 7: z-8
        { 60,  45,  30, 255}   // index 8: z-9
    };
    int depthIndex = viewZ - itemZ - 1;
    if (depthIndex >= 0 && depthIndex < MAX_VISIBLE_DEPTH) {
        return depthTintsDarkened[depthIndex];
    }
    return WHITE;
}

// Helper: check if a cell at (x, y, cellZ) is visible from viewZ. Callers pass the level above
// the thing (thingZ + 1). A floor or solid cell at the viewed level itself covers it too: a roof
// (a floor at viewZ) hides the residents and furniture under it.
static bool IsCellVisibleFromAbove(int x, int y, int cellZ, int viewZ) {
    if (x < 0 || x >= gridWidth || y < 0 || y >= gridHeight) return false;
    if (cellZ < 0) cellZ = 0;
    if (viewZ > gridDepth - 1) viewZ = gridDepth - 1;
    for (int zCheck = cellZ; zCheck <= viewZ; zCheck++) {
        if (CellIsSolid(GRID(x, y, zCheck)) || HAS_FLOOR(x, y, zCheck)) {
            return false;
        }
    }
    return true;
}

// Per-column visibility for the deeper-level passes, built once per frame by DrawCellGrid.
// A cell at level zd is visible from viewZ iff no solid cell or floor lies in zd+1..viewZ-1
// (IsCellVisibleFromAbove), i.e. iff zd >= the highest such blocker. Each pass asks for
// levels down to viewZ - MAX_VISIBLE_DEPTH only, so the scan stops there. Two answers per
// column: blockers up to viewZ - 1 (passes that ask IsCellVisibleFromAbove(.., viewZ)) and up
// to viewZ (those that ask (.., viewZ + 1)). -1 = none: every level is visible.
static int8_t* visTopBelow;      // highest blocker in [viewZ - MAX_VISIBLE_DEPTH, viewZ - 1]
static int8_t* visTopAt;         // same, including viewZ
static int visCap, visMinX, visMinY, visW, visH, visZ = -1;

static inline bool IsVisBlocker(int x, int y, int z) {
    return CellIsSolid(GRID(x, y, z)) || HAS_FLOOR(x, y, z);
}

static void VisBuild(int minX, int minY, int maxX, int maxY, int z) {
    int w = maxX - minX, h = maxY - minY;
    if (w <= 0 || h <= 0) { visZ = -1; return; }
    if (w * h > visCap) {
        free(visTopBelow); free(visTopAt);
        visCap = w * h;
        visTopBelow = malloc((size_t)visCap);
        visTopAt = malloc((size_t)visCap);
        if (!visTopBelow || !visTopAt) { visCap = 0; visZ = -1; return; }
    }
    int lowest = z - MAX_VISIBLE_DEPTH;
    if (lowest < 0) lowest = 0;
    for (int y = minY; y < maxY; y++)
        for (int x = minX; x < maxX; x++) {
            int b = -1;
            for (int zc = z - 1; zc >= lowest; zc--)
                if (IsVisBlocker(x, y, zc)) { b = zc; break; }
            int i = (y - minY) * w + (x - minX);
            visTopBelow[i] = (int8_t)b;
            visTopAt[i] = (int8_t)(IsVisBlocker(x, y, z) ? z : b);
        }
    visMinX = minX; visMinY = minY; visW = w; visH = h; visZ = z;
}

// Lowest level zd >= zStart whose cell at (x, y) is visible from viewZ (aboveView: from
// viewZ + 1, i.e. viewZ itself may block). The cache must match the view (DrawCellGrid).
static int VisLowest(int x, int y, int zStart, bool aboveView) {
    int t;
    if (visZ == currentViewZ && x >= visMinX && y >= visMinY && x < visMinX + visW && y < visMinY + visH) {
        int i = (y - visMinY) * visW + (x - visMinX);
        t = aboveView ? visTopAt[i] : visTopBelow[i];
    } else {   // outside the cached view: compute directly
        int v = aboveView ? currentViewZ : currentViewZ - 1, lowest = currentViewZ - MAX_VISIBLE_DEPTH;
        t = -1;
        for (int zc = v; zc >= lowest && zc >= 0; zc--)
            if (IsVisBlocker(x, y, zc)) { t = zc; break; }
    }
    return t > zStart ? t : zStart;
}

// Draw deeper levels (z-9 through z-2) with earthy brown depth tint
static void DrawDeeperLevelCells(float size, int z, int minX, int minY, int maxX, int maxY, Color skyColor) {
    // Per column, only the levels that can be visible (VisLowest), bottom up: cells of
    // different columns never overlap, so the image is the same as level by level
    int zStart = z - MAX_VISIBLE_DEPTH < 0 ? 0 : z - MAX_VISIBLE_DEPTH;
    for (int y = minY; y < maxY; y++) {
        for (int x = minX; x < maxX; x++) {
            for (int zDepth = VisLowest(x, y, zStart, false); zDepth <= z - 2; zDepth++) {
                Rectangle dest = {offset.x + x * size, offset.y + y * size, size, size};

                // Wall tops
                CellType cellAtDepth = GRID(x, y, zDepth);
                if (cellAtDepth != CELL_AIR) {
                    {
                        int sprite = GetWallSpriteAt(x, y, zDepth, cellAtDepth);
                        Rectangle src = SpriteGetRect(sprite);
                        Color lightTint = GetLightColor(x, y, zDepth + 1, skyColor);
                        Color tint = MultiplyColor(GetDepthTintDarkened(zDepth, z), lightTint);
                        if ((cellAtDepth == CELL_WALL && !IsWallNatural(x, y, zDepth)) || CellIsDoor(cellAtDepth) || cellAtDepth == CELL_WINDOW) {
                            tint = MultiplyColor(tint, MaterialTint(GetWallMaterial(x, y, zDepth)));
                        }
                        if (CellIsRamp(cellAtDepth)) {
                            MaterialType rampMat = GetWallMaterial(x, y, zDepth);
                            if (rampMat != MAT_NONE) {
                                tint = MultiplyColor(tint, MaterialTint(rampMat));
                            }
                            tint.a = RAMP_OVERLAY_ALPHA;
                        }
                        FastSprite(atlas, src, dest, tint);

                        if (cellAtDepth == CELL_WALL) {
                            DrawFinishOverlay(dest, (SurfaceFinish)GetWallFinish(x, y, zDepth), tint);
                        }
                    }
                }

                // Constructed floors (rendered after walls, visibility checked from above the floor)
                if (HAS_FLOOR(x, y, zDepth)) {
                    MaterialType mat = GetFloorMaterial(x, y, zDepth);
                    int floorSprite = GetFloorSpriteAt(x, y, zDepth);
                    Color lightTint = GetLightColor(x, y, zDepth, skyColor);
                    Color tint = MultiplyColor(GetDepthTintDarkened(zDepth, z), lightTint);
                    tint = MultiplyColor(tint, MaterialTint(mat));
                    DrawInsetSprite(floorSprite, dest, 0.0f, tint);

                    DrawFinishOverlay(dest, (SurfaceFinish)GetFloorFinish(x, y, zDepth), tint);
                }
            }
        }
    }
}

// Draw the ground level: z-1 floor (what you're standing ON) or bedrock at z=0
static void DrawGroundLevel(float size, int z, int minX, int minY, int maxX, int maxY, Color skyColor) {
    if (z > 0) {
        int zBelow = z - 1;
        for (int y = minY; y < maxY; y++) {
            for (int x = minX; x < maxX; x++) {
                CellType cellBelow = GRID(x, y, zBelow);
                CellType cellHere = GRID(x, y, z);

                // Draw floor from below if the cell below is solid and current is air/walkable
                if (CellIsSolid(cellBelow) && !IsCutawayWall(cellHere)) {   // a railing shows the ground round it
                    Rectangle dest = {offset.x + x * size, offset.y + y * size, size, size};
                    int sprite = GetWallSpriteAt(x, y, zBelow, cellBelow);
                    Rectangle src = SpriteGetRect(sprite);
                    // Wall tops - lit by the air above (z), where torches sit
                    Color lightTint = GetLightColor(x, y, z, skyColor);
                    Color tint = MultiplyColor(FloorDarkenTint(WHITE), lightTint);
                    FastSprite(atlas, src, dest, tint);

                    // Apply finish overlay to z-1 floor (same as deeper levels)
                    if (cellBelow == CELL_WALL) {
                        DrawFinishOverlay(dest, (SurfaceFinish)GetWallFinish(x, y, zBelow), tint);
                    }
                }
                // Draw non-solid visible cells at z-1 (ramps, ladders, felled trees, saplings)
                else if (cellBelow != CELL_AIR && !CellIsSolid(cellBelow) && !IsCutawayWall(cellHere)) {
                    Rectangle dest = {offset.x + x * size, offset.y + y * size, size, size};
                    int sprite = GetWallSpriteAt(x, y, zBelow, cellBelow);
                    Rectangle src = SpriteGetRect(sprite);
                    Color lightTint = GetLightColor(x, y, z, skyColor);
                    Color tint = MultiplyColor(FloorDarkenTint(WHITE), lightTint);
                    if (CellIsRamp(cellBelow)) {
                        MaterialType rampMat = GetWallMaterial(x, y, zBelow);
                        if (rampMat != MAT_NONE) {
                            tint = MultiplyColor(tint, MaterialTint(rampMat));
                        }
                        tint.a = RAMP_OVERLAY_ALPHA;
                    }
                    FastSprite(atlas, src, dest, tint);
                }

                // Constructed floors at z-1
                if (HAS_FLOOR(x, y, zBelow)) {
                    Rectangle dest = {offset.x + x * size, offset.y + y * size, size, size};
                    MaterialType mat = GetFloorMaterial(x, y, zBelow);
                    int floorSprite = GetFloorSpriteAt(x, y, zBelow);
                    Color lightTint = GetLightColor(x, y, zBelow, skyColor);
                    Color tint = MultiplyColor(FloorDarkenTint(MaterialTint(mat)), lightTint);
                    DrawInsetSprite(floorSprite, dest, 0.0f, tint);

                    DrawFinishOverlay(dest, (SurfaceFinish)GetFloorFinish(x, y, zBelow), tint);
                }
            }
        }
    } else {
        // z=0: draw bedrock for air cells (implicit bedrock at z=-1)
        for (int y = minY; y < maxY; y++) {
            for (int x = minX; x < maxX; x++) {
                CellType cellHere = GRID(x, y, z);
                if (cellHere == CELL_AIR) {
                    Rectangle dest = {offset.x + x * size, offset.y + y * size, size, size};
                    Rectangle src = SpriteGetRect(SPRITE_bedrock);
                    Color lightTint = GetLightColor(x, y, z, skyColor);
                    FastSprite(atlas, src, dest, MultiplyColor(FloorDarkenTint(WHITE), lightTint));
                }
            }
        }
    }
}

static void DrawCellGrid(void) {
    float size = CELL_SIZE * zoom;
    int z = currentViewZ;
    Color skyColor = (forceDaylight ? WHITE : GetSkyColorForTime(timeOfDay));

    int minX, minY, maxX, maxY;
    GetVisibleCellRange(size, &minX, &minY, &maxX, &maxY);

    VisBuild(minX, minY, maxX, maxY, z);   // for this frame's deeper-level passes
    DrawDeeperLevelCells(size, z, minX, minY, maxX, maxY, skyColor);
    DrawGroundLevel(size, z, minX, minY, maxX, maxY, skyColor);

    // Draw constructed floors (HAS_FLOOR flag - for balconies/bridges over empty space)
    for (int y = minY; y < maxY; y++) {
        for (int x = minX; x < maxX; x++) {
            if (HAS_FLOOR(x, y, z)) {
                Rectangle dest = {offset.x + x * size, offset.y + y * size, size, size};
                MaterialType mat = GetFloorMaterial(x, y, z);
                int sprite = GetFloorSpriteAt(x, y, z);
                Color lightTint = GetLightColor(x, y, z, skyColor);
                Color tint = MultiplyColor(FloorDarkenTint(MaterialTint(mat)), lightTint);
                DrawInsetSprite(sprite, dest, 0.0f, tint);

                DrawFinishOverlay(dest, (SurfaceFinish)GetFloorFinish(x, y, z), WHITE);

                // Floor dirt overlay (tracked-in dirt from natural terrain)
                {
                    uint8_t dirt = FLOOR_DIRT(x, y, z);
                    if (dirt >= DIRT_VISIBLE_THRESHOLD) {
                        Rectangle dirtSrc = SpriteGetRect(SPRITE_finish_messy);
                        float t = (float)(dirt - DIRT_VISIBLE_THRESHOLD)
                                / (float)(DIRT_MAX - DIRT_VISIBLE_THRESHOLD);
                        unsigned char alpha = (unsigned char)(t * 128);  // Max 50% opacity
                        Color dirtTint = {80, 60, 40, alpha};
                        FastSprite(atlas, dirtSrc, dest, dirtTint);
                    }
                }

            }
        }
    }

    // Draw farm overlays (tilled soil + weeds) — independent of HAS_FLOOR
    for (int y = minY; y < maxY; y++) {
        for (int x = minX; x < maxX; x++) {
            if (z == 0) continue;  // No farming at z=0
            if (!SparseLayerHasBlock(&farmLayer, x, y)) continue;   // no farm cells in this chunk
            const FarmCell* fc = &FARM(x, y, z);
            if (fc->tilled) {
                Rectangle dest = {offset.x + x * size, offset.y + y * size, size, size};
                // Tilled soil overlay — tinted by soil material
                Rectangle tillSrc = SpriteGetRect(SPRITE_tilled);
                MaterialType soilMat = GetWallMaterial(x, y, z - 1);
                Color tillTint = MaterialTint(soilMat);
                tillTint.a = 180;
                FastSprite(atlas, tillSrc, dest, tillTint);

                // Weed overlay if weedy
                if (fc->weedLevel > WEED_THRESHOLD) {
                    Rectangle weedSrc = SpriteGetRect(SPRITE_weedy);
                    float wt = (float)(fc->weedLevel - WEED_THRESHOLD) / (float)(255 - WEED_THRESHOLD);
                    unsigned char weedAlpha = (unsigned char)(60 + wt * 140);
                    Color weedTint = {60, 120, 40, weedAlpha};
                    FastSprite(atlas, weedSrc, dest, weedTint);
                }

                // Crop overlay by growth stage
                if (fc->cropType != CROP_NONE && fc->growthStage > CROP_STAGE_BARE) {
                    int cropSprite = SPRITE_small_triangle;  // default sprout
                    switch (fc->growthStage) {
                        case CROP_STAGE_SPROUTED: cropSprite = SPRITE_small_triangle; break;
                        case CROP_STAGE_GROWING:  cropSprite = SPRITE_grass; break;
                        case CROP_STAGE_MATURE:   cropSprite = SPRITE_grass_tall; break;
                        case CROP_STAGE_RIPE:     cropSprite = SPRITE_grass_taller; break;
                        default: break;
                    }
                    // Tint by crop type: wheat=golden, lentils=dark green, flax=pale blue
                    Color cropTint = {200, 200, 100, 200};  // wheat default
                    switch ((CropType)fc->cropType) {
                        case CROP_WHEAT:   cropTint = (Color){220, 190, 80, 200}; break;
                        case CROP_LENTILS: cropTint = (Color){60, 140, 60, 200}; break;
                        case CROP_FLAX:    cropTint = (Color){140, 180, 220, 200}; break;
                        case CROP_SUGAR_BEET: cropTint = (Color){120, 170, 90, 200}; break;
                        default: break;
                    }
                    // Too dry or too wet for a while (stress): toward withered brown
                    if (fc->stress >= CROP_STRESS_SHOWS) {
                        float t = (float)fc->stress / (float)CROP_STRESS_DEATH;
                        if (t > 1.0f) t = 1.0f;
                        cropTint.r = (unsigned char)(cropTint.r + (150 - cropTint.r) * t);
                        cropTint.g = (unsigned char)(cropTint.g + (110 - cropTint.g) * t);
                        cropTint.b = (unsigned char)(cropTint.b + (60 - cropTint.b) * t);
                    }
                    // Frost damage: white-ish tint overlay
                    if (fc->frostDamaged) {
                        cropTint.r = (cropTint.r + 255) / 2;
                        cropTint.g = (cropTint.g + 255) / 2;
                        cropTint.b = (cropTint.b + 255) / 2;
                        cropTint.a = 120;
                    }
                    Rectangle cropSrc = SpriteGetRect(cropSprite);
                    FastSprite(atlas, cropSrc, dest, cropTint);
                }
            }
        }
    }

    // Draw current layer (walls, ladders, etc. - things that block or occupy the space)
    // Ramps are drawn with 50% opacity so grass shows through
    for (int y = minY; y < maxY; y++) {
        for (int x = minX; x < maxX; x++) {
            CellType cell = GRID(x, y, z);
            // Skip air - floor was already drawn from z-1 or HAS_FLOOR
            if (cell == CELL_AIR) continue;
            Rectangle dest = {offset.x + x * size, offset.y + y * size, size, size};
            int sprite = GetWallSpriteAt(x, y, z, cell);
            Rectangle src = SpriteGetRect(sprite);
            Color lightTint = CellIsDoor(cell) ? DoorLightColor(x, y, z, skyColor) : GetLightColor(x, y, z, skyColor);
            Color tint = lightTint;
            if ((cell == CELL_WALL && !IsWallNatural(x, y, z)) || CellIsDoor(cell) || cell == CELL_WINDOW) {
                tint = MultiplyColor(tint, MaterialTint(GetWallMaterial(x, y, z)));
            }
            if (cell == CELL_RAILING) tint = MultiplyColor(tint, RailingTint(GetWallMaterial(x, y, z)));
            if (cell == CELL_GATE) tint = MultiplyColor(MultiplyColor(tint, RailingTint(GetWallMaterial(x, y, z))),
                                                        (Color){235, 190, 120, 255});   // warmer than its railing
            if (cell == CELL_DOOR_LOCKED) tint = MultiplyColor(tint, (Color){150, 135, 135, 255});   // until a door-locked sprite
            if (CellIsRamp(cell)) {
                MaterialType rampMat = GetWallMaterial(x, y, z);
                if (rampMat != MAT_NONE) {
                    tint = MultiplyColor(tint, MaterialTint(rampMat));
                }
                tint.a = RAMP_OVERLAY_ALPHA;
            }
            FastSprite(atlas, src, dest, tint);

            if (cell == CELL_WALL) {
                DrawFinishOverlay(dest, (SurfaceFinish)GetWallFinish(x, y, z), tint);
            }
        }
    }

    // Draw wall cutaway effect - dark top with real wall texture visible at edges
    // This shows you're looking at the "cut" top of walls at eye level
    {
        // Scale cutaway darkness with sky brightness so it's always darker than surroundings
        float skyBright = (skyColor.r + skyColor.g + skyColor.b) / (3.0f * 255.0f);
        unsigned char cr = (unsigned char)(30.0f * skyBright);
        unsigned char cg = (unsigned char)(30.0f * skyBright);
        unsigned char cb = (unsigned char)(35.0f * skyBright);
        Color cutawayColor = (Color){cr, cg, cb, 255};
        float edgeWidth = size * 0.2f;  // 20% of cell size - wall texture visible at edges

        for (int y = minY; y < maxY; y++) {
            for (int x = minX; x < maxX; x++) {
                CellType cell = GRID(x, y, z);
                if (!IsCutawayWall(cell)) continue;  // Only walls

                float px = offset.x + x * size;
                float py = offset.y + y * size;

                // Check which sides border non-walls (those show the wall edge)
                bool wallNorth = (y > 0) && CutawayJoins(GRID(x, y-1, z));
                bool wallSouth = (y < gridHeight-1) && CutawayJoins(GRID(x, y+1, z));
                bool wallWest = (x > 0) && CutawayJoins(GRID(x-1, y, z));
                bool wallEast = (x < gridWidth-1) && CutawayJoins(GRID(x+1, y, z));

                // Calculate inset for dark fill - leave edge visible where no adjacent wall
                float insetN = wallNorth ? 0 : edgeWidth;
                float insetS = wallSouth ? 0 : edgeWidth;
                float insetW = wallWest ? 0 : edgeWidth;
                float insetE = wallEast ? 0 : edgeWidth;

                // Draw dark fill inset from edges (wall texture already drawn shows through at edges)
                // Add 1 pixel overlap to avoid gaps between adjacent tiles
                float overlap = 1.0f;
                float fillX = px + insetW;
                float fillY = py + insetN;
                float fillW = size - insetW - insetE + (wallEast ? overlap : 0);
                float fillH = size - insetN - insetS + (wallSouth ? overlap : 0);

                if (fillW > 0 && fillH > 0) {   // = DrawRectangle(int x, y, w, h)
                    FastRect((Rectangle){(float)(int)fillX, (float)(int)fillY, (float)(int)(fillW + 0.5f), (float)(int)(fillH + 0.5f)}, cutawayColor);
                }
            }
        }
    }
}

// Draw fog of war overlay — black rectangles over unexplored cells (survival mode only)
void DrawFogOfWar(void);
void DrawFogOfWar(void) {
    if (gameMode != GAME_MODE_SURVIVAL) return;

    float size = CELL_SIZE * zoom;
    int z = currentViewZ;

    int minX, minY, maxX, maxY;
    GetVisibleCellRange(size, &minX, &minY, &maxX, &maxY);

    // Cover all visible depths with fog where unexplored
    int zStart = z - MAX_VISIBLE_DEPTH;
    if (zStart < 0) zStart = 0;

    for (int y = minY; y < maxY; y++) {
        for (int x = minX; x < maxX; x++) {
            if (!IsExplored(x, y, z)) {
                Rectangle dest = {offset.x + x * size, offset.y + y * size, size, size};
                // Frontier cell (adjacent to explored) gets semi-transparent fog
                // Use raw grid check — IsExplored returns true for OOB, which
                // would make map edges always appear as frontier
                bool frontier = (x > 0 && EXPLORED(x-1, y, z)) ||
                                (x < gridWidth-1 && EXPLORED(x+1, y, z)) ||
                                (y > 0 && EXPLORED(x, y-1, z)) ||
                                (y < gridHeight-1 && EXPLORED(x, y+1, z));
                FastRect(dest, frontier ? (Color){0, 0, 0, 180} : BLACK);
            }
        }
    }
}

// Draw ramps as a late pass — after grass, mud, snow, clouds so they're always visible
// Covers all visible depths (same range as DrawDeeperLevelCells + ground + current)
void DrawRampOverlay(void);
void DrawRampOverlay(void) {
    float size = CELL_SIZE * zoom;
    int z = currentViewZ;
    Color skyColor = (forceDaylight ? WHITE : GetSkyColorForTime(timeOfDay));

    int minX, minY, maxX, maxY;
    GetVisibleCellRange(size, &minX, &minY, &maxX, &maxY);

    // Draw ramps at all visible depths: z-MAX_VISIBLE_DEPTH through z
    int zStart = z - MAX_VISIBLE_DEPTH;
    if (zStart < 0) zStart = 0;

    // Per column from the lowest visible level (z-1 and z are always visible)
    for (int y = minY; y < maxY; y++) {
        for (int x = minX; x < maxX; x++) {
            for (int zd = VisLowest(x, y, zStart, false); zd <= z; zd++) {
                CellType cell = GRID(x, y, zd);
                if (!CellIsRamp(cell)) continue;

                Rectangle dest = {offset.x + x * size, offset.y + y * size, size, size};
                int sprite = GetWallSpriteAt(x, y, zd, cell);
                Rectangle src = SpriteGetRect(sprite);

                // Tinting: match what DrawDeeperLevelCells / DrawGroundLevel / DrawCurrentLayer do
                Color lightTint = GetLightColor(x, y, zd + 1, skyColor);
                Color tint;
                if (zd <= z - 2) {
                    // Deeper level: depth tint
                    tint = MultiplyColor(GetDepthTintDarkened(zd, z), lightTint);
                } else if (zd == z - 1) {
                    // Ground level: floor darken
                    tint = MultiplyColor(FloorDarkenTint(WHITE), lightTint);
                } else {
                    // Current z: just light
                    tint = lightTint;
                }

                MaterialType rampMat = GetWallMaterial(x, y, zd);
                if (rampMat != MAT_NONE) {
                    tint = MultiplyColor(tint, MaterialTint(rampMat));
                }
                tint.a = RAMP_OVERLAY_ALPHA;
                FastSprite(atlas, src, dest, tint);
            }
        }
    }
}

// Grass is drawn quiet (ground ranks lowest in what the eye should notice): a muted ground
// colour under the blades, blades faded toward it by grassContrast. The ground colour tells the
// soil's moisture (olive when dry, deeper green when moist; the dry / mud veils of DrawMud go on
// top) and, faintly, the soil under it: more of it the shorter the grass.
// Trampled grass keeps the bare soil but fades its few blades the same way.
static Color GrassGroundColor(int x, int y, int zSoil, int sprite) {
    // moisture: dry olive .. normal .. moist deep green
    static const float DRY[3] = {58, 66, 48}, NORMAL[3] = {38, 66, 56}, MOIST[3] = {30, 70, 52};
    int m = MOISTURE_BASELINE;
    if (soilMoistureEnabled && SoilMoistureReady()) m = MOISTURE(x, y, zSoil);
    float g[3];
    for (int i = 0; i < 3; i++) {
        if (m < MOISTURE_BASELINE) {
            float t = (float)(MOISTURE_BASELINE - m) / MOISTURE_BASELINE;
            g[i] = NORMAL[i] + t * (DRY[i] - NORMAL[i]);
        } else {
            float t = (float)(m - MOISTURE_BASELINE) / (MOISTURE_WET - MOISTURE_BASELINE);
            if (t > 1.0f) t = 1.0f;
            g[i] = NORMAL[i] + t * (MOIST[i] - NORMAL[i]);
        }
    }
    // the soil showing through: a hint under tall grass, more under short grass
    Color hint = soilMixDefs[SoilMixOrDefault(x, y, zSoil)].hint;   // soil_mix.c
    float soil[3] = {hint.r, hint.g, hint.b};
    float show = (sprite == SPRITE_grass) ? 0.35f : (sprite == SPRITE_grass_tall) ? 0.2f : 0.12f;
    Color c = {0, 0, 0, 255};
    c.r = (unsigned char)(g[0] + show * (soil[0] - g[0]));
    c.g = (unsigned char)(g[1] + show * (soil[1] - g[1]));
    c.b = (unsigned char)(g[2] + show * (soil[2] - g[2]));
    return c;
}

static void DrawGrassSprite(int sprite, Rectangle dest, Color tint, int x, int y, int zSoil) {
    static const float BLADE[3] = {55, 148, 110};   // grass sprites' blade colour
    float c = grassContrast;
    if (c >= 1.0f) { FastSprite(atlas, SpriteGetRect(sprite), dest, tint); return; }
    if (c < 0.0f) c = 0.0f;
    bool trampled = (sprite == SPRITE_grass_trampled);
    float ground[3] = {40, 40, 40};   // trampled: blades fade toward a dark bare-soil grey
    if (!trampled) {
        Color g = GrassGroundColor(x, y, zSoil, sprite);
        ground[0] = g.r; ground[1] = g.g; ground[2] = g.b;
        FastRect(dest, MultiplyColor(tint, g));
    }
    // multiplier k so blade*k = lerp(ground, blade, c)
    unsigned char k[3];
    for (int i = 0; i < 3; i++) {
        float target = ground[i] + c * (BLADE[i] - ground[i]);
        float mk = target / BLADE[i] * 255.0f;
        k[i] = (unsigned char)(mk > 255.0f ? 255.0f : mk);
    }
    FastSprite(atlas, SpriteGetRect(sprite), dest, MultiplyColor(tint, (Color){k[0], k[1], k[2], 255}));
}

static void DrawGrassOverlay(void) {
    float size = CELL_SIZE * zoom;
    int z = currentViewZ;
    Color skyColor = (forceDaylight ? WHITE : GetSkyColorForTime(timeOfDay));

    int minX, minY, maxX, maxY;
    GetVisibleCellRange(size, &minX, &minY, &maxX, &maxY);

    // Draw grass for deeper levels (z-9 through z-2) with earthy brown tint
    int zStart = z - MAX_VISIBLE_DEPTH < 0 ? 0 : z - MAX_VISIBLE_DEPTH;
    for (int y = minY; y < maxY; y++) {
        for (int x = minX; x < maxX; x++) {
            for (int zDepth = VisLowest(x, y, zStart, true); zDepth <= z - 2; zDepth++) {
                Color depthTint = GetDepthTint(zDepth, z);
                if (!IsWallNatural(x, y, zDepth) || !IsSoilMaterial(GetWallMaterial(x, y, zDepth))) continue;
                
                VegetationType veg = GetVegetation(x, y, zDepth);
                int surface = GET_CELL_SURFACE(x, y, zDepth);
                int sprite;
                bool isReeds = (veg == VEG_REEDS);
                if (isReeds)                         sprite = SPRITE_grass_taller;
                else if (veg >= VEG_GRASS_TALLER)    sprite = SPRITE_grass_taller;
                else if (veg >= VEG_GRASS_TALL)      sprite = SPRITE_grass_tall;
                else if (veg >= VEG_GRASS_SHORT)     sprite = SPRITE_grass;
                else if (surface == SURFACE_TRAMPLED) sprite = SPRITE_grass_trampled;
                else continue;

                Rectangle dest = {offset.x + x * size, offset.y + y * size, size, size};
                // Grass is on top of solid, lit from the air above (zDepth+1)
                Color tint = MultiplyColor(depthTint, GetLightColor(x, y, zDepth + 1, skyColor));
                if (isReeds) tint = MultiplyColor(tint, (Color){120, 200, 180, 255});
                else tint = MultiplyColor(tint, biomePresets[selectedBiome].grassTint);
                DrawGrassSprite(sprite, dest, tint, x, y, zDepth);
            }
        }
    }
        
        // DF mode: grass overlay comes from z-1 (the floor you're standing ON)
        if (z <= 0) return;  // No floor below z=0
        
        int zBelow = z - 1;
        for (int y = minY; y < maxY; y++) {
            for (int x = minX; x < maxX; x++) {
                // Only draw overlay where floor is dirt and current cell is empty (air) or ramp
                if (!IsWallNatural(x, y, zBelow) || !IsSoilMaterial(GetWallMaterial(x, y, zBelow))) continue;
                CellType cellHere = GRID(x, y, z);
                // Allow grass under air only, skip walls/ladders/ramps/etc.
                if (cellHere != CELL_AIR) continue;
                if (HAS_FLOOR(x, y, z)) continue;    // Don't draw grass under constructed floors
                if (FARM(x, y, z).tilled) continue;  // No grass on tilled farm plots
                
                VegetationType veg = GetVegetation(x, y, zBelow);
                int surface = GET_CELL_SURFACE(x, y, zBelow);
                int sprite;
                bool isReeds2 = (veg == VEG_REEDS);
                if (isReeds2)                        sprite = SPRITE_grass_taller;
                else if (veg >= VEG_GRASS_TALLER)    sprite = SPRITE_grass_taller;
                else if (veg >= VEG_GRASS_TALL)      sprite = SPRITE_grass_tall;
                else if (veg >= VEG_GRASS_SHORT)     sprite = SPRITE_grass;
                else if (surface == SURFACE_TRAMPLED) sprite = SPRITE_grass_trampled;
                else continue;

                Rectangle dest = {offset.x + x * size, offset.y + y * size, size, size};
                Color lightTint = GetLightColor(x, y, z, skyColor);
                if (isReeds2) lightTint = MultiplyColor(lightTint, (Color){120, 200, 180, 255});
                else lightTint = MultiplyColor(lightTint, biomePresets[selectedBiome].grassTint);
                DrawGrassSprite(sprite, dest, lightTint, x, y, zBelow);
            }
        }
}

static void DrawPlantOverlay(void) {
    float size = CELL_SIZE * zoom;
    int z = currentViewZ;
    Color skyColor = (forceDaylight ? WHITE : GetSkyColorForTime(timeOfDay));

    int minX, minY, maxX, maxY;
    GetVisibleCellRange(size, &minX, &minY, &maxX, &maxY);

    for (int i = 0; i < plantCount; i++) {
        Plant* p = &plants[i];
        if (!p->active) continue;
        if (p->z != z) continue;
        if (p->x < minX || p->x >= maxX || p->y < minY || p->y >= maxY) continue;
        if (p->stage != PLANT_STAGE_RIPE) continue;

        Rectangle dest = {offset.x + p->x * size, offset.y + p->y * size, size, size};
        Color lightTint = GetLightColor(p->x, p->y, z, skyColor);
        float inset = size * 0.25f;

        switch (p->type) {
            case PLANT_BERRY_BUSH: {
                Color berryTint = MultiplyColor(lightTint, (Color){220, 50, 50, 255});
                DrawInsetSprite(SPRITE_division, dest, inset, berryTint);
                break;
            }
            case PLANT_WILD_WHEAT: {
                Color wheatTint = MultiplyColor(lightTint, (Color){220, 190, 80, 255});
                DrawInsetSprite(SPRITE_grass_taller, dest, inset, wheatTint);
                break;
            }
            case PLANT_WILD_LENTILS: {
                Color lentilTint = MultiplyColor(lightTint, (Color){100, 160, 60, 255});
                DrawInsetSprite(SPRITE_grass_tall, dest, inset, lentilTint);
                break;
            }
            case PLANT_WILD_FLAX: {
                Color flaxTint = MultiplyColor(lightTint, (Color){140, 180, 220, 255});
                DrawInsetSprite(SPRITE_grass_tall, dest, inset, flaxTint);
                break;
            }
            default:
                break;
        }
    }
}

// The ground's moisture over the grass (moisture.h): wet and soaked soil is mud (brown), dry and
// parched soil a pale straw veil, the stronger the drier. Normal or moist ground: nothing.
static bool GroundMoistureColor(int x, int y, int zSoil, Color* out) {
    if (IsMuddy(x, y, zSoil)) {
        int wetness = GET_CELL_WETNESS(x, y, zSoil);
        *out = (Color){80, 60, 30, (unsigned char)((wetness == 2) ? 80 : 120)};
        return true;
    }
    if (!soilMoistureEnabled || !SoilMoistureReady()) return false;   // a new world before its first tick
    int m = MOISTURE(x, y, zSoil);
    if (m >= MOISTURE_NORMAL || !IsSoilSurface(x, y, zSoil)) return false;
    int alpha = 30 + 90 * (MOISTURE_NORMAL - m) / MOISTURE_NORMAL;   // dry ~30-75, parched up to 120
    *out = (Color){215, 185, 110, (unsigned char)alpha};
    return true;
}

// Farm view: picking a farm tool colours the soil by how fertile it is (its mix's fertility):
// poor rust, fair straw, good green, rich deep green. Tilled plots are left alone (their crops).
static bool FarmSoilViewOn(void) {
    return inputAction == ACTION_WORK_FARM || inputAction == ACTION_DRAW_LOT_FARM || inputAction == ACTION_DRAW_LOT_BEET_FARM
        || inputAction == ACTION_DRAW_LOT_FLAX_FARM;
}

static Color FertilityColor(int f) {
    // 90 poor (sand) .. 128 fair (loam) .. 165 rich (peaty loam); gravel and below all poor
    static const float POOR[3] = {184, 78, 52}, FAIR[3] = {214, 186, 92}, RICH[3] = {48, 160, 64};
    float t; const float *a, *b;
    if (f <= 128) { t = (float)(f - 90) / 38.0f; a = POOR; b = FAIR; }
    else          { t = (float)(f - 128) / 37.0f; a = FAIR; b = RICH; }
    if (t < 0) t = 0;
    if (t > 1) t = 1;
    return (Color){(unsigned char)(a[0] + t * (b[0] - a[0])), (unsigned char)(a[1] + t * (b[1] - a[1])),
                   (unsigned char)(a[2] + t * (b[2] - a[2])), 255};
}

// Soil mixes (soil_mix.h). Bare ground with a mix other than its material's plain one gets a faint
// veil of the mix's colour (grass shows it in its ground colour already). The soil view (setting
// soilView) colours every soil surface clearly by its mix: the farming question "what is here".
static void DrawSoilMixCell(int x, int y, int zSoil, Rectangle dest, Color light) {
    if (!IsWallNatural(x, y, zSoil) || !IsSoilMaterial(GetWallMaterial(x, y, zSoil))) return;
    if (FarmSoilViewOn()) {
        if (zSoil + 1 < gridDepth && (FARM(x, y, zSoil + 1).tilled || WATER(x, y, zSoil + 1).level > 0)) return;
        const SoilMixDef* d = SoilMixDefAt(x, y, zSoil);
        if (!d) return;
        Color c = MultiplyColor(FertilityColor(d->fertility), light);
        c.a = 170;
        FastRect(dest, c);
        return;
    }
    if (soilView) {
        Color c = soilMixDefs[SoilMixOrDefault(x, y, zSoil)].view;
        c = MultiplyColor(c, light);
        c.a = 210;
        FastRect(dest, c);
        return;
    }
    SoilMix m = SoilMixAt(x, y, zSoil);
    if (m == SOILMIX_NONE || m == SoilMixDefault(GetWallMaterial(x, y, zSoil))) return;
    VegetationType veg = GetVegetation(x, y, zSoil);
    if (veg >= VEG_GRASS_SHORT || veg == VEG_REEDS) return;   // the grass ground shows it
    Color c = MultiplyColor(soilMixDefs[m].hint, light);
    c.a = 110;
    FastRect(dest, c);
}

static void DrawSoilMixes(void) {
    float size = CELL_SIZE * zoom;
    int z = currentViewZ;
    Color skyColor = (forceDaylight ? WHITE : GetSkyColorForTime(timeOfDay));
    int minX, minY, maxX, maxY;
    GetVisibleCellRange(size, &minX, &minY, &maxX, &maxY);
    if (soilView || FarmSoilViewOn()) {   // deeper levels too (hillsides below the view level)
        int zStart = z - MAX_VISIBLE_DEPTH < 0 ? 0 : z - MAX_VISIBLE_DEPTH;
        for (int y = minY; y < maxY; y++)
            for (int x = minX; x < maxX; x++)
                for (int zDepth = VisLowest(x, y, zStart, true); zDepth <= z - 2; zDepth++) {
                    if (GRID(x, y, zDepth + 1) != CELL_AIR) continue;
                    Rectangle dest = {offset.x + x * size, offset.y + y * size, size, size};
                    Color light = MultiplyColor(GetDepthTint(zDepth, z), GetLightColor(x, y, zDepth + 1, skyColor));
                    DrawSoilMixCell(x, y, zDepth, dest, light);
                }
    }
    if (z <= 0) return;
    int zBelow = z - 1;
    for (int y = minY; y < maxY; y++)
        for (int x = minX; x < maxX; x++) {
            if (GRID(x, y, z) != CELL_AIR || HAS_FLOOR(x, y, z)) continue;
            Rectangle dest = {offset.x + x * size, offset.y + y * size, size, size};
            DrawSoilMixCell(x, y, zBelow, dest, GetLightColor(x, y, z, skyColor));
        }
}

static void DrawMud(void) {
    float size = CELL_SIZE * zoom;
    int z = currentViewZ;
    Color skyColor = (forceDaylight ? WHITE : GetSkyColorForTime(timeOfDay));

    int minX, minY, maxX, maxY;
    GetVisibleCellRange(size, &minX, &minY, &maxX, &maxY);

    // Draw mud at deeper levels (z-9 through z-2) with depth darkening
    int zStart = z - MAX_VISIBLE_DEPTH < 0 ? 0 : z - MAX_VISIBLE_DEPTH;
    for (int y = minY; y < maxY; y++) {
        for (int x = minX; x < maxX; x++) {
            for (int zDepth = VisLowest(x, y, zStart, true); zDepth <= z - 2; zDepth++) {
                Color depthTint = GetDepthTint(zDepth, z);
                Color mudColor;
                if (!GroundMoistureColor(x, y, zDepth, &mudColor)) continue;
                Color tint = MultiplyColor(depthTint, GetLightColor(x, y, zDepth + 1, skyColor));
                mudColor = MultiplyColor(mudColor, tint);

                Rectangle dest = {offset.x + x * size, offset.y + y * size, size, size};
                FastRect(dest, mudColor);
            }
        }
    }

    // Current view z: check z-1 (the ground you're standing on)
    if (z <= 0) return;
    int zBelow = z - 1;
    for (int y = minY; y < maxY; y++) {
        for (int x = minX; x < maxX; x++) {
            Color mudColor;
            if (!GroundMoistureColor(x, y, zBelow, &mudColor)) continue;
            CellType cellHere = GRID(x, y, z);
            if (cellHere != CELL_AIR && !CellIsRamp(cellHere)) continue;
            if (HAS_FLOOR(x, y, z)) continue;
            Color lightTint = GetLightColor(x, y, z, skyColor);
            mudColor = MultiplyColor(mudColor, lightTint);

            Rectangle dest = {offset.x + x * size, offset.y + y * size, size, size};
            FastRect(dest, mudColor);
        }
    }
}

static unsigned char SnowAlpha(uint8_t level) {
    static const unsigned char alphas[] = {0, 80, 170, 240};
    return alphas[level < 4 ? level : 3];
}

// onIce: only snow lying on ice (drawn after the ice, which would cover it), else all other snow
static void DrawSnowLayer(bool onIce) {
    float size = CELL_SIZE * zoom;
    int z = currentViewZ;
    Color skyColor = (forceDaylight ? WHITE : GetSkyColorForTime(timeOfDay));

    int minX, minY, maxX, maxY;
    GetVisibleCellRange(size, &minX, &minY, &maxX, &maxY);

    // Draw snow at deeper levels (z-9 through z-2) with depth darkening
    int zStart = z - MAX_VISIBLE_DEPTH < 0 ? 0 : z - MAX_VISIBLE_DEPTH;
    for (int y = minY; y < maxY; y++) {
        for (int x = minX; x < maxX; x++) {
            for (int zDepth = VisLowest(x, y, zStart, true); zDepth <= z - 2; zDepth++) {
                Color depthTint = GetDepthTint(zDepth, z);
                uint8_t snowLevel = GetSnowLevel(x, y, zDepth);
                if (snowLevel == 0) continue;
                if (IsWaterFrozen(x, y, zDepth) != onIce) continue;

                unsigned char alpha = SnowAlpha(snowLevel);
                Color snowColor = {255, 255, 255, alpha};
                Color tint = MultiplyColor(depthTint, GetLightColor(x, y, zDepth + 1, skyColor));
                snowColor = MultiplyColor(snowColor, tint);

                Rectangle dest = {offset.x + x * size, offset.y + y * size, size, size};
                FastRect(dest, snowColor);
            }
        }
    }

    // Current view z: check z-1 (the ground you're standing on)
    if (z <= 0) return;
    int zBelow = z - 1;
    for (int y = minY; y < maxY; y++) {
        for (int x = minX; x < maxX; x++) {
            uint8_t snowLevel = GetSnowLevel(x, y, zBelow);
            if (snowLevel == 0) continue;
            if (IsWaterFrozen(x, y, zBelow) != onIce) continue;
            CellType cellHere = GRID(x, y, z);
            if (cellHere != CELL_AIR && !CellIsRamp(cellHere)) continue;
            if (HAS_FLOOR(x, y, z)) continue;

            // Snow opacity based on level: light=80, moderate=170, heavy=240
            unsigned char alpha = (unsigned char)(snowLevel == 1 ? 80 : snowLevel == 2 ? 170 : 240);
            Color snowColor = {255, 255, 255, alpha};
            Color lightTint = GetLightColor(x, y, z, skyColor);
            snowColor = MultiplyColor(snowColor, lightTint);

            Rectangle dest = {offset.x + x * size, offset.y + y * size, size, size};
            FastRect(dest, snowColor);
        }
    }
}

static void DrawSnow(void) { DrawSnowLayer(false); }
static void DrawSnowOnIce(void) { DrawSnowLayer(true); }

static void DrawCloudShadows(void) {
    // Only draw cloud shadows for weather types that have clouds
    if (weatherState.current == WEATHER_CLEAR) return;
    
    float size = CELL_SIZE * zoom;

    int minX, minY, maxX, maxY;
    GetVisibleCellRange(size, &minX, &minY, &maxX, &maxY);

    // Draw cloud shadows on current view z only (surface level)
    for (int y = minY; y < maxY; y++) {
        for (int x = minX; x < maxX; x++) {
            float shadow = GetCloudShadow(x, y, gameTime);
            if (shadow < 0.01f) continue;

            // Darken the cell based on shadow intensity
            unsigned char alpha = (unsigned char)(shadow * 80);  // Max 80 alpha for darkening
            Color shadowColor = {0, 0, 0, alpha};

            Rectangle dest = {offset.x + x * size, offset.y + y * size, size, size};
            FastRect(dest, shadowColor);
        }
    }
}

// Flecks on flowing water (setting waterFlecks): two light streaks per cell slide the way the
// water has been moving (GetWaterFlow) and fade in and out, faster where the current is
// stronger. Still water gets none, so its picture doesn't change. Moves with game time.
static void DrawWaterFlecks(int x, int y, int z, Rectangle dest, float size, Color tint, bool darken) {
    float fx, fy;
    if (!GetWaterFlow(x, y, z, &fx, &fy)) return;
    float m = sqrtf(fx * fx + fy * fy);
    if (m < 0.5f) return;
    float ux = fx / m, uy = fy / m;
    float strength = log2f(1.0f + m) / 5.0f;            // 0..1: ~31 units per half-life = full
    if (strength > 1.0f) strength = 1.0f;
    float speed = 0.4f + 1.4f * strength;               // cells per game-second
    float t = (float)fmod(gameTime, 4096.0);
    bool alongX = fabsf(ux) >= fabsf(uy);
    for (int k = 0; k < 2; k++) {
        uint32_t h = (uint32_t)x * 73856093u ^ (uint32_t)y * 19349663u ^ (uint32_t)(z * 2 + k) * 83492791u;
        h ^= h >> 13; h *= 0x5bd1e995u; h ^= h >> 15;
        float off = (float)(h & 1023) / 1024.0f;
        float lat = (float)((h >> 10) & 1023) / 1024.0f - 0.5f;   // across the flow
        float phase = t * speed + off;
        phase -= floorf(phase);
        float along = phase - 0.5f;
        float cx = dest.x + size * (0.5f + ux * along * 0.9f - uy * lat * 0.7f);
        float cy = dest.y + size * (0.5f + uy * along * 0.9f + ux * lat * 0.7f);
        float w = alongX ? size * 0.30f : size * 0.10f, hgt = alongX ? size * 0.10f : size * 0.30f;
        if (w < 1.0f) w = 1.0f;
        if (hgt < 1.0f) hgt = 1.0f;
        float fade = sinf(phase * 3.14159265f);           // in at the start, out at the end
        int a = (int)((40.0f + 110.0f * strength) * fade);
        if (a <= 0) continue;
        Color c = MultiplyColor((Color){200, 230, 255, (unsigned char)a}, tint);
        if (darken) c = FloorDarkenTint(c);
        FastRect((Rectangle){cx - w * 0.5f, cy - hgt * 0.5f, w, hgt}, c);
    }
}

static void DrawWater(void) {
    if (waterActiveCells == 0) return;
    WorldBatchSetKind(WB_KIND_WATER);   // shader effects (setting shaderEffects); reset below
    float size = CELL_SIZE * zoom;
    int z = currentViewZ;
    Color skyColor = (forceDaylight ? WHITE : GetSkyColorForTime(timeOfDay));

    int minX, minY, maxX, maxY;
    GetVisibleCellRange(size, &minX, &minY, &maxX, &maxY);
    bool flecks = waterFlecks && size >= 6.0f;   // zoomed out they are noise

    // Draw water at deeper levels (z-9 through z-1) with depth darkening
    int zStart = z - MAX_VISIBLE_DEPTH < 0 ? 0 : z - MAX_VISIBLE_DEPTH;
    for (int y = minY; y < maxY; y++) {
        for (int x = minX; x < maxX; x++) {
            if (!SparseLayerHasBlock(&waterLayer, x, y)) continue;   // no water in this chunk
            for (int zDepth = VisLowest(x, y, zStart, true); zDepth <= z - 1; zDepth++) {
                int level = GetWaterLevel(x, y, zDepth);
                if (level <= 0) continue;
                
                int alpha = 80 + (level * 15);
                if (alpha > 230) alpha = 230;
                
                Color lightTint = GetLightColor(x, y, zDepth, skyColor);
                Color waterColor = MultiplyColor((Color){30, 100, 200, alpha}, lightTint);
                waterColor = FloorDarkenTint(waterColor);
                
                Rectangle dest = {offset.x + x * size, offset.y + y * size, size, size};
                FastRect(dest, waterColor);
                if (flecks) DrawWaterFlecks(x, y, zDepth, dest, size, lightTint, true);
                
                if (WATER(x, y, zDepth).isSource) {
                    DrawSourceMarker(dest, size, (Color){75, 135, 191, 200});
                }

                if (WATER(x, y, zDepth).isDrain) {
                    DrawSourceMarker(dest, size, (Color){15, 30, 60, 200});
                }
            }
        }
    }

    // Draw water at current level (z) - brightest, no darkening
    for (int y = minY; y < maxY; y++) {
        for (int x = minX; x < maxX; x++) {
            if (!SparseLayerHasBlock(&waterLayer, x, y)) continue;
            int level = GetWaterLevel(x, y, z);
            if (level <= 0) continue;

            // Alpha based on water level (deeper = more opaque)
            int alpha = 80 + (level * 15);  // 80-230 range
            if (alpha > 230) alpha = 230;
            
            Color lightTint = GetLightColor(x, y, z, skyColor);
            Color waterColor = MultiplyColor((Color){30, 100, 200, alpha}, lightTint);
            
            // Draw water overlay
            Rectangle dest = {offset.x + x * size, offset.y + y * size, size, size};
            FastRect(dest, waterColor);
            if (flecks) DrawWaterFlecks(x, y, z, dest, size, lightTint, false);
            
            // Mark sources with a brighter center
            if (WATER(x, y, z).isSource) {
                DrawSourceMarker(dest, size, (Color){100, 180, 255, 200});
            }

            // Mark drains with a dark center
            if (WATER(x, y, z).isDrain) {
                DrawSourceMarker(dest, size, (Color){20, 40, 80, 200});
            }
        }
    }
    WorldBatchSetKind(WB_KIND_PLAIN);
}

static void DrawFire(void) {
    if (fireActiveCells == 0) return;
    WorldBatchSetKind(WB_KIND_FIRE);   // shader effects (setting shaderEffects); reset below
    float size = CELL_SIZE * zoom;
    int z = currentViewZ;

    int minX, minY, maxX, maxY;
    GetVisibleCellRange(size, &minX, &minY, &maxX, &maxY);

    // Draw fire at deeper levels (z-9 through z-2)
    int zStart = z - MAX_VISIBLE_DEPTH < 0 ? 0 : z - MAX_VISIBLE_DEPTH;
    for (int y = minY; y < maxY; y++) {
        for (int x = minX; x < maxX; x++) {
            for (int zDepth = VisLowest(x, y, zStart, false); zDepth <= z - 2; zDepth++) {
                const FireCell* cell = &FIRE(x, y, zDepth);
                int level = cell->level;
                
                if (level == 0 && HAS_CELL_FLAG(x, y, zDepth, CELL_FLAG_BURNED)) {
                    Rectangle dest = {offset.x + x * size, offset.y + y * size, size, size};
                    FastRect(dest, (Color){30, 22, 15, 75});
                    continue;
                }
                if (level <= 0) continue;
                
                Color fireColor = FireLevelColor(level);
                fireColor = FloorDarkenTint(fireColor);
                
                Rectangle dest = {offset.x + x * size, offset.y + y * size, size, size};
                FastRect(dest, fireColor);
                
                if (cell->isSource) {
                    DrawSourceMarker(dest, size, (Color){191, 165, 75, 200});
                }
            }
        }
    }
    
    // Draw fire at z-1 and current z
    for (int y = minY; y < maxY; y++) {
        for (int x = minX; x < maxX; x++) {
            int fireZ = z;
            if (z > 0 && GRID(x, y, z) == CELL_AIR && CellIsSolid(GRID(x, y, z-1))) {
                fireZ = z - 1;
            }
            
            const FireCell* cell = &FIRE(x, y, fireZ);
            int level = cell->level;
            
            if (level == 0 && HAS_CELL_FLAG(x, y, fireZ, CELL_FLAG_BURNED)) {
                Color burnedColor = fireZ < z ? (Color){30, 22, 15, 75} : (Color){40, 30, 20, 100};
                Rectangle dest = {offset.x + x * size, offset.y + y * size, size, size};
                FastRect(dest, burnedColor);
                continue;
            }
            if (level <= 0) continue;
            
            Color fireColor = FireLevelColor(level);
            if (fireZ < z) fireColor = FloorDarkenTint(fireColor);
            
            Rectangle dest = {offset.x + x * size, offset.y + y * size, size, size};
            FastRect(dest, fireColor);
            
            if (cell->isSource) {
                Color srcColor = fireZ < z ? (Color){191, 165, 75, 200} : (Color){255, 220, 100, 200};
                DrawSourceMarker(dest, size, srcColor);
            }
        }
    }
    WorldBatchSetKind(WB_KIND_PLAIN);
}

// Smoke / steam drawn as one dithered cloud (render/effects_draw.c) when the effects setting is
// on: one texel per visible cell, r = density on the viewed level, g = the strongest below it.
bool DrawGasDithered(int slot, int minX, int minY, int w, int h, const unsigned char* rgba,
                     Color dense, Color thin, Color deep);
static bool DrawGasCloud(int slot, int (*levelAt)(int, int, int), const SparseLayer* layer,
                         Color dense, Color thin, Color deep) {
    if (!effectsEnabled) return false;
    float size = CELL_SIZE * zoom;
    int z = currentViewZ;
    int minX, minY, maxX, maxY;
    GetVisibleCellRange(size, &minX, &minY, &maxX, &maxY);
    int w = maxX - minX, h = maxY - minY;
    if (w <= 0 || h <= 0) return true;
    static unsigned char* buf = NULL;
    static int bufCap = 0;
    if (w * h * 4 > bufCap) { bufCap = w * h * 4; buf = realloc(buf, (size_t)bufCap); }
    memset(buf, 0, (size_t)(w * h * 4));
    int zStart = z - MAX_VISIBLE_DEPTH < 0 ? 0 : z - MAX_VISIBLE_DEPTH;
    bool any = false;
    for (int y = minY; y < maxY; y++)
        for (int x = minX; x < maxX; x++) {
            if (!SparseLayerHasBlock(layer, x, y)) continue;
            unsigned char* px = &buf[((y - minY) * w + (x - minX)) * 4];
            int cur = levelAt(x, y, z);
            int deep = 0;
            for (int zd = VisLowest(x, y, zStart, false); zd <= z - 1; zd++) {
                int l = levelAt(x, y, zd);
                if (l > deep) deep = l;
            }
            if (cur > 0) px[0] = (unsigned char)(40 + cur * 30);    // level 1 thin .. 7 thick
            if (deep > 0) px[1] = (unsigned char)(30 + deep * 25);
            px[3] = 255;
            any = any || cur > 0 || deep > 0;
        }
    if (!any) return true;
    return DrawGasDithered(slot, minX, minY, w, h, buf, dense, thin, deep);
}

// The dithered clouds draw with their own shader, so after the world batch has drawn the terrain
// (main.c, right after WorldBatchEnd); DrawSmoke / DrawSteam inside the batch then draw nothing
#define SMOKE_DENSE (Color){ 72, 70, 74, 255 }
#define SMOKE_THIN  (Color){ 104, 102, 106, 255 }
#define SMOKE_DEEP  (Color){ 92, 90, 96, 255 }
#define STEAM_DENSE (Color){ 236, 238, 242, 255 }
#define STEAM_THIN  (Color){ 200, 205, 214, 255 }
#define STEAM_DEEP  (Color){ 176, 180, 190, 255 }
void DrawGasClouds(void);
void DrawGasClouds(void) {
    // Smoke below the viewed level: the same grey, just thinner (fewer pixels), not darkened
    if (smokeActiveCells > 0)
        DrawGasCloud(0, GetSmokeLevel, &smokeLayer, SMOKE_DENSE, SMOKE_THIN, SMOKE_DEEP);
    if (steamActiveCells > 0)
        DrawGasCloud(1, GetSteamLevel, &steamLayer, STEAM_DENSE, STEAM_THIN, STEAM_DEEP);
    // Fuel vapour: a faint oily shimmer (real fumes are near invisible; the player needs to see it)
    if (VapourActive()) {
        DrawGasCloud(2, GetPetrolLevel, &vapourLayer, (Color){ 176, 168, 96, 255 }, (Color){ 150, 150, 92, 255 },
                     (Color){ 128, 126, 80, 255 });
        // Firedamp: a cold blue-grey haze under the roof of a mine
        DrawGasCloud(3, GetFiredampLevel, &vapourLayer, (Color){ 150, 172, 196, 255 }, (Color){ 120, 140, 168, 255 },
                     (Color){ 100, 116, 140, 255 });
    }
}

bool GasCloudsAvailable(void);   // render/effects_draw.c
static bool GasCloudsDrawLater(void) { return effectsEnabled && GasCloudsAvailable(); }

// The dithered clouds again, after movers and animals, only on the cells their sprites cover:
// the gas a mover stands in lands over it in the same dither pattern as around it. As thick as
// the gas on the mover's own level; smokeOverPeople caps the share of its pixels covered. (Without the shader the mover
// gets a flat haze over its silhouette instead: GasOverSprite.)
void GasDitherSetCoverMax(float c);   // effects_draw.c
static void MarkGasOverCells(unsigned char* buf, int minX, int minY, int w, int h, float px, float py, int z,
                             float half, int (*levelAt)(int, int, int)) {
    int x0 = (int)floorf((px - half) / CELL_SIZE), x1 = (int)floorf((px + half) / CELL_SIZE);
    int y0 = (int)floorf((py - half) / CELL_SIZE), y1 = (int)floorf((py + half) / CELL_SIZE);
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++) {
            if (x < minX || y < minY || x >= minX + w || y >= minY + h || x >= gridWidth || y >= gridHeight) continue;
            int l = levelAt(x, y, z);
            if (l <= 0) continue;
            unsigned char* p = &buf[((y - minY) * w + (x - minX)) * 4];
            // the real density (so the dense / thin colour matches the cloud around); the cap is on coverage
            if (z == currentViewZ) { int v = 40 + l * 30; if (v > p[0]) p[0] = (unsigned char)v; }
            else                   { int v = 30 + l * 25; if (v > p[1]) p[1] = (unsigned char)v; }
            p[3] = 255;
        }
}

static void DrawGasOverOne(int slot, int (*levelAt)(int, int, int), Color dense, Color thin, Color deep) {
    float size = CELL_SIZE * zoom;
    int minX, minY, maxX, maxY;
    GetVisibleCellRange(size, &minX, &minY, &maxX, &maxY);
    int w = maxX - minX, h = maxY - minY;
    if (w <= 0 || h <= 0) return;
    static unsigned char* buf = NULL;
    static int bufCap = 0;
    if (w * h * 4 > bufCap) { bufCap = w * h * 4; buf = realloc(buf, (size_t)bufCap); }
    memset(buf, 0, (size_t)(w * h * 4));
    int viewZ = currentViewZ;
    bool any = false;
    float moverHalf = CELL_SIZE * MOVER_SIZE / 2.0f, animalHalf = CELL_SIZE * 0.4f;
    for (int i = 0; i < moverCount; i++) {
        Mover* m = &movers[i];
        if (!m->active || m->transportState == TRANSPORT_RIDING || WideTrackRiding(i)) continue;
        int z = (int)m->z;
        if (z > viewZ || z < viewZ - MAX_VISIBLE_DEPTH) continue;
        if (z < viewZ && !IsCellVisibleFromAbove((int)(m->x / CELL_SIZE), (int)(m->y / CELL_SIZE), z + 1, viewZ)) continue;
        MarkGasOverCells(buf, minX, minY, w, h, m->x, m->y, z, moverHalf, levelAt);
        any = true;
    }
    for (int i = 0; i < animalCount; i++) {
        Animal* a = &animals[i];
        if (!a->active) continue;
        int z = (int)a->z;
        if (z > viewZ || z < viewZ - MAX_VISIBLE_DEPTH) continue;
        MarkGasOverCells(buf, minX, minY, w, h, a->x, a->y, z, animalHalf, levelAt);
        any = true;
    }
    if (!any) return;
    GasDitherSetCoverMax(smokeOverPeople / 255.0f);
    DrawGasDithered(slot, minX, minY, w, h, buf, dense, thin, deep);
    GasDitherSetCoverMax(2.0f);
}

void DrawGasOverPeople(void);
void DrawGasOverPeople(void) {
    if (!GasCloudsDrawLater() || smokeOverPeople <= 0) return;
    if (smokeActiveCells > 0) DrawGasOverOne(0, GetSmokeLevel, SMOKE_DENSE, SMOKE_THIN, SMOKE_DEEP);
    if (steamActiveCells > 0) DrawGasOverOne(1, GetSteamLevel, STEAM_DENSE, STEAM_THIN, STEAM_DEEP);
}

static void DrawSmoke(void) {
    if (smokeActiveCells == 0) return;
    if (GasCloudsDrawLater()) return;
    float size = CELL_SIZE * zoom;
    int z = currentViewZ;

    int minX, minY, maxX, maxY;
    GetVisibleCellRange(size, &minX, &minY, &maxX, &maxY);

    // Draw smoke at deeper levels (z-9 through z-1) with depth darkening
    int zStart = z - MAX_VISIBLE_DEPTH < 0 ? 0 : z - MAX_VISIBLE_DEPTH;
    for (int y = minY; y < maxY; y++) {
        for (int x = minX; x < maxX; x++) {
            if (!SparseLayerHasBlock(&smokeLayer, x, y)) continue;
            for (int zDepth = VisLowest(x, y, zStart, false); zDepth <= z - 1; zDepth++) {
                int level = GetSmokeLevel(x, y, zDepth);
                if (level <= 0) continue;

                int alpha = 30 + (level * 25);
                if (alpha > 205) alpha = 205;
                
                Color smokeColor = FloorDarkenTint((Color){80, 80, 90, alpha});
                
                Rectangle dest = {offset.x + x * size, offset.y + y * size, size, size};
                FastRect(dest, smokeColor);
            }
        }
    }

    // Draw smoke at current level (brightest)
    for (int y = minY; y < maxY; y++) {
        for (int x = minX; x < maxX; x++) {
            int level = GetSmokeLevel(x, y, z);
            if (level <= 0) continue;

            int alpha = 30 + (level * 25);
            if (alpha > 205) alpha = 205;
            
            Rectangle dest = {offset.x + x * size, offset.y + y * size, size, size};
            FastRect(dest, (Color){80, 80, 90, alpha});
        }
    }
}

static void DrawSteam(void) {
    if (steamActiveCells == 0) return;
    if (GasCloudsDrawLater()) return;
    float size = CELL_SIZE * zoom;
    int z = currentViewZ;

    int minX, minY, maxX, maxY;
    GetVisibleCellRange(size, &minX, &minY, &maxX, &maxY);

    // Draw steam at deeper levels (z-9 through z-1) with depth darkening
    int zStart = z - MAX_VISIBLE_DEPTH < 0 ? 0 : z - MAX_VISIBLE_DEPTH;
    for (int y = minY; y < maxY; y++) {
        for (int x = minX; x < maxX; x++) {
            if (!SparseLayerHasBlock(&steamLayer, x, y)) continue;
            for (int zDepth = VisLowest(x, y, zStart, false); zDepth <= z - 1; zDepth++) {
                int level = GetSteamLevel(x, y, zDepth);
                if (level <= 0) continue;

                int alpha = 40 + (level * 20);
                if (alpha > 180) alpha = 180;
                
                Color steamColor = FloorDarkenTint((Color){220, 220, 230, alpha});
                
                Rectangle dest = {offset.x + x * size, offset.y + y * size, size, size};
                FastRect(dest, steamColor);
            }
        }
    }

    // Draw steam at current level (brightest)
    for (int y = minY; y < maxY; y++) {
        for (int x = minX; x < maxX; x++) {
            int level = GetSteamLevel(x, y, z);
            if (level <= 0) continue;

            int alpha = 40 + (level * 20);
            if (alpha > 180) alpha = 180;
            
            Rectangle dest = {offset.x + x * size, offset.y + y * size, size, size};
            FastRect(dest, (Color){220, 220, 230, alpha});
        }
    }
}

static void DrawTemperature(void) {
    // Auto-show when placing heat or cold
    bool autoShow = (inputAction == ACTION_SANDBOX_HEAT || inputAction == ACTION_SANDBOX_COLD);
    if (!showTemperatureOverlay && !autoShow) return;
    
    float size = CELL_SIZE * zoom;
    int z = currentViewZ;

    int minX, minY, maxX, maxY;
    GetVisibleCellRange(size, &minX, &minY, &maxX, &maxY);

    int ambient = GetAmbientTemperature(z);

    for (int y = minY; y < maxY; y++) {
        for (int x = minX; x < maxX; x++) {
            int temp = GetTemperature(x, y, z);
            
            // Skip cells at ambient (neutral) - don't draw overlay
            int diff = temp - ambient;
            if (diff > -10 && diff < 10) continue;
            
            // Color gradient: Blue (cold) -> White (neutral) -> Red (hot)
            // 0 = deep freeze (blue), 128 = neutral (transparent), 255 = extreme heat (red)
            int r, g, b, alpha;
            
            if (temp < ambient) {
                // Cold: blue tint
                // The colder, the more blue
                int coldness = ambient - temp;  // 0 to ~128
                r = 50;
                g = 100 + (coldness > 50 ? 50 : coldness);
                b = 200 + (coldness > 55 ? 55 : coldness);
                alpha = 40 + coldness;
                if (alpha > 150) alpha = 150;
            } else {
                // Hot: red/orange tint
                int hotness = temp - ambient;  // 0 to ~127
                r = 200 + (hotness > 55 ? 55 : hotness);
                g = 100 - (hotness > 60 ? 60 : hotness);
                b = 50;
                alpha = 40 + hotness;
                if (alpha > 150) alpha = 150;
            }
            
            Color tempColor = (Color){r, g, b, alpha};
            
            Rectangle dest = {offset.x + x * size, offset.y + y * size, size, size};
            FastRect(dest, tempColor);
            
            // Mark heat sources with a bright center
            if (IsHeatSource(x, y, z)) {
                DrawSourceMarker(dest, size, (Color){255, 200, 100, 200});
            }

            // Mark cold sources with a cyan center
            if (IsColdSource(x, y, z)) {
                DrawSourceMarker(dest, size, (Color){100, 200, 255, 200});
            }
        }
    }
}

static void DrawSimSources(void) {
    if (!showSimSources) return;

    float size = CELL_SIZE * zoom;
    int z = currentViewZ;

    int minX, minY, maxX, maxY;
    GetVisibleCellRange(size, &minX, &minY, &maxX, &maxY);

    float marker = size * 0.2f;
    if (marker < 3.0f) marker = 3.0f;
    float pad = 2.0f;

    for (int y = minY; y < maxY; y++) {
        for (int x = minX; x < maxX; x++) {
            float sx = offset.x + x * size;
            float sy = offset.y + y * size;

            if (IsWaterSourceAt(x, y, z)) {
                DrawRectangle((int)(sx + pad), (int)(sy + pad), (int)marker, (int)marker, BLUE);
            }
            if (IsWaterDrainAt(x, y, z)) {
                DrawRectangle((int)(sx + size - marker - pad), (int)(sy + pad), (int)marker, (int)marker, DARKBLUE);
            }
            if (IsHeatSource(x, y, z)) {
                DrawRectangle((int)(sx + pad), (int)(sy + size - marker - pad), (int)marker, (int)marker, ORANGE);
            }
            if (IsColdSource(x, y, z)) {
                DrawRectangle((int)(sx + size - marker - pad), (int)(sy + size - marker - pad), (int)marker, (int)marker, SKYBLUE);
            }
            if (IsFireSourceAt(x, y, z)) {
                DrawRectangle((int)(sx + size * 0.5f - marker * 0.5f), (int)(sy + size * 0.5f - marker * 0.5f),
                              (int)marker, (int)marker, RED);
            }
        }
    }
}

static void DrawFrozenWater(void) {
    float size = CELL_SIZE * zoom;
    int z = currentViewZ;

    int minX, minY, maxX, maxY;
    GetVisibleCellRange(size, &minX, &minY, &maxX, &maxY);

    for (int y = minY; y < maxY; y++) {
        for (int x = minX; x < maxX; x++) {
            if (!IsWaterFrozen(x, y, z)) continue;
            
            // Draw frozen water as light whitish-blue (ice)
            Color iceColor = (Color){200, 230, 255, 180};
            Rectangle dest = {offset.x + x * size, offset.y + y * size, size, size};
            FastRect(dest, iceColor);
        }
    }
}

static void DrawChunkBoundaries(void) {
    float cellSize = CELL_SIZE * zoom;
    float chunkPixelsX = chunkWidth * cellSize;
    float chunkPixelsY = chunkHeight * cellSize;
    for (int cy = 0; cy <= chunksY; cy++) {
        Vector2 s = {offset.x, offset.y + cy * chunkPixelsY};
        Vector2 e = {offset.x + chunksX * chunkPixelsX, offset.y + cy * chunkPixelsY};
        DrawLineEx(s, e, 3.0f, RED);
    }
    for (int cx = 0; cx <= chunksX; cx++) {
        Vector2 s = {offset.x + cx * chunkPixelsX, offset.y};
        Vector2 e = {offset.x + cx * chunkPixelsX, offset.y + chunksY * chunkPixelsY};
        DrawLineEx(s, e, 3.0f, RED);
    }
}

static void DrawEntrances(void) {
    float size = CELL_SIZE * zoom;
    float ms = size * 0.5f;
    int z = currentViewZ;
    for (int i = 0; i < entranceCount; i++) {
        // Only draw entrances on current z-level (faded) or skip others
        if (entrances[i].z != z) continue;
        float px = offset.x + entrances[i].x * size + (size - ms) / 2;
        float py = offset.y + entrances[i].y * size + (size - ms) / 2;
        DrawRectangle((int)px, (int)py, (int)ms, (int)ms, WHITE);
    }
}

static void DrawGraph(void) {
    if (!showGraph) return;
    float size = CELL_SIZE * zoom;
    int z = currentViewZ;
    for (int i = 0; i < graphEdgeCount; i += 2) {
        int e1 = graphEdges[i].from, e2 = graphEdges[i].to;
        // Only draw edges where both entrances are on the current z-level
        if (entrances[e1].z != z && entrances[e2].z != z) continue;
        Vector2 p1 = {offset.x + entrances[e1].x * size + size/2, offset.y + entrances[e1].y * size + size/2};
        Vector2 p2 = {offset.x + entrances[e2].x * size + size/2, offset.y + entrances[e2].y * size + size/2};
        // Fade edges that connect to different z-levels
        Color col = (entrances[e1].z == z && entrances[e2].z == z) ? YELLOW : (Color){255, 255, 0, 80};
        DrawLineEx(p1, p2, 2.0f, col);
    }
}

static void DrawPath(void) {
    float size = CELL_SIZE * zoom;
    int z = currentViewZ;

    // Draw start (green) - full opacity on same z, faded on different z
    if (startPos.x >= 0) {
        Color col = (startPos.z == z) ? GREEN : (Color){0, 228, 48, 80};
        DrawRectangle((int)(offset.x + startPos.x * size), (int)(offset.y + startPos.y * size), (int)size, (int)size, col);
    }

    // Draw goal (red) - full opacity on same z, faded on different z
    if (goalPos.x >= 0) {
        Color col = (goalPos.z == z) ? RED : (Color){230, 41, 55, 80};
        DrawRectangle((int)(offset.x + goalPos.x * size), (int)(offset.y + goalPos.y * size), (int)size, (int)size, col);
    }

    // Draw path - full opacity on same z, faded on different z
    for (int i = 0; i < pathLength; i++) {
        float px = offset.x + path[i].x * size + size * 0.25f;
        float py = offset.y + path[i].y * size + size * 0.25f;
        Color col = (path[i].z == z) ? BLUE : (Color){0, 121, 241, 80};
        DrawRectangle((int)px, (int)py, (int)(size * 0.5f), (int)(size * 0.5f), col);
    }
}

static void DrawAgents(void) {
    float size = CELL_SIZE * zoom;
    int z = currentViewZ;
    for (int i = 0; i < agentCount; i++) {
        Agent* a = &agents[i];
        if (!a->active) continue;

        // Draw start (circle) - only if on current z-level
        if (a->start.z == z) {
            float sx = offset.x + a->start.x * size + size / 2;
            float sy = offset.y + a->start.y * size + size / 2;
            DrawCircle((int)sx, (int)sy, size * 0.4f, a->color);
        }

        // Draw goal (square outline) - only if on current z-level
        if (a->goal.z == z) {
            float gx = offset.x + a->goal.x * size;
            float gy = offset.y + a->goal.y * size;
            DrawRectangleLines((int)gx, (int)gy, (int)size, (int)size, a->color);
        }

        // Draw path - only segments on current z-level
        for (int j = 0; j < a->pathLength; j++) {
            if (a->path[j].z != z) continue;
            float px = offset.x + a->path[j].x * size + size * 0.35f;
            float py = offset.y + a->path[j].y * size + size * 0.35f;
            DrawRectangle((int)px, (int)py, (int)(size * 0.3f), (int)(size * 0.3f), a->color);
        }
    }
}

static void DrawMoverPath(int moverIdx, const Mover* m, float sx, float sy, int viewZ,
                          Color color, float lineWidth, float segmentWidth, float segmentFade) {
    Point next = moverPaths[moverIdx][m->pathIndex];
    if (next.z == viewZ) {
        float tx = offset.x + (next.x * CELL_SIZE + CELL_SIZE * 0.5f) * zoom;
        float ty = offset.y + (next.y * CELL_SIZE + CELL_SIZE * 0.5f) * zoom;
        DrawLineEx((Vector2){sx, sy}, (Vector2){tx, ty}, lineWidth, color);
    }
    for (int j = m->pathIndex; j > 0; j--) {
        if (moverPaths[moverIdx][j].z != viewZ || moverPaths[moverIdx][j-1].z != viewZ) continue;
        float px1 = offset.x + (moverPaths[moverIdx][j].x * CELL_SIZE + CELL_SIZE * 0.5f) * zoom;
        float py1 = offset.y + (moverPaths[moverIdx][j].y * CELL_SIZE + CELL_SIZE * 0.5f) * zoom;
        float px2 = offset.x + (moverPaths[moverIdx][j-1].x * CELL_SIZE + CELL_SIZE * 0.5f) * zoom;
        float py2 = offset.y + (moverPaths[moverIdx][j-1].y * CELL_SIZE + CELL_SIZE * 0.5f) * zoom;
        DrawLineEx((Vector2){px1, py1}, (Vector2){px2, py2}, segmentWidth, Fade(color, segmentFade));
    }
}

// Work animation (work_motion.c): one motion per kind of work, aimed at the work. Returns the
// screen offset; *scaleX / *scaleY get the sprite's squash / stretch (1 = none).
static Vector2 CalcWorkAnimOffset(int moverIdx, Mover* m, float* scaleX, float* scaleY) {
    Vector2 off = {0, 0};
    *scaleX = *scaleY = 1.0f;
    Job* job = (m->currentJobId >= 0) ? GetJob(m->currentJobId) : NULL;
    bool isWorking = job && (job->step == STEP_WORKING || job->step == CRAFT_STEP_WORKING);
    if (!isWorking || !workMotions) {
        m->workAnimPhase = 0.0f;
        return off;
    }
    if (!paused) m->workAnimPhase += GetFrameTime();   // paused: the pose holds

    int wsType = -1;
    float tx = -1.0f, ty = -1.0f;   // where the work is (pixels)
    if (job->targetWorkshop >= 0 && job->targetWorkshop < MAX_WORKSHOPS &&
        workshops[job->targetWorkshop].active &&
        (job->type == JOBTYPE_CRAFT || job->type == JOBTYPE_IGNITE_WORKSHOP)) {
        Workshop* ws = &workshops[job->targetWorkshop];
        wsType = ws->type;
        tx = (ws->x + ws->width * 0.5f) * CELL_SIZE;    // its middle: the crafter stands on the work tile
        ty = (ws->y + ws->height * 0.5f) * CELL_SIZE;
    } else if (job->type == JOBTYPE_BUILD) {
        if (job->targetBlueprint >= 0 && job->targetBlueprint < MAX_BLUEPRINTS &&
            blueprints[job->targetBlueprint].active) {
            tx = (blueprints[job->targetBlueprint].x + 0.5f) * CELL_SIZE;
            ty = (blueprints[job->targetBlueprint].y + 0.5f) * CELL_SIZE;
        }
    } else {
        tx = (job->targetMineX + 0.5f) * CELL_SIZE;
        ty = (job->targetMineY + 0.5f) * CELL_SIZE;
    }
    WorkMotion motion = WorkMotionFor(job->type, wsType);
    if (motion == MOTION_NONE) return off;

    // Forward: toward the work; on its own cell (or bending over the ground) up the screen
    float fx = 0.0f, fy = -1.0f;
    if (motion != MOTION_STOOP && motion != MOTION_PUMP && tx >= 0.0f) {
        float ddx = tx - m->x, ddy = ty - m->y;
        float dist = sqrtf(ddx * ddx + ddy * ddy);
        if (dist > CELL_SIZE * 0.25f) { fx = ddx / dist; fy = ddy / dist; }
    }

    // Everyone their own tempo; hardy swing slower and harder, impatient quicker
    unsigned seed = (unsigned)moverIdx * 7919u + m->appearanceSeed;
    float tempo = 0.88f + 0.24f * (float)(seed % 101u) / 100.0f;
    float strength = 1.0f;
    if (MoverHasTrait(m, TRAIT_HARDY))     { tempo *= 0.90f; strength *= 1.20f; }
    if (MoverHasTrait(m, TRAIT_IMPATIENT)) tempo *= 1.12f;
    if (MoverHasTrait(m, TRAIT_PATIENT))   { tempo *= 0.92f; strength *= 0.90f; }

    WorkPose pose = WorkMotionPose(motion, m->workAnimPhase, seed, tempo, strength);
    float px = CELL_SIZE * zoom;
    off.x = (fx * pose.forward - fy * pose.side) * px;   // side = forward turned a quarter
    off.y = (fy * pose.forward + fx * pose.side) * px;
    *scaleX = pose.scaleX;
    *scaleY = pose.scaleY;
    return off;
}

static void DrawCarriedItem(const Mover* m, float sx, float sy, int viewZ, Color skyColor) {
    Job* moverJob = (m->currentJobId >= 0) ? GetJob(m->currentJobId) : NULL;
    int carryingItem = moverJob ? moverJob->carryingItem : -1;
    if (carryingItem < 0 && moverJob && moverJob->step == CRAFT_STEP_CARRYING_FUEL) {
        carryingItem = moverJob->fuelItem;
    }
    if (carryingItem < 0 || !items[carryingItem].active) return;

    float size = CELL_SIZE * zoom;
    float moverSize = size * MOVER_SIZE;
    int moverZ = (int)m->z;

    Item* item = &items[carryingItem];
    int sprite = ItemSpriteForTypeMaterial(item->type, item->material);
    float itemSize = size * ITEM_SIZE_CARRIED;
    float itemY = sy - moverSize/2 - itemSize + moverSize * 0.2f;
    Rectangle itemDest = { sx - itemSize/2, itemY, itemSize, itemSize };

    // Apply depth tinting, darkening, and lighting to carried items
    int cellX = (int)(m->x / CELL_SIZE);
    int cellY = (int)(m->y / CELL_SIZE);
    Color lightTint = GetLightColor(cellX, cellY, moverZ, skyColor);
    Color itemTint = MultiplyColor(lightTint, ItemTypeTint(item->type));
    Color borderTint = MultiplyColor(ItemBorderTint(item->type), lightTint);
    if (moverZ < viewZ) {
        Color depthTint = GetDepthTint(moverZ, viewZ);
        itemTint = FloorDarkenTint(MultiplyColor(itemTint, depthTint));
        borderTint = FloorDarkenTint(MultiplyColor(borderTint, depthTint));
    }

    if (ItemUsesBorder(item->type)) {
        DrawItemWithBorder(sprite, itemDest, itemTint, borderTint);
    } else {
        Rectangle itemSrc = SpriteGetRect(sprite);
        FastSprite(atlas, itemSrc, itemDest, itemTint);
    }
}

// --- Mover faces --------------------------------------------------------------
// A mover's face: the blank head (head_back) with the inside (6x6 within the outline) of a
// front face (head_front_<mouth>, worksheet8x8.ase) drawn over it, moved 1 pixel toward where
// it looks; what moves onto the outline is clipped. So only the front faces are drawn by hand.
// Facing is render-only for now: toward the next waypoint (where it is heading, steady under
// avoidance pushes, also while paused); standing still, at the mover it noticed most
// (notice.c), else front (docs/todo/social/noticing.md).
enum { FACE_FRONT, FACE_LEFT, FACE_RIGHT, FACE_UP, FACE_DOWN, FACE_VIEW_COUNT };
enum { MOUTH_GRIN, MOUTH_FLAT, MOUTH_SMALL, MOUTH_SMILE, MOUTH_SAD, MOUTH_OPEN, MOUTH_CLOSE, MOUTH_COUNT };
static const int faceMouthSprites[MOUTH_COUNT] = {
    SPRITE_head_front_grin, SPRITE_head_front_flat, SPRITE_head_front_small, SPRITE_head_front_smile,
    SPRITE_head_front_sad, SPRITE_head_front_open, SPRITE_head_front_close,
};
static const signed char faceShift[FACE_VIEW_COUNT][2] = { {0, 0}, {-1, 0}, {1, 0}, {0, -1}, {0, 1} };

// Draw the face into dest (the 8x8 head scaled up): blank head, then the shifted inside.
static void DrawMoverFace(Rectangle dest, int view, int mouth, Color tint) {
    FastSprite(atlas, SpriteGetRect(SPRITE_head_back), dest, tint);
    Rectangle f = SpriteGetRect(faceMouthSprites[mouth]);
    int sx = faceShift[view][0], sy = faceShift[view][1];
    float px = dest.width / f.width, py = dest.height / f.height;   // screen size of one sprite pixel
    float inW = f.width - 2, inH = f.height - 2;                     // the inside, within the outline
    Rectangle src = { f.x + 1 + (sx < 0 ? 1 : 0), f.y + 1 + (sy < 0 ? 1 : 0),
                      inW - (sx ? 1 : 0), inH - (sy ? 1 : 0) };
    Rectangle dst = { dest.x + (1 + (sx > 0 ? 1 : 0)) * px, dest.y + (1 + (sy > 0 ? 1 : 0)) * py,
                      src.width * px, src.height * py };
    FastSprite(atlas, src, dst, tint);
}
static unsigned char moverFaceView[MAX_MOVERS];   // last view, for hysteresis near diagonals

static int MoverFaceView(int i, const Mover* m) {
    float dx, dy, lookX, lookY;
    int yieldTo = MoverYieldingFor(i);
    if (TalkLookAt(i, &lookX, &lookY)) {   // in a conversation: look at its middle
        dx = lookX - m->x;
        dy = lookY - m->y;
    } else if (yieldTo >= 0) {              // waiting at a doorway: look at who it lets through
        dx = movers[yieldTo].x - m->x;
        dy = movers[yieldTo].y - m->y;
    } else if (NoticeGlanceAt(i, NULL) >= 0) {   // a glance / greeting (or looking away)
        bool away = false;
        int g = NoticeGlanceAt(i, &away);
        dx = (movers[g].x - m->x) * (away ? -1.0f : 1.0f);
        dy = (movers[g].y - m->y) * (away ? -1.0f : 1.0f);
    } else if (m->pathLength > 0 && m->pathIndex >= 0) {
        Point wp = moverPaths[i][m->pathIndex];
        dx = wp.x * CELL_SIZE + CELL_SIZE * 0.5f - m->x;
        dy = wp.y * CELL_SIZE + CELL_SIZE * 0.5f - m->y;
    } else {
        int seen = NoticeTop(i);   // standing still: look at who it noticed most
        if (seen < 0) return moverFaceView[i] = FACE_FRONT;
        dx = movers[seen].x - m->x;
        dy = movers[seen].y - m->y;
    }
    float ax = fabsf(dx), ay = fabsf(dy);
    if (ax + ay < 1.0f) return moverFaceView[i];   // on the waypoint: keep looking the same way
    int last = moverFaceView[i];
    bool wasSide = (last == FACE_LEFT || last == FACE_RIGHT);
    bool wasVert = (last == FACE_UP || last == FACE_DOWN);
    const float bias = 1.3f;
    bool side = wasSide ? (ax * bias > ay) : wasVert ? (ax > ay * bias) : (ax >= ay);
    return moverFaceView[i] = side ? (dx < 0 ? FACE_LEFT : FACE_RIGHT) : (dy < 0 ? FACE_UP : FACE_DOWN);
}

static int MoverMouth(int i, const Mover* m) {
    if (m->freetimeState == FREETIME_RESTING) return MOUTH_CLOSE;
    if (MoverIsSpeaking(i)) return ((int)(GetTime() * 5.0) & 1) ? MOUTH_OPEN : MOUTH_SMALL;   // talking
    if (MoverNodTime(i) > 0.0f || MoverThanksTime(i) > 0.0f) return MOUTH_SMILE;   // "after you" / thanks
    float gp = 0.0f;
    int greet = NoticeGreeting(i, &gp);
    if (greet == GREET_HI) return gp < 0.35f ? MOUTH_OPEN : MOUTH_SMILE;   // "hi!", then a smile
    if (greet == GREET_NOD) return MOUTH_SMILE;
    if (greet == GREET_AWAY) return MOUTH_FLAT;
    if (MoverIsWatching(i)) return MOUTH_SMILE;   // enjoying the show
    if (HideIsCounting(i)) return MOUTH_CLOSE;   // eyes shut, counting
    if (HideIsHidden(i)) return MOUTH_SMALL;     // holding its breath
    if (ChaseIsFleeing(i)) return ChaseStamina(i) > 0.3f ? MOUTH_OPEN : MOUTH_FLAT;   // running / worn out
    if (MoverYieldingFor(i) >= 0) {   // waiting at a doorway: how it takes it depends on its patience
        float waited = MoverYieldWaitTime(i), patience = MoverPatience(m);
        if (patience > 1.0f) return MOUTH_SMILE;
        if (patience < 1.0f) return waited > 2.0f ? MOUTH_SAD : MOUTH_FLAT;
        return waited > 3.0f ? MOUTH_FLAT : MOUTH_GRIN;
    }
    if (m->mood > 0.4f) return MOUTH_SMILE;
    if (m->mood < -0.45f) return MOUTH_SAD;
    if (m->mood < -0.15f) return MOUTH_FLAT;
    return MOUTH_GRIN;
}

// Mover i's face in a panel (the inspector's header): looking at you, with the mouth it has now
void DrawMoverFaceIcon(int i, Rectangle dest) {
    if (i < 0 || i >= moverCount || !movers[i].active) return;
    if (moverFaces) DrawMoverFace(dest, FACE_FRONT, MoverMouth(i, &movers[i]), WHITE);
    else FastSprite(atlas, SpriteGetRect(SPRITE_head), dest, WHITE);
}

// Smoke or steam on the cell where a mover or animal stands is in front of it: the colour and
// alpha to draw over its sprite (alpha 0: clear air). As thick as the gas there, capped by the
// setting smokeOverPeople so people stay visible. The gas pass itself draws under the sprites.
static Color GasOverSprite(int x, int y, int z) {
    if (smokeOverPeople <= 0 || GasCloudsDrawLater() || x < 0 || y < 0 || z < 0 || x >= gridWidth || y >= gridHeight || z >= gridDepth)
        return (Color){0, 0, 0, 0};
    int smoke = smokeActiveCells > 0 ? GetSmokeLevel(x, y, z) : 0;
    int steam = steamActiveCells > 0 ? GetSteamLevel(x, y, z) : 0;
    if (smoke <= 0 && steam <= 0) return (Color){0, 0, 0, 0};
    int a = smoke >= steam ? 30 + smoke * 25 : 40 + steam * 20;   // the gas passes' own alpha
    if (a > smokeOverPeople) a = smokeOverPeople;
    Color c = smoke >= steam ? (Color){80, 80, 90, 255} : (Color){220, 220, 230, 255};
    if (z < currentViewZ) c = FloorDarkenTint(c);
    c.a = (unsigned char)a;
    return c;
}

static void DrawMovers(void) {
    float size = CELL_SIZE * zoom;
    int viewZ = currentViewZ;
    Color skyColor = (forceDaylight ? WHITE : GetSkyColorForTime(timeOfDay));
    
    // Frustum culling bounds with one cell margin for partially visible movers
    float margin = size;
    float minX = -margin;
    float maxX = GetScreenWidth() + margin;
    float minY = -margin;
    float maxY = GetScreenHeight() + margin;

    for (int i = 0; i < moverCount; i++) {
        Mover* m = &movers[i];
        if (!m->active) continue;

        // Riding movers are rendered at train position in DrawTrains loop; on a 2-wide cart's
        // seat by DrawWideCarts (over the cart)
        if (m->transportState == TRANSPORT_RIDING || WideTrackRiding(i)) continue;

        int moverZ = (int)m->z;

        // Only draw movers within visible depth range (current z and up to 9 levels below)
        if (moverZ > viewZ || moverZ < viewZ - MAX_VISIBLE_DEPTH) continue;
        
        // Check if mover is visible (clear line of sight from above)
        if (moverZ < viewZ) {
            int cellX = (int)(m->x / CELL_SIZE);
            int cellY = (int)(m->y / CELL_SIZE);
            if (!IsCellVisibleFromAbove(cellX, cellY, moverZ + 1, viewZ)) continue;
        }

        // Screen position
        float sx = offset.x + m->x * zoom;
        float sy = offset.y + m->y * zoom;
        
        // Frustum cull - skip movers outside visible area
        if (sx < minX || sx > maxX || sy < minY || sy > maxY) continue;
        if (usePixelPerfectMovers) {
            sx = roundf(sx);
            sy = roundf(sy);
        }

        // Work animation: a motion per kind of work (work_motion.c)
        float workScaleX = 1.0f, workScaleY = 1.0f;
        {
            Vector2 workOff = CalcWorkAnimOffset(i, m, &workScaleX, &workScaleY);
            sx += workOff.x;
            sy += workOff.y;
        }

        // Choose color based on mover state or debug mode
        Color moverColor;
        if (showStuckDetection) {
            if (m->timeWithoutProgress > STUCK_REPATH_TIME) {
                moverColor = MAGENTA;
            } else if (m->timeWithoutProgress > STUCK_REPATH_TIME * 0.5f) {
                moverColor = RED;
            } else if (m->timeWithoutProgress > STUCK_CHECK_INTERVAL) {
                moverColor = ORANGE;
            } else {
                moverColor = GREEN;
            }
        } else if (showKnotDetection) {
            if (m->timeNearWaypoint > KNOT_STUCK_TIME) {
                moverColor = RED;
            } else if (m->timeNearWaypoint > KNOT_STUCK_TIME * 0.5f) {
                moverColor = ORANGE;
            } else if (m->timeNearWaypoint > 0.0f) {
                moverColor = YELLOW;
            } else {
                moverColor = GREEN;
            }
        } else if (showOpenArea) {
            bool open = IsMoverInOpenArea(m->x, m->y, (int)m->z);
            moverColor = open ? SKYBLUE : MAGENTA;
        } else if (showNeighborCounts) {
            int neighbors = QueryMoverNeighbors(m->x, m->y, MOVER_AVOID_RADIUS, i, NULL, NULL);
            if (neighbors == 0) {
                moverColor = GREEN;
            } else if (neighbors <= 3) {
                moverColor = YELLOW;
            } else if (neighbors <= 6) {
                moverColor = ORANGE;
            } else {
                moverColor = RED;
            }
        } else if (m->currentJobId >= 0 && m->repathCooldown > 0 && m->pathLength == 0) {
            moverColor = ORANGE;
        } else if (m->currentJobId >= 0 && m->pathLength == 0) {
            moverColor = RED;
        } else if (m->needsRepath) {
            moverColor = YELLOW;
        } else if (m->currentJobId < 0 && m->pathLength == 0 && m->repathCooldown > 0) {
            moverColor = (Color){ 255, 200, 200, 255 };  // Faint pink: recently disrupted, now idle
        } else {
            moverColor = WHITE;
        }

        // Override color if mover just fell
        if (m->fallTimer > 0) {
            moverColor = BLUE;
        }

        // Apply depth tinting and darkening if mover is below current view
        if (moverZ < viewZ) {
            moverColor = MultiplyColor(moverColor, GetDepthTint(moverZ, viewZ));
            moverColor = FloorDarkenTint(moverColor);
        }

        // Apply lighting
        {
            int cellX = (int)(m->x / CELL_SIZE);
            int cellY = (int)(m->y / CELL_SIZE);
            moverColor = MultiplyColor(moverColor, GetLightColor(cellX, cellY, moverZ, skyColor));
        }

        // Draw mover as head sprite with color tint
        float moverSize = size * MOVER_SIZE;
        if (MoverCrouching(i)) {   // ducked down behind cover: smaller, a bit in shadow
            moverSize *= 0.8f;
            moverColor = MultiplyColor(moverColor, (Color){200, 200, 200, 255});
        }
        float nod = MoverNodTime(i);   // "after you": dips one sprite pixel and back
        if (moverFaces && nod > 0.0f) sy += sinf(nod / 0.6f * 3.14159265f) * moverSize / 8.0f;
        float gp = 0.0f;               // a greeting: the same nod, in the second half
        int greet = NoticeGreeting(i, &gp);
        if (moverFaces && (greet == GREET_NOD || greet == GREET_HI) && gp > 0.4f)
            sy += sinf((gp - 0.4f) / 0.6f * 3.14159265f) * moverSize / 8.0f;
        Rectangle src = SpriteGetRect(moverFaces ? SPRITE_head_back : SPRITE_head);   // silhouette for clothes
        // Squash / stretch from the work motion, feet kept on the ground
        float mw = moverSize * workScaleX, mh = moverSize * workScaleY;
        sy += (moverSize - mh) * 0.5f;
        Rectangle dest = { sx - mw/2, sy - mh/2, mw, mh };

        // Draw clothing outline behind mover (larger tinted sprite)
        if (m->equippedClothing >= 0 && m->equippedClothing < MAX_ITEMS
            && items[m->equippedClothing].active) {
            Color clothColor;
            switch (items[m->equippedClothing].type) {
                case ITEM_GRASS_TUNIC:   clothColor = (Color){120, 160, 80, 200}; break;  // green
                case ITEM_FLAX_TUNIC:    clothColor = (Color){180, 170, 130, 200}; break; // tan
                case ITEM_LEATHER_VEST:  clothColor = (Color){140, 90, 50, 200}; break;   // brown
                case ITEM_LEATHER_COAT:  clothColor = (Color){100, 60, 30, 200}; break;   // dark brown
                default:                 clothColor = (Color){150, 150, 150, 200}; break;
            }
            float ow = mw * 1.35f, oh = mh * 1.35f;
            Rectangle outlineDest = { sx - ow/2, sy - oh/2, ow, oh };
            FastSprite(atlas, src, outlineDest, clothColor);
        }

        // Draft indicator: red border
        if (m->isDrafted) {
            float draftSize = moverSize * 1.5f;
            Rectangle draftDest = { sx - draftSize/2, sy - draftSize/2, draftSize, draftSize };
            DrawRectangleLinesEx(draftDest, 1.0f, (Color){255, 60, 60, 180});
        }

        if (moverFaces) DrawMoverFace(dest, MoverFaceView(i, m), MoverMouth(i, m), moverColor);
        else FastSprite(atlas, src, dest, moverColor);
        Color haze = GasOverSprite((int)(m->x / CELL_SIZE), (int)(m->y / CELL_SIZE), moverZ);
        if (haze.a > 0) FastSprite(atlas, src, dest, haze);   // its silhouette in the gas's colour

        DrawCarriedItem(m, sx, sy, viewZ, skyColor);
    }

    // Draw mover paths in separate loop for profiling
    if (showMoverPaths) {
        PROFILE_BEGIN(MoverPaths);
        for (int i = 0; i < moverCount; i++) {
            Mover* m = &movers[i];
            if (!m->active || m->pathIndex < 0) continue;
            if ((int)m->z != viewZ) continue;

            float sx = offset.x + m->x * zoom;
            float sy = offset.y + m->y * zoom;
            DrawMoverPath(i, m, sx, sy, viewZ, moverRenderData[i].color, 2.0f, 1.0f, 0.4f);
        }
        PROFILE_END(MoverPaths);
    }
    
    // The debugged mover's path (mover verb Debug, selection.c), always
    if (debugMoverIdx >= 0 && debugMoverIdx < moverCount && debugMoverIdx != hoveredMover && !showMoverPaths) {
        Mover* m = &movers[debugMoverIdx];
        if (m->active && m->pathIndex >= 0 && (int)m->z == viewZ)
            DrawMoverPath(debugMoverIdx, m, offset.x + m->x * zoom, offset.y + m->y * zoom, viewZ, ORANGE, 2.0f, 2.0f, 0.6f);
    }
    // Draw hovered mover's path (always, even if showMoverPaths is off)
    if (hoveredMover >= 0 && !showMoverPaths) {
        Mover* m = &movers[hoveredMover];
        if (m->active && m->pathIndex >= 0) {
            float sx = offset.x + m->x * zoom;
            float sy = offset.y + m->y * zoom;
            DrawMoverPath(hoveredMover, m, sx, sy, viewZ, YELLOW, 2.0f, 2.0f, 0.6f);
        }
    }
}

static void DrawAnimals(void) {
    float size = CELL_SIZE * zoom;
    int viewZ = currentViewZ;
    Color skyColor = (forceDaylight ? WHITE : GetSkyColorForTime(timeOfDay));

    // Frustum culling bounds
    float margin = size;
    float minScreenX = -margin;
    float maxScreenX = GetScreenWidth() + margin;
    float minScreenY = -margin;
    float maxScreenY = GetScreenHeight() + margin;

    for (int i = 0; i < animalCount; i++) {
        Animal* a = &animals[i];
        if (!a->active) continue;

        int az = (int)a->z;

        // Depth range check
        if (az > viewZ || az < viewZ - MAX_VISIBLE_DEPTH) continue;

        // Visibility from above
        if (az < viewZ) {
            int cellX = (int)(a->x / CELL_SIZE);
            int cellY = (int)(a->y / CELL_SIZE);
            if (!IsCellVisibleFromAbove(cellX, cellY, az + 1, viewZ)) continue;
        }

        // Screen position
        float sx = offset.x + a->x * zoom;
        float sy = offset.y + a->y * zoom;

        // Frustum cull
        if (sx < minScreenX || sx > maxScreenX || sy < minScreenY || sy > maxScreenY) continue;

        // Snap to pixel
        sx = roundf(sx);
        sy = roundf(sy);

        // Base color depends on behavior type
        Color animalColor;
        if (a->behavior == BEHAVIOR_PREDATOR) {
            animalColor = (Color){ 180, 180, 190, 255 };  // Light grey wolf
        } else if (AnimalTame(i)) {   // livestock stand-ins: light cow, dark bull, calf drawn small
            animalColor = AnimalIsMale(i) ? (Color){ 110, 62, 40, 255 } : (Color){ 205, 180, 150, 255 };
        } else if (a->behavior == BEHAVIOR_STEERING_GRAZER) {
            animalColor = (Color){ 60, 80, 140, 255 };    // Blue cow
        } else {
            animalColor = (Color){ 50, 120, 60, 255 };    // Green simple grazer
        }

        // Depth tinting
        if (az < viewZ) {
            animalColor = MultiplyColor(animalColor, GetDepthTint(az, viewZ));
            animalColor = FloorDarkenTint(animalColor);
        }

        // Lighting
        {
            int cellX = (int)(a->x / CELL_SIZE);
            int cellY = (int)(a->y / CELL_SIZE);
            animalColor = MultiplyColor(animalColor, GetLightColor(cellX, cellY, az, skyColor));
        }

        // Advance animation phase
        if (gameSpeed > 0.0f) a->animPhase += GetFrameTime();

        float animalSize = size * (AnimalIsYoung(i) ? 0.55f : 0.8f);

        // Draw body (small triangle)
        Rectangle bodySrc = SpriteGetRect(SPRITE_small_triangle);
        Rectangle bodyDest = { sx - animalSize/2, sy - animalSize/2, animalSize, animalSize };
        FastSprite(atlas, bodySrc, bodyDest, animalColor);

        // Draw head with bobbing, low and overlapping body
        float bobFreq = 2.5f;
        float bobAmp = 0.08f;
        float bob = sinf(a->animPhase * bobFreq * 2.0f * PI) * bobAmp * CELL_SIZE * zoom;
        bool dazed = AnimalDazed(i);
        if (dazed) bob = animalSize * 0.25f;   // head down on the ground
        float headSize = animalSize * 0.7f;
        float headX = sx - headSize/2;
        float headY = sy - headSize * 0.3f + bob;
        int headSprite = (a->behavior == BEHAVIOR_PREDATOR) ? SPRITE_head : SPRITE_head_inverse;
        Rectangle headSrc = SpriteGetRect(headSprite);
        Rectangle headDest = { headX, headY, headSize, headSize };
        FastSprite(atlas, headSrc, headDest, animalColor);
        Color haze = GasOverSprite((int)(a->x / CELL_SIZE), (int)(a->y / CELL_SIZE), az);
        if (haze.a > 0) { FastSprite(atlas, bodySrc, bodyDest, haze); FastSprite(atlas, headSrc, headDest, haze); }

        // Hunt designation overlay: red X mark
        if (a->markedForHunt) {
            Color huntColor = (Color){ 255, 50, 50, 200 };
            float markSize = animalSize * 0.5f;
            float cx = sx;
            float cy = sy - animalSize * 0.15f;
            float half = markSize * 0.5f;
            DrawLineEx((Vector2){ cx - half, cy - half }, (Vector2){ cx + half, cy + half }, 2.0f * zoom, huntColor);
            DrawLineEx((Vector2){ cx - half, cy + half }, (Vector2){ cx + half, cy - half }, 2.0f * zoom, huntColor);
        }
    }
}

static Color TrackLineColor(int line) {
    unsigned char r, g, b;
    TrackLineRGB(line, &r, &g, &b);
    return (Color){ r, g, b, 255 };
}

// Coloured lines: a stripe along each track cell's connections and a tint on
// its stations' platforms. Only when there is more than one line, so a world
// with one track looks as before. Drawn under movers.
static void DrawTrackLines(void) {
    if (TrackLineCount() < 2) return;
    float size = CELL_SIZE * zoom;
    int z = currentViewZ;
    float thick = fmaxf(1.0f, size * 0.18f);
    for (int s = 0; s < stationCount; s++) {
        const TrainStation* st = &stations[s];
        if (!st->active || st->z != z) continue;
        Color c = TrackLineColor(StationLine(s));
        c.a = 90;
        for (int p = 0; p < st->platformCellCount; p++) {
            float sx = offset.x + st->platformCells[p][0] * size;
            float sy = offset.y + st->platformCells[p][1] * size;
            if (sx < -size || sy < -size || sx > GetScreenWidth() || sy > GetScreenHeight()) continue;
            DrawRectangle((int)sx, (int)sy, (int)ceilf(size), (int)ceilf(size), c);
        }
    }
    int x0 = (int)floorf(-offset.x / size) - 1, y0 = (int)floorf(-offset.y / size) - 1;
    int x1 = x0 + (int)(GetScreenWidth() / size) + 3, y1 = y0 + (int)(GetScreenHeight() / size) + 3;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > gridWidth) x1 = gridWidth;
    if (y1 > gridHeight) y1 = gridHeight;
    static const int dx[] = { 0, 1, 0, -1 }, dy[] = { -1, 0, 1, 0 };
    static const uint8_t dirBit[] = { TRACK_N, TRACK_E, TRACK_S, TRACK_W };
    for (int y = y0; y < y1; y++)
        for (int x = x0; x < x1; x++) {
            if (GRID(x, y, z) != CELL_TRACK) continue;
            Color c = TrackLineColor(TrackLineAt(x, y, z));
            c.a = 200;
            Vector2 mid = { offset.x + (x + 0.5f) * size, offset.y + (y + 0.5f) * size };
            uint8_t conn = TRACK_CONN(x, y, z);
            for (int d = 0; d < 4; d++) {
                if (!(conn & dirBit[d])) continue;
                Vector2 end = { mid.x + dx[d] * size * 0.5f, mid.y + dy[d] * size * 0.5f };
                DrawLineEx(mid, end, thick, c);
            }
            DrawCircleV(mid, thick * 0.5f, c);
        }
}

// Conveyor belts: a dark strip with chevrons that crawl in the belt's direction; lifts and
// chutes a framed shaft with a triangle. Belt blueprints draw the same, see-through and still.
static void DrawCellSpriteTurned(int sprite, Rectangle cell, bool turn90, Color tint);
static void DrawBeltCell(int x, int y, int z, int dir, float phase, unsigned char alpha) {
    int viewZ = currentViewZ;
    float size = CELL_SIZE * zoom;
    if (z > viewZ || z < viewZ - MAX_VISIBLE_DEPTH) return;
    if (z < viewZ && !IsCellVisibleFromAbove(x, y, z + 1, viewZ)) return;
    float sx = offset.x + x * CELL_SIZE * zoom, sy = offset.y + y * CELL_SIZE * zoom;
    if (sx < -size || sy < -size || sx > GetScreenWidth() || sy > GetScreenHeight()) return;
    Color bed = (Color){ 52, 50, 48, alpha }, rim = (Color){ 30, 28, 26, alpha }, mark = (Color){ 150, 140, 110, alpha };
    int dx, dy, dz;
    BeltDirDelta3(dir, &dx, &dy, &dz);
    float inset = size * 0.08f;
    Rectangle r = { sx + inset, sy + inset, size - 2 * inset, size - 2 * inset };
    if (dz != 0) {
        DrawRectangleRec(r, rim);
        DrawRectangleLinesEx(r, fmaxf(1.0f, size * 0.08f), mark);
        float cx = sx + size * 0.5f, cy = sy + size * 0.5f, h = size * 0.22f;
        float s = dz > 0 ? -1.0f : 1.0f;   // screen y of the tip: up = north
        Vector2 tip = { cx, cy + s * h }, l = { cx - h, cy - s * h * 0.6f }, rr = { cx + h, cy - s * h * 0.6f };
        if (s < 0) DrawTriangle(tip, l, rr, mark); else DrawTriangle(tip, rr, l, mark);
        return;
    }
    Color sky = forceDaylight ? WHITE : GetSkyColorForTime(timeOfDay);
    Color light = GetLightColor(x, y, z, sky);
    bed = MultiplyColor(bed, light); bed.a = alpha;
    DrawRectangleRec((Rectangle){ sx, sy, size, size }, bed);   // under the slats, the whole cell like the tile
    // The user's slat tiles (belt-ew1..4): drawn moving east, 1 px a frame, repeating every
    // 4 px (half a cell, the phase's period). South = the same turned 90 degrees; west and
    // north play the frames backwards (the slats are symmetric, so no flip is needed).
    static const int frames[4] = { SPRITE_belt_ew1, SPRITE_belt_ew2, SPRITE_belt_ew3, SPRITE_belt_ew4 };
    int f = (int)(phase * 8.0f) & 3;
    if (dx + dy < 0) f = 3 - f;
    Color tint = MultiplyColor((Color){ 150, 140, 110, 255 }, light);
    tint.a = alpha;
    DrawCellSpriteTurned(frames[f], (Rectangle){ sx, sy, size, size }, dy != 0, tint);
}

static void DrawBelts(void) {
    // Chevron phase in cells: moves at the belt's speed, wraps every half cell
    float phase = fmodf((float)gameTime * beltSpeed * (60.0f / dayLength), 0.5f);
    for (int i = 0; i < beltCount; i++)
        if (belts[i].active) DrawBeltCell(belts[i].x, belts[i].y, belts[i].z, belts[i].dir, phase, 255);
    for (int i = 0; i < MAX_BLUEPRINTS; i++)
        if (blueprints[i].active && blueprints[i].recipeIndex == CONSTRUCTION_BELT)
            DrawBeltCell(blueprints[i].x, blueprints[i].y, blueprints[i].z, blueprints[i].workshopType, 0.0f, 110);
}

// Elevator shafts: a frame on the viewed level; the car as a box when it is on (or
// passing) this level, with its doors open as a gap; elsewhere a mark showing which way
// it is (above: top edge, below: bottom edge).
static void DrawElevators(void) {
    float size = CELL_SIZE * zoom;
    int viewZ = currentViewZ;
    for (int k = 0; k < elevatorCount; k++) {
        const Elevator* e = &elevators[k];
        if (viewZ < e->zMin || viewZ > e->zMax) continue;
        float sx = offset.x + e->x * CELL_SIZE * zoom, sy = offset.y + e->y * CELL_SIZE * zoom;
        if (sx < -size || sy < -size || sx > GetScreenWidth() || sy > GetScreenHeight()) continue;
        float t = fmaxf(1.0f, size * 0.08f);
        DrawRectangleLinesEx((Rectangle){sx, sy, size, size}, t, (Color){90, 90, 100, 255});
        float d = e->z - (float)viewZ;
        if (fabsf(d) < 1.0f) {
            float a = 1.0f - fabsf(d);   // fades in as it arrives
            Color car = (Color){200, 170, 90, (unsigned char)(220 * a)};
            float in = size * 0.12f;
            DrawRectangleRec((Rectangle){sx + in, sy + in, size - 2 * in, size - 2 * in}, car);
            if (e->state == CAR_DOORS && fabsf(d) < 0.01f)
                DrawRectangleRec((Rectangle){sx + size * 0.35f, sy + size - in - t, size * 0.3f, t + in}, (Color){40, 40, 45, 255});
        } else {
            Color mark = (Color){200, 170, 90, 200};
            float my = d > 0 ? sy + t : sy + size - 2 * t;
            DrawRectangleRec((Rectangle){sx + size * 0.25f, my, size * 0.5f, t}, mark);
        }
        if (e->riderCount > 0 && fabsf(d) < 1.0f && size >= 24.0f)
            DrawText(TextFormat("%d", e->riderCount), (int)(sx + size * 0.4f), (int)(sy + size * 0.3f), (int)(size * 0.4f), BLACK);
    }
}

static void DrawTrains(void) {
    float size = CELL_SIZE * zoom;
    int viewZ = currentViewZ;
    Color skyColor = (forceDaylight ? WHITE : GetSkyColorForTime(timeOfDay));

    float margin = size;
    float minScreenX = -margin;
    float maxScreenX = GetScreenWidth() + margin;
    float minScreenY = -margin;
    float maxScreenY = GetScreenHeight() + margin;

    for (int i = 0; i < MAX_TRAINS; i++) {
        Train* t = &trains[i];
        if (!t->active) continue;

        if (t->z > viewZ || t->z < viewZ - MAX_VISIBLE_DEPTH) continue;

        if (t->z < viewZ) {
            int cellX = (int)(t->x / CELL_SIZE);
            int cellY = (int)(t->y / CELL_SIZE);
            if (!IsCellVisibleFromAbove(cellX, cellY, t->z + 1, viewZ)) continue;
        }

        float sx = roundf(offset.x + t->x * zoom);
        float sy = roundf(offset.y + t->y * zoom);

        if (sx < minScreenX || sx > maxScreenX || sy < minScreenY || sy > maxScreenY) continue;

        Color trainColor = WHITE;
        // Several lines: each car gets a border in its line's colour (drawn behind it)
        bool lineBorder = TrackLineCount() > 1;
        Color borderColor = lineBorder ? TrackLineColor(TrainLine(i)) : BLANK;
        if (t->z < viewZ) {
            trainColor = MultiplyColor(trainColor, GetDepthTint(t->z, viewZ));
            trainColor = FloorDarkenTint(trainColor);
        }
        {
            int cellX = (int)(t->x / CELL_SIZE);
            int cellY = (int)(t->y / CELL_SIZE);
            trainColor = MultiplyColor(trainColor, GetLightColor(cellX, cellY, t->z, skyColor));
        }

        // Compute rotation from travel direction (sprite faces west by default)
        float rotation = 0;
        int dx = t->cellX - t->prevCellX;
        int dy = t->cellY - t->prevCellY;
        if (dx == 1 && dy == 0) rotation = 180;       // East
        else if (dx == -1 && dy == 0) rotation = 0;   // West
        else if (dx == 0 && dy == -1) rotation = 90;   // North
        else if (dx == 0 && dy == 1) rotation = 270;  // South

        float trainSize = size * 0.9f;
        float borderSize = trainSize * 1.25f;
        if (lineBorder) DrawRectangle((int)(sx - borderSize / 2), (int)(sy - borderSize / 2),
                                      (int)ceilf(borderSize), (int)ceilf(borderSize), borderColor);
        Rectangle src = SpriteGetRect(SPRITE_train_loc);
        Rectangle dest = { sx, sy, trainSize, trainSize };
        Vector2 origin = { trainSize / 2, trainSize / 2 };
        DrawTexturePro(atlas, src, dest, origin, rotation, trainColor);

        // Draw trailing cars
        // Chain: loco = prevCell→cellX, car0 = trail[0]→prevCell, car k = trail[k]→trail[k-1]
        for (int c = 0; c < t->trailCount; c++) {
            float carFromX = t->trailCellX[c] * CELL_SIZE + CELL_SIZE * 0.5f;
            float carFromY = t->trailCellY[c] * CELL_SIZE + CELL_SIZE * 0.5f;
            float carToX, carToY;
            if (c == 0) {
                carToX = t->prevCellX * CELL_SIZE + CELL_SIZE * 0.5f;
                carToY = t->prevCellY * CELL_SIZE + CELL_SIZE * 0.5f;
            } else {
                carToX = t->trailCellX[c - 1] * CELL_SIZE + CELL_SIZE * 0.5f;
                carToY = t->trailCellY[c - 1] * CELL_SIZE + CELL_SIZE * 0.5f;
            }
            float carX = carFromX + (carToX - carFromX) * t->progress;
            float carY = carFromY + (carToY - carFromY) * t->progress;

            float csx = roundf(offset.x + carX * zoom);
            float csy = roundf(offset.y + carY * zoom);
            if (csx < minScreenX || csx > maxScreenX || csy < minScreenY || csy > maxScreenY) continue;

            // Car rotation: direction from trail[c] toward the car in front
            int aheadX = (c == 0) ? t->prevCellX : t->trailCellX[c - 1];
            int aheadY = (c == 0) ? t->prevCellY : t->trailCellY[c - 1];
            int cdx = aheadX - t->trailCellX[c];
            int cdy = aheadY - t->trailCellY[c];
            float carRot = 0;
            if (cdx == 1 && cdy == 0) carRot = 180;
            else if (cdx == -1 && cdy == 0) carRot = 0;
            else if (cdx == 0 && cdy == -1) carRot = 90;
            else if (cdx == 0 && cdy == 1) carRot = 270;

            Color carColor = trainColor;
            if (lineBorder) DrawRectangle((int)(csx - borderSize / 2), (int)(csy - borderSize / 2),
                                          (int)ceilf(borderSize), (int)ceilf(borderSize), borderColor);
            Rectangle cartSrc = SpriteGetRect(SPRITE_train_cart);
            Rectangle cartDest = { csx, csy, trainSize, trainSize };
            Vector2 cartOrigin = { trainSize / 2, trainSize / 2 };
            DrawTexturePro(atlas, cartSrc, cartDest, cartOrigin, carRot, carColor);
        }

        // Collect screen positions for each vehicle (loco + trailing cars)
        // Use carCount (not trailCount) so distribution is stable even before trail fills up
        int totalVehicles = t->carCount;
        if (totalVehicles < 1) totalVehicles = 1;
        float vehicleScreenX[MAX_TRAIL_LENGTH + 1];
        float vehicleScreenY[MAX_TRAIL_LENGTH + 1];
        vehicleScreenX[0] = sx;  // locomotive
        vehicleScreenY[0] = sy;
        for (int c = 0; c < totalVehicles - 1; c++) {
            if (c < t->trailCount) {
                float carFromX = t->trailCellX[c] * CELL_SIZE + CELL_SIZE * 0.5f;
                float carFromY = t->trailCellY[c] * CELL_SIZE + CELL_SIZE * 0.5f;
                float carToX2, carToY2;
                if (c == 0) {
                    carToX2 = t->prevCellX * CELL_SIZE + CELL_SIZE * 0.5f;
                    carToY2 = t->prevCellY * CELL_SIZE + CELL_SIZE * 0.5f;
                } else {
                    carToX2 = t->trailCellX[c - 1] * CELL_SIZE + CELL_SIZE * 0.5f;
                    carToY2 = t->trailCellY[c - 1] * CELL_SIZE + CELL_SIZE * 0.5f;
                }
                float cx2 = carFromX + (carToX2 - carFromX) * t->progress;
                float cy2 = carFromY + (carToY2 - carFromY) * t->progress;
                vehicleScreenX[c + 1] = roundf(offset.x + cx2 * zoom);
                vehicleScreenY[c + 1] = roundf(offset.y + cy2 * zoom);
            } else {
                // Trail not yet populated for this car — place at locomotive
                vehicleScreenX[c + 1] = sx;
                vehicleScreenY[c + 1] = sy;
            }
        }

        // Draw riding movers distributed across vehicles
        for (int r = 0; r < t->ridingCount; r++) {
            int mIdx = t->ridingMovers[r];
            if (mIdx < 0 || mIdx >= moverCount || !movers[mIdx].active) continue;

            int vehicleIdx = r % totalVehicles;
            int seatInVehicle = r / totalVehicles;
            float riderOffY = -size * 0.15f * (seatInVehicle + 1);
            float rsx = vehicleScreenX[vehicleIdx];
            float rsy = vehicleScreenY[vehicleIdx] + riderOffY;

            Color riderColor = WHITE;
            if (t->z < viewZ) {
                riderColor = MultiplyColor(riderColor, GetDepthTint(t->z, viewZ));
                riderColor = FloorDarkenTint(riderColor);
            }
            riderColor = MultiplyColor(riderColor, GetLightColor(
                (int)(t->x / CELL_SIZE), (int)(t->y / CELL_SIZE), t->z, skyColor));

            float moverSize = size * MOVER_SIZE;
            Rectangle moverSrc = SpriteGetRect(SPRITE_head);
            Rectangle moverDest = { rsx - moverSize/2, rsy - moverSize/2, moverSize, moverSize };
            FastSprite(atlas, moverSrc, moverDest, riderColor);

            // Draw carried item above rider
            DrawCarriedItem(&movers[mIdx], rsx, rsy, viewZ, skyColor);
        }
    }

    // Draw station markers on track cells adjacent to platforms
    for (int i = 0; i < stationCount; i++) {
        TrainStation* st = &stations[i];
        if (!st->active) continue;
        if (st->z > viewZ || st->z < viewZ - MAX_VISIBLE_DEPTH) continue;

        if (st->z < viewZ) {
            if (!IsCellVisibleFromAbove(st->trackX, st->trackY, st->z + 1, viewZ)) continue;
        }

        float sx = roundf(offset.x + (st->trackX + 0.5f) * size);
        float sy = roundf(offset.y + (st->trackY + 0.5f) * size);

        if (sx < minScreenX || sx > maxScreenX || sy < minScreenY || sy > maxScreenY) continue;

        Color markerColor = (Color){ 80, 200, 255, 180 };
        if (st->z < viewZ) {
            markerColor = MultiplyColor(markerColor, GetDepthTint(st->z, viewZ));
            markerColor = FloorDarkenTint(markerColor);
        }
        markerColor = MultiplyColor(markerColor, GetLightColor(st->trackX, st->trackY, st->z, skyColor));

        float dotSize = size * 0.4f;
        Rectangle dotSrc = SpriteGetRect(SPRITE_middle_dot);
        Rectangle dotDest = { sx - dotSize/2, sy - dotSize/2, dotSize, dotSize };
        FastSprite(atlas, dotSrc, dotDest, markerColor);
    }
}

static void DrawJobLines(void) {
    if (!showJobLines) return;

    for (int i = 0; i < moverCount; i++) {
        Mover* m = &movers[i];
        if (!m->active) continue;
        if (m->currentJobId < 0) continue;

        Job* job = GetJob(m->currentJobId);
        if (!job || !job->active) continue;

        float msx = offset.x + m->x * zoom;
        float msy = offset.y + m->y * zoom;

        Color color = YELLOW;
        switch (job->type) {
            case JOBTYPE_MINE:
            case JOBTYPE_CHANNEL:
            case JOBTYPE_DIG_RAMP:
            case JOBTYPE_REMOVE_FLOOR:
            case JOBTYPE_REMOVE_RAMP:
            case JOBTYPE_CHOP:
            case JOBTYPE_GATHER_SAPLING:
            case JOBTYPE_PLANT_SAPLING:
                color = SKYBLUE;
                if (job->targetMineX >= 0) {
                    DrawLineToTile(msx, msy, job->targetMineX, job->targetMineY, job->targetMineZ, color);
                }
                break;
            case JOBTYPE_BUILD:
                color = GREEN;
                if (job->targetBlueprint >= 0 && job->targetBlueprint < MAX_BLUEPRINTS) {
                    Blueprint* bp = &blueprints[job->targetBlueprint];
                    if (bp->active) {
                        DrawLineToTile(msx, msy, bp->x, bp->y, bp->z, color);
                    }
                }
                break;
            case JOBTYPE_HAUL:
            case JOBTYPE_CLEAR:
            case JOBTYPE_HAUL_TO_BLUEPRINT: {
                color = YELLOW;
                if (job->step == STEP_MOVING_TO_PICKUP || job->step == STEP_CARRYING) {
                    if (job->targetItem >= 0 && items[job->targetItem].active) {
                        Item* item = &items[job->targetItem];
                        int itemX = (int)(item->x / CELL_SIZE);
                        int itemY = (int)(item->y / CELL_SIZE);
                        DrawLineToTile(msx, msy, itemX, itemY, (int)item->z, color);
                    }
                }
                if (job->step == STEP_CARRYING) {
                    if (job->type == JOBTYPE_HAUL && job->targetStockpile >= 0) {
                        DrawLineToTile(msx, msy, job->targetSlotX, job->targetSlotY, (int)m->z, color);
                    } else if (job->type == JOBTYPE_HAUL_TO_BLUEPRINT && job->targetBlueprint >= 0) {
                        Blueprint* bp = &blueprints[job->targetBlueprint];
                        if (bp->active) {
                            DrawLineToTile(msx, msy, bp->x, bp->y, bp->z, color);
                        }
                    }
                }
                break;
            }
            case JOBTYPE_CRAFT: {
                color = ORANGE;
                if (job->step == CRAFT_STEP_MOVING_TO_INPUT || job->step == CRAFT_STEP_PICKING_UP) {
                    if (job->targetItem >= 0 && items[job->targetItem].active) {
                        Item* item = &items[job->targetItem];
                        int itemX = (int)(item->x / CELL_SIZE);
                        int itemY = (int)(item->y / CELL_SIZE);
                        DrawLineToTile(msx, msy, itemX, itemY, (int)item->z, color);
                    }
                } else if (job->step == CRAFT_STEP_MOVING_TO_FUEL || job->step == CRAFT_STEP_PICKING_UP_FUEL) {
                    if (job->fuelItem >= 0 && items[job->fuelItem].active) {
                        Item* fuelItem = &items[job->fuelItem];
                        int fuelX = (int)(fuelItem->x / CELL_SIZE);
                        int fuelY = (int)(fuelItem->y / CELL_SIZE);
                        DrawLineToTile(msx, msy, fuelX, fuelY, (int)fuelItem->z, color);
                    }
                } else if (job->targetWorkshop >= 0 && job->targetWorkshop < MAX_WORKSHOPS) {
                    Workshop* ws = &workshops[job->targetWorkshop];
                    if (ws->active) {
                        DrawLineToTile(msx, msy, ws->workTileX, ws->workTileY, ws->z, color);
                    }
                }
                break;
            }
            default:
                break;
        }
    }
}

// Thrown things (throwing.c): a shadow on the ground under it, the item raised above the shadow
// by its height (half a cell per level: enough to read the arc from above)
static void DrawThrownItems(Color skyColor) {
    float size = CELL_SIZE * zoom;
    int viewZ = currentViewZ;
    for (int f = 0; f < ThrowFlightCount(); f++) {
        int idx, shadowZ;
        float x, y, h;
        if (!ThrowFlightInfo(f, &idx, &x, &y, &h, &shadowZ)) continue;
        if (shadowZ > viewZ || shadowZ < viewZ - MAX_VISIBLE_DEPTH) continue;
        int cx = (int)x, cy = (int)y;
        if (shadowZ < viewZ && !IsCellVisibleFromAbove(cx, cy, shadowZ + 1, viewZ)) continue;
        float sx = offset.x + x * size, sy = offset.y + y * size;
        // Shadow: smaller and fainter the higher it is
        float sh = size * (0.45f - fminf(h, 4.0f) * 0.05f);
        unsigned char a = (unsigned char)(110.0f / (1.0f + h * 0.5f));
        FastSprite(atlas, SpriteGetRect(SPRITE_middle_dot), (Rectangle){ sx - sh / 2, sy - sh / 2, sh, sh }, (Color){ 0, 0, 0, a });
        // The item
        Item* item = &items[idx];
        int sprite = ItemSpriteForTypeMaterial(item->type, item->material);
        float itemSize = size * ITEM_SIZE_GROUND;
        float lift = h * size * 0.5f;
        Color lightTint = GetLightColor(cx, cy, shadowZ, skyColor);
        Color tint = MultiplyColor(MaterialTint((MaterialType)item->material), lightTint);
        tint = MultiplyColor(tint, ItemTypeTint(item->type));
        if (shadowZ < viewZ) tint = MultiplyColor(tint, GetDepthTint(shadowZ, viewZ));
        FastSprite(atlas, SpriteGetRect(sprite), (Rectangle){ sx - itemSize / 2, sy - lift - itemSize / 2, itemSize, itemSize }, tint);
    }
}

static void DrawItems(void) {
    float size = CELL_SIZE * zoom;
    int viewZ = currentViewZ;
    Color skyColor = (forceDaylight ? WHITE : GetSkyColorForTime(timeOfDay));
    float screenW = (float)GetScreenWidth(), screenH = (float)GetScreenHeight();

    for (int i = 0; i < itemHighWaterMark; i++) {
        Item* item = &items[i];
        if (!item->active) continue;
        if (item->state == ITEM_CARRIED) continue;
        if (item->state == ITEM_IN_STOCKPILE) continue;
        if (item->state == ITEM_IN_FLIGHT) continue;   // DrawThrownItems

        int itemZ = (int)item->z;
        if (itemZ > viewZ || itemZ < viewZ - MAX_VISIBLE_DEPTH) continue;

        // Off screen (one cell of margin covers the sprite and its border): nothing to draw.
        // A big map holds tens of thousands of loose items, mostly outside the view.
        {
            float px = offset.x + item->x * zoom, py = offset.y + item->y * zoom;
            if (px < -size || py < -size || px > screenW + size || py > screenH + size) continue;
        }

        int cellX = (int)(item->x / CELL_SIZE);
        int cellY = (int)(item->y / CELL_SIZE);

        // Visibility check for items below current view
        if (itemZ < viewZ) {
            if (!IsCellVisibleFromAbove(cellX, cellY, itemZ + 1, viewZ)) continue;
        }

        float sx = offset.x + item->x * zoom;
        float sy = offset.y + item->y * zoom;

        int sprite = ItemSpriteForTypeMaterial(item->type, item->material);
        float itemSize = size * ITEM_SIZE_GROUND;
        Rectangle src = SpriteGetRect(sprite);
        Rectangle dest = { sx - itemSize/2, sy - itemSize/2, itemSize, itemSize };

        Color lightTint = GetLightColor(cellX, cellY, itemZ, skyColor);
        Color tint = MultiplyColor(MaterialTint((MaterialType)item->material), lightTint);
        tint = MultiplyColor(tint, ItemTypeTint(item->type));
        if (item->reservedBy >= 0) {
            tint = MultiplyColor(tint, (Color){200, 200, 200, 255});
        }
        // Apply depth tinting
        if (itemZ < viewZ) {
            tint = MultiplyColor(tint, GetDepthTint(itemZ, viewZ));
            tint = FloorDarkenTint(tint);
        }
        Color borderTint = MultiplyColor(ItemBorderTint(item->type), lightTint);
        if (itemZ < viewZ) {
            borderTint = MultiplyColor(borderTint, GetDepthTint(itemZ, viewZ));
            borderTint = FloorDarkenTint(borderTint);
        }
        if (ItemUsesBorder(item->type)) {
            DrawItemWithBorder(sprite, dest, tint, borderTint);
        } else {
            FastSprite(atlas, src, dest, tint);
        }
    }
    DrawThrownItems(skyColor);
}

static void DrawLightSources(void) {
    float size = CELL_SIZE * zoom;
    int viewZ = currentViewZ;

    for (int i = 0; i < lightSourceCount; i++) {
        LightSource* src = &lightSources[i];
        if (!src->active) continue;

        int srcZ = src->z;
        if (srcZ > viewZ || srcZ < viewZ - MAX_VISIBLE_DEPTH) continue;

        // Visibility check for light sources below current view
        if (srcZ < viewZ) {
            if (!IsCellVisibleFromAbove(src->x, src->y, srcZ + 1, viewZ)) continue;
        }

        // Convert cell position to screen position (center of cell)
        float sx = offset.x + (src->x + 0.5f) * size;
        float sy = offset.y + (src->y + 0.5f) * size;

        // Use middle-dot sprite
        int sprite = SPRITE_middle_dot;
        float torchSize = size * 0.6f;  // 60% of cell size for visibility
        Rectangle spriteRect = SpriteGetRect(sprite);
        Rectangle dest = { sx - torchSize/2, sy - torchSize/2, torchSize, torchSize };

        // Tint the sprite with the light source's color
        Color tint = {src->r, src->g, src->b, 255};
        
        // Apply depth tinting if below current view level
        if (srcZ < viewZ) {
            tint = MultiplyColor(tint, GetDepthTint(srcZ, viewZ));
            tint = FloorDarkenTint(tint);
        }

        FastSprite(atlas, spriteRect, dest, tint);
    }
}

static void DrawGatherZones(void) {
    float size = CELL_SIZE * zoom;
    int viewZ = currentViewZ;

    for (int i = 0; i < MAX_GATHER_ZONES; i++) {
        GatherZone* gz = &gatherZones[i];
        if (!gz->active) continue;
        if (gz->z > viewZ || gz->z < viewZ - MAX_VISIBLE_DEPTH) continue;

        // Simple visibility: skip if any cell in the zone is blocked
        bool belowView = gz->z < viewZ;
        if (belowView && !IsCellVisibleFromAbove(gz->x, gz->y, gz->z + 1, viewZ)) continue;

        float sx = offset.x + gz->x * size;
        float sy = offset.y + gz->y * size;
        float w = gz->width * size;
        float h = gz->height * size;

        Color fill = (Color){255, 180, 50, 40};
        Color outline = (Color){255, 180, 50, 180};
        if (belowView) {
            Color dt = GetDepthTint(gz->z, viewZ);
            fill = MultiplyColor(fill, dt);
            outline = MultiplyColor(outline, dt);
        }
        DrawRectangle((int)sx, (int)sy, (int)w, (int)h, fill);
        DrawRectangleLinesEx((Rectangle){sx, sy, w, h}, 2.0f, outline);
    }
}

static void DrawStockpileTiles(void) {
    float size = CELL_SIZE * zoom;
    int viewZ = currentViewZ;
    Color skyColor = (forceDaylight ? WHITE : GetSkyColorForTime(timeOfDay));

    for (int i = 0; i < stockpileHighWater; i++) {
        Stockpile* sp = &stockpiles[i];
        if (!sp->active) continue;
        if (sp->z > viewZ || sp->z < viewZ - MAX_VISIBLE_DEPTH) continue;

        // Visibility check for stockpiles below current view
        bool belowView = sp->z < viewZ;

        for (int dy = 0; dy < sp->height; dy++) {
            for (int dx = 0; dx < sp->width; dx++) {
                int slotIdx = dy * sp->width + dx;
                if (!sp->cells[slotIdx]) continue;

                int gx = sp->x + dx;
                int gy = sp->y + dy;

                if (belowView && !IsCellVisibleFromAbove(gx, gy, sp->z + 1, viewZ)) continue;

                float sx = offset.x + gx * size;
                float sy = offset.y + gy * size;

                Rectangle src = SpriteGetRect(SPRITE_stockpile);
                Rectangle dest = { sx, sy, size, size };
                Color lightTint = GetLightColor(gx, gy, sp->z, skyColor);
                Color tint = MultiplyColor(WHITE, lightTint);
                if (belowView) {
                    tint = MultiplyColor(tint, GetDepthTint(sp->z, viewZ));
                    tint = FloorDarkenTint(tint);
                }
                FastSprite(atlas, src, dest, tint);

                if (i == hoveredStockpile) {
                    float pulse = (sinf(GetTime() * 4.0f) + 1.0f) * 0.5f;
                    unsigned char alpha = (unsigned char)(40 + pulse * 60);
                    DrawRectangle((int)sx, (int)sy, (int)size, (int)size, (Color){100, 255, 100, alpha});
                }
            }
        }

        if (IsStockpileOverfull(i)) {
            float sx = offset.x + sp->x * size;
            float sy = offset.y + sp->y * size;
            float w = sp->width * size;
            float h = sp->height * size;
            DrawRectangleLinesEx((Rectangle){sx, sy, w, h}, 2.0f, RED);
        }
    }
}

static void DrawStockpileItems(void) {
    float size = CELL_SIZE * zoom;
    int viewZ = currentViewZ;
    Color skyColor = (forceDaylight ? WHITE : GetSkyColorForTime(timeOfDay));

    for (int i = 0; i < stockpileHighWater; i++) {
        Stockpile* sp = &stockpiles[i];
        if (!sp->active) continue;
        if (sp->z > viewZ || sp->z < viewZ - MAX_VISIBLE_DEPTH) continue;

        bool belowView = sp->z < viewZ;

        for (int dy = 0; dy < sp->height; dy++) {
            for (int dx = 0; dx < sp->width; dx++) {
                int slotIdx = dy * sp->width + dx;
                if (!sp->cells[slotIdx]) continue;

                int gx = sp->x + dx;
                int gy = sp->y + dy;

                // Check if slot has a container or bare items
                int slotItemIdx = sp->slots[slotIdx];
                bool isContainer = slotItemIdx >= 0 && slotItemIdx < MAX_ITEMS
                    && items[slotItemIdx].active && ItemIsContainer(items[slotItemIdx].type);

                if (!isContainer && sp->slotCounts[slotIdx] <= 0) continue;
                if (isContainer && sp->slots[slotIdx] < 0) continue;

                if (belowView && !IsCellVisibleFromAbove(gx, gy, sp->z + 1, viewZ)) continue;

                float sx = offset.x + gx * size;
                float sy = offset.y + gy * size;

                Color lightTint = GetLightColor(gx, gy, sp->z, skyColor);

                if (isContainer) {
                    // Draw container sprite (single, larger)
                    ItemType ctype = items[slotItemIdx].type;
                    int sprite = ItemSpriteForTypeMaterial(ctype, items[slotItemIdx].material);
                    float itemSize = size * ITEM_SIZE_STOCKPILE * 1.2f;
                    Color tint = MultiplyColor(MaterialTint((MaterialType)items[slotItemIdx].material), lightTint);
                    tint = MultiplyColor(tint, ItemTypeTint(ctype));
                    Color borderTint = MultiplyColor(ItemBorderTint(ctype), lightTint);
                    if (belowView) {
                        tint = MultiplyColor(tint, GetDepthTint(sp->z, viewZ));
                        tint = FloorDarkenTint(tint);
                        borderTint = MultiplyColor(borderTint, GetDepthTint(sp->z, viewZ));
                        borderTint = FloorDarkenTint(borderTint);
                    }
                    float itemX = sx + size * 0.5f - itemSize * 0.5f;
                    float itemY = sy + size * 0.5f - itemSize * 0.5f;
                    Rectangle destItem = { itemX, itemY, itemSize, itemSize };
                    if (ItemUsesBorder(ctype)) {
                        DrawItemWithBorder(sprite, destItem, tint, borderTint);
                    } else {
                        Rectangle srcItem = SpriteGetRect(sprite);
                        FastSprite(atlas, srcItem, destItem, tint);
                    }
                } else {
                    // Draw bare item stacks (existing logic)
                    int count = sp->slotCounts[slotIdx];
                    ItemType type = sp->slotTypes[slotIdx];
                    int sprite = ItemSpriteForTypeMaterial(type, sp->slotMaterials[slotIdx]);
                    int visibleCount = count > 5 ? 5 : count;
                    float itemSize = size * ITEM_SIZE_STOCKPILE;
                    float stackOffset = size * 0.08f;
                    Color tint = MultiplyColor(MaterialTint((MaterialType)sp->slotMaterials[slotIdx]), lightTint);
                    tint = MultiplyColor(tint, ItemTypeTint(type));
                    Color borderTint = MultiplyColor(ItemBorderTint(type), lightTint);
                    if (belowView) {
                        tint = MultiplyColor(tint, GetDepthTint(sp->z, viewZ));
                        tint = FloorDarkenTint(tint);
                        borderTint = MultiplyColor(borderTint, GetDepthTint(sp->z, viewZ));
                        borderTint = FloorDarkenTint(borderTint);
                    }

                    for (int s = 0; s < visibleCount; s++) {
                        float itemX = sx + size * 0.5f - itemSize * 0.5f - s * stackOffset;
                        float itemY = sy + size * 0.5f - itemSize * 0.5f - s * stackOffset;
                        Rectangle destItem = { itemX, itemY, itemSize, itemSize };
                        if (ItemUsesBorder(type)) {
                            DrawItemWithBorder(sprite, destItem, tint, borderTint);
                        } else {
                            Rectangle srcItem = SpriteGetRect(sprite);
                            FastSprite(atlas, srcItem, destItem, tint);
                        }
                    }
                }
            }
        }
    }
}

// Pipes (pipes.h, the drain spike): your pipe-* tiles in two layers. The pipe's walls in clay,
// then the same shape's rail-* (which fills the pipe exactly) as what's inside: murky drain
// water when that drain reaches an outlet, nothing when it doesn't; a flush runs down it as a
// bright blob. A pipe joins its N/E/S/W drain
// neighbours like a railing. On bare ground pipes show; under a constructed floor only with
// the pipeOverlay setting. An outlet gets a dark dot, a valve a square (green open, red shut).
// An atlas sprite centred in a cell, turned 90 degrees when asked (for tiles drawn along N-S:
// the pump, valves); the user's tiles (2026-11-26)
static void DrawCellSpriteTurned(int sprite, Rectangle cell, bool turn90, Color tint) {
    Rectangle src = SpriteGetRect(sprite);
    Rectangle dest = { cell.x + cell.width * 0.5f, cell.y + cell.height * 0.5f, cell.width, cell.height };
    DrawTexturePro(atlas, src, dest, (Vector2){ cell.width * 0.5f, cell.height * 0.5f }, turn90 ? 90.0f : 0.0f, tint);
}

static int PipeSpriteFor(int mask, bool inner) {
    static const int pipeSprites[16] = {   // bit 1 N, 2 E, 4 S, 8 W
        [0]  = SPRITE_pipe_ew,   [1]  = SPRITE_pipe_ns,   [2]  = SPRITE_pipe_ew,   [3]  = SPRITE_pipe_ne,
        [4]  = SPRITE_pipe_ns,   [5]  = SPRITE_pipe_ns,   [6]  = SPRITE_pipe_es,   [7]  = SPRITE_pipe_nes,
        [8]  = SPRITE_pipe_ew,   [9]  = SPRITE_pipe_nw,   [10] = SPRITE_pipe_ew,   [11] = SPRITE_pipe_new,
        [12] = SPRITE_pipe_sw,   [13] = SPRITE_pipe_nsw,  [14] = SPRITE_pipe_esw,  [15] = SPRITE_pipe_nesw,
    };
    static const int railSprites[16] = {
        [0]  = SPRITE_rail_ew,   [1]  = SPRITE_rail_ns,   [2]  = SPRITE_rail_ew,   [3]  = SPRITE_rail_ne,
        [4]  = SPRITE_rail_ns,   [5]  = SPRITE_rail_ns,   [6]  = SPRITE_rail_es,   [7]  = SPRITE_rail_nes,
        [8]  = SPRITE_rail_ew,   [9]  = SPRITE_rail_nw,   [10] = SPRITE_rail_ew,   [11] = SPRITE_rail_new,
        [12] = SPRITE_rail_sw,   [13] = SPRITE_rail_nsw,  [14] = SPRITE_rail_esw,  [15] = SPRITE_rail_nesw,
    };
    return inner ? railSprites[mask & 15] : pipeSprites[mask & 15];
}

// A drain blueprint at (x, y, z): the pipe as it will be (drawn faint, joins like a pipe)
static bool PipeBlueprintAt(int x, int y, int z) {
    if (x < 0 || y < 0 || x >= gridWidth || y >= gridHeight) return false;
    int bi = GetBlueprintAt(x, y, z);
    return bi >= 0 && (blueprints[bi].recipeIndex == CONSTRUCTION_DRAIN || blueprints[bi].recipeIndex == CONSTRUCTION_DRAIN_OUTLET);
}

static bool PipeDrainOrPlanned(int x, int y, int z) {
    return (GetPipe(x, y, z) & PIPE_DRAIN) || PipeBlueprintAt(x, y, z);
}

// A water pipe joins its water-pipe neighbours (drains and water pipes are separate networks)
static int PipeSupplyMask(int x, int y, int z) {
    return ((GetPipe(x, y - 1, z) & PIPE_SUPPLY) ? 1 : 0) | ((GetPipe(x + 1, y, z) & PIPE_SUPPLY) ? 2 : 0)
         | ((GetPipe(x, y + 1, z) & PIPE_SUPPLY) ? 4 : 0) | ((GetPipe(x - 1, y, z) & PIPE_SUPPLY) ? 8 : 0);
}

static int PipeDrainMask(int x, int y, int z) {
    return (PipeDrainOrPlanned(x, y - 1, z) ? 1 : 0) | (PipeDrainOrPlanned(x + 1, y, z) ? 2 : 0)
         | (PipeDrainOrPlanned(x, y + 1, z) ? 4 : 0) | (PipeDrainOrPlanned(x - 1, y, z) ? 8 : 0);
}

// Flushes running down the drain: a bright blob ~3 cells long moving from the fixture to the
// outlet at PIPE_PULSE_SPEED, its tail fading (pipes.h, drawing only)
static void DrawPipePulses(Color skyColor) {
    float size = CELL_SIZE * zoom;
    int z = currentViewZ;
    const float tailCells = 3.0f;
    for (int k = 0; k < PIPE_PULSE_MAX; k++) {
        PipePulse* p = &pipePulses[k];
        if (!p->active) continue;
        float head = (float)(gameTime - p->start) * PIPE_PULSE_SPEED;
        if (head > p->len + tailCells) { p->active = false; continue; }
        for (int i = 0; i < p->len; i++) {
            float behind = head - (float)i;
            if (behind < 0.0f || behind > tailCells || p->z[i] != z) continue;
            if (HAS_FLOOR(p->x[i], p->y[i], z) && !pipeOverlay) continue;
            unsigned char a = (unsigned char)(255.0f * (1.0f - behind / tailCells));
            Color c = MultiplyColor((Color){ 120, 190, 245, 255 }, GetLightColor(p->x[i], p->y[i], z, skyColor));
            c.a = a;
            Rectangle dest = { offset.x + p->x[i] * size, offset.y + p->y[i] * size, size, size };
            FastSprite(atlas, SpriteGetRect(PipeSpriteFor(PipeDrainMask(p->x[i], p->y[i], z), true)), dest, c);
        }
    }
}

// Levers and pressure plates on the viewed level (placeholder shapes until they have sprites),
// and their links: every link with the linksOverlay setting, else those of the mechanism under
// the mouse. A link is a line to its door or valve; a dashed end = told to lock, still waiting.
static void DrawMechanisms(void) {
    int z = currentViewZ;
    float size = CELL_SIZE * zoom;
    Vector2 g = ScreenToGrid(GetMousePosition());
    int hover = MechanismAt((int)g.x, (int)g.y, z);
    int shown = linkingMechanismIdx >= 0 ? linkingMechanismIdx
              : (selection.kind == SEL_MECHANISM && SelectionValid()) ? selection.idx : -1;
    if (linkingMechanismIdx >= 0 && MechTargetName((int)g.x, (int)g.y, z)) {   // a door / valve to click
        Rectangle t = { offset.x + (int)g.x * size, offset.y + (int)g.y * size, size, size };
        DrawRectangleLinesEx(t, 3.0f, MechLinked(linkingMechanismIdx, (int)g.x, (int)g.y, z) ? (Color){ 230, 80, 60, 255 } : (Color){ 90, 230, 110, 255 });
    }
    for (int i = 0; i < MAX_MECHANISMS; i++) {
        Mechanism* m = &mechanisms[i];
        if (m->kind == MECH_NONE || m->z != z) continue;
        Rectangle r = { offset.x + m->x * size, offset.y + m->y * size, size, size };
        // the user's tiles, lit like the ground they stand on: a plate raised or pressed, a lever off or on
        Color sky = forceDaylight ? WHITE : GetSkyColorForTime(timeOfDay);
        int sprite = m->kind == MECH_PLATE ? (m->on ? SPRITE_plate_pressed : SPRITE_plate_up)
                                           : (m->on ? SPRITE_lever_on : SPRITE_lever_off);
        FastSprite(atlas, SpriteGetRect(sprite), r, GetLightColor(m->x, m->y, m->z, sky));
    }
    for (int l = 0; l < MAX_MECH_LINKS; l++) {
        MechLink* k = &mechLinks[l];
        if (k->src < 0) continue;
        Mechanism* m = &mechanisms[k->src];
        if (!linksOverlay && k->src != hover && k->src != shown) continue;
        if (m->z != z && k->z != z) continue;
        Vector2 a = { offset.x + (m->x + 0.5f) * size, offset.y + (m->y + 0.5f) * size };
        Vector2 b = { offset.x + (k->x + 0.5f) * size, offset.y + (k->y + 0.5f) * size };
        Color c = k->invert ? (Color){ 230, 120, 230, 200 } : (Color){ 250, 220, 90, 200 };
        DrawLineEx(a, b, size * 0.06f > 1.0f ? size * 0.06f : 1.0f, c);
        DrawRectangleLinesEx((Rectangle){ b.x - size * 0.45f, b.y - size * 0.45f, size * 0.9f, size * 0.9f }, 2.0f,
                             MechLockWaiting(k->x, k->y, k->z) ? (Color){ 230, 70, 50, 230 } : c);
    }
}

static void DrawPipes(void) {
    if (PipeCellCount() == 0) return;
    float size = CELL_SIZE * zoom;
    int z = currentViewZ;
    if (z < 0 || z >= gridDepth) return;
    Color skyColor = (forceDaylight ? WHITE : GetSkyColorForTime(timeOfDay));
    int x0 = (int)floorf(-offset.x / size) - 1, y0 = (int)floorf(-offset.y / size) - 1;
    int x1 = x0 + (int)(GetScreenWidth() / size) + 3, y1 = y0 + (int)(GetScreenHeight() / size) + 3;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > gridWidth) x1 = gridWidth;
    if (y1 > gridHeight) y1 = gridHeight;
    for (int y = y0; y < y1; y++)
        for (int x = x0; x < x1; x++) {
            uint8_t b = PIPE(x, y, z);
            if (!(b & (PIPE_DRAIN | PIPE_SUPPLY))) continue;
            if (HAS_FLOOR(x, y, z) && !pipeOverlay) continue;   // laid in a floor: hidden
            bool drain = (b & PIPE_DRAIN) != 0;   // a cell with both draws as its drain
            int mask = drain ? PipeDrainMask(x, y, z) : PipeSupplyMask(x, y, z);
            Color light = GetLightColor(x, y, z, skyColor);
            Rectangle dest = { offset.x + x * size, offset.y + y * size, size, size };
            FastSprite(atlas, SpriteGetRect(PipeSpriteFor(mask, false)), dest, MultiplyColor((Color){ 176, 112, 78, 255 }, light));
            if (drain && PipeDrainConnected(x, y, z))
                FastSprite(atlas, SpriteGetRect(PipeSpriteFor(mask, true)), dest, MultiplyColor((Color){ 96, 128, 132, 255 }, light));   // murky drain water
            if (!drain && (PIPE_CONN(x, y, z) & PIPE_CONN_SUPPLY))   // a water pipe with a way through: clean water
                FastSprite(atlas, SpriteGetRect(PipeSpriteFor(mask, true)), dest, MultiplyColor((Color){ 80, 150, 220, 255 }, light));
            float cx = dest.x + size * 0.5f, cy = dest.y + size * 0.5f;
            if (b & PIPE_END) DrawCircleV((Vector2){ cx, cy }, size * 0.22f, (Color){ 30, 24, 18, 230 });
            if (b & PIPE_STACK)   // goes on up / down a level
                FastSprite(atlas, SpriteGetRect(SPRITE_pipe_stack), dest, MultiplyColor((Color){ 176, 112, 78, 255 }, light));
            if (b & PIPE_VALVE) {   // open: the ring, shut: the X; turned along an east-west pipe
                bool eastWest = (mask & (2 | 8)) && !(mask & (1 | 4));
                DrawCellSpriteTurned((b & PIPE_VALVE_CLOSED) ? SPRITE_valve_shut : SPRITE_valve_open, dest, eastWest,
                                     MultiplyColor((Color){ 214, 170, 74, 255 }, light));
            }
        }
    DrawPipePulses(skyColor);
}

// Drain blueprints: the pipe as it will be, over the blueprint tile (drawn after DrawBlueprints),
// joined to its built and planned neighbours
static void DrawPipeBlueprints(void) {
    float size = CELL_SIZE * zoom;
    int z = currentViewZ;
    for (int i = 0; i < MAX_BLUEPRINTS; i++) {
        const Blueprint* bp = &blueprints[i];
        if (!bp->active || bp->z != z) continue;
        if (bp->recipeIndex != CONSTRUCTION_DRAIN && bp->recipeIndex != CONSTRUCTION_DRAIN_OUTLET) continue;
        if (HAS_FLOOR(bp->x, bp->y, z) && !pipeOverlay) continue;
        Rectangle dest = { offset.x + bp->x * size, offset.y + bp->y * size, size, size };
        if (dest.x < -size || dest.y < -size || dest.x > GetScreenWidth() || dest.y > GetScreenHeight()) continue;
        FastSprite(atlas, SpriteGetRect(PipeSpriteFor(PipeDrainMask(bp->x, bp->y, z), false)), dest, (Color){ 176, 112, 78, 200 });
        if (bp->recipeIndex == CONSTRUCTION_DRAIN_OUTLET)
            DrawCircleV((Vector2){ dest.x + size * 0.5f, dest.y + size * 0.5f }, size * 0.22f, (Color){ 30, 24, 18, 140 });
    }
}

// Pumps (pumps.h): the user's pump tile over the pump block, turned along its direction, and a
// small arrow at its output edge that pulses while it is being worked
static void DrawPumps(void) {
    float size = CELL_SIZE * zoom;
    int z = currentViewZ;
    for (int i = 0; i < MAX_PUMPS; i++) {
        const Pump* p = &pumps[i];
        if (!p->active || p->z != z) continue;
        float cx = offset.x + (p->x + 0.5f) * size, cy = offset.y + (p->y + 0.5f) * size;
        if (cx < -size || cy < -size || cx > GetScreenWidth() + size || cy > GetScreenHeight() + size) continue;
        // The user's pump tile (drawn along N-S): turned along the pump's direction, in oak
        Rectangle cell = { cx - size * 0.5f, cy - size * 0.5f, size, size };
        Color skyColor = forceDaylight ? WHITE : GetSkyColorForTime(timeOfDay);   // lit like the ground (not glowing at night)
        DrawCellSpriteTurned(SPRITE_pump, cell, p->dx != 0, MultiplyColor((Color){ 156, 110, 64, 255 }, GetLightColor(p->x, p->y, p->z, skyColor)));
        bool working = p->workedAgo < 0.25f;
        float pulse = working ? 0.5f + 0.5f * sinf((float)GetTime() * 14.0f) : 0.0f;
        Color arrow = working ? (Color){ (unsigned char)(90 + 60 * pulse), (unsigned char)(160 + 60 * pulse), 240, 255 } : (Color){ 200, 180, 140, 255 };
        // A small arrow at the output edge: which way the water goes out (pulses while worked)
        Vector2 tip = { cx + p->dx * size * 0.5f, cy + p->dy * size * 0.5f };
        float px = (float)-p->dy, py = (float)p->dx;
        DrawTriangle(tip, (Vector2){ tip.x - p->dx * size * 0.18f + px * size * 0.14f, tip.y - p->dy * size * 0.18f + py * size * 0.14f },
                     (Vector2){ tip.x - p->dx * size * 0.18f - px * size * 0.14f, tip.y - p->dy * size * 0.18f - py * size * 0.14f }, arrow);
        DrawTriangle(tip, (Vector2){ tip.x - p->dx * size * 0.18f - px * size * 0.14f, tip.y - p->dy * size * 0.18f - py * size * 0.14f },
                     (Vector2){ tip.x - p->dx * size * 0.18f + px * size * 0.14f, tip.y - p->dy * size * 0.18f + py * size * 0.14f }, arrow);
    }
}

static void DrawFurniture(void) {
    float size = CELL_SIZE * zoom;
    int viewZ = currentViewZ;
    Color skyColor = (forceDaylight ? WHITE : GetSkyColorForTime(timeOfDay));

    for (int i = 0; i < furnitureHighWater; i++) {
        Furniture* f = &furniture[i];
        if (!f->active) continue;
        if (f->z > viewZ || f->z < viewZ - MAX_VISIBLE_DEPTH) continue;

        bool belowView = f->z < viewZ;
        if (belowView && !IsCellVisibleFromAbove(f->x, f->y, f->z + 1, viewZ)) continue;

        float sx = offset.x + f->x * size;
        float sy = offset.y + f->y * size;

        int sprite = FurnitureSprite(f->type);
        Color tint = FurnitureTint(f->type);
        Color lightTint = GetLightColor(f->x, f->y, f->z, skyColor);
        tint = MultiplyColor(tint, lightTint);

        if (belowView) {
            tint = MultiplyColor(tint, GetDepthTint(f->z, viewZ));
            tint = FloorDarkenTint(tint);
        }

        Rectangle src = SpriteGetRect(sprite);
        Rectangle dest = { sx, sy, size, size };
        FastSprite(atlas, src, dest, tint);
    }
}

static void DrawWorkshops(void) {
    float size = CELL_SIZE * zoom;
    int viewZ = currentViewZ;
    Color skyColor = (forceDaylight ? WHITE : GetSkyColorForTime(timeOfDay));

    for (int i = 0; i < MAX_WORKSHOPS; i++) {
        Workshop* ws = &workshops[i];
        if (!ws->active) continue;
        if (ws->z > viewZ || ws->z < viewZ - MAX_VISIBLE_DEPTH) continue;

        bool belowView = ws->z < viewZ;

        // Draw workshop footprint based on template
        for (int dy = 0; dy < ws->height; dy++) {
            for (int dx = 0; dx < ws->width; dx++) {
                int gx = ws->x + dx;
                int gy = ws->y + dy;

                if (belowView && !IsCellVisibleFromAbove(gx, gy, ws->z + 1, viewZ)) continue;

                float sx = offset.x + gx * size;
                float sy = offset.y + gy * size;

                char tile = ws->template[dy * ws->width + dx];
                Color tint = WHITE;
                
                // Choose sprite: station workshops get dedicated sprites, others use tinted generic
                int wsSprite = SPRITE_generic;
                switch (tile) {
                    case WT_BLOCK:
                        tint = (Color){140, 100, 60, 255};
                        break;
                    case WT_WORK:
                        // Stations get their own sprite
                        if (ws->type == WORKSHOP_STOVE) wsSprite = SPRITE_stove;
                        else if (ws->type == WORKSHOP_COUNTER) wsSprite = SPRITE_counter;
                        if (wsSprite != SPRITE_generic) tint = WHITE;
                        else tint = (Color){150, 220, 150, 255};
                        break;
                    case WT_OUTPUT:
                        tint = (Color){150, 180, 220, 255};
                        break;
                    case WT_FLOOR:
                    default:
                        tint = (Color){200, 180, 140, 255};
                        break;
                }

                Color lightTint = GetLightColor(gx, gy, ws->z, skyColor);
                tint = MultiplyColor(tint, lightTint);

                if (ws->markedForDeconstruct) {
                    tint = MultiplyColor(tint, (Color){255, 80, 80, 255});
                }

                if (belowView) {
                    tint = MultiplyColor(tint, GetDepthTint(ws->z, viewZ));
                    tint = FloorDarkenTint(tint);
                }

                Rectangle src = SpriteGetRect(wsSprite);
                Rectangle dest = { sx, sy, size, size };
                FastSprite(atlas, src, dest, tint);
            }
        }

        // Draw craft/passive progress bar
        float progress = -1.0f;
        Color barColor = YELLOW;

        if (ws->assignedCrafter >= 0) {
            Mover* m = &movers[ws->assignedCrafter];
            if (m->currentJobId >= 0) {
                Job* job = GetJob(m->currentJobId);
                if (job && job->type == JOBTYPE_CRAFT && job->step == CRAFT_STEP_WORKING) {
                    progress = job->progress;
                    barColor = YELLOW;
                }
            }
        }
        if (progress < 0.0f && ws->passiveProgress > 0.0f) {
            progress = ws->passiveProgress;
            barColor = ORANGE;
        }
        if (progress < 0.0f && ws->assignedDeconstructor >= 0) {
            Mover* dm = &movers[ws->assignedDeconstructor];
            if (dm->currentJobId >= 0) {
                Job* dj = GetJob(dm->currentJobId);
                if (dj && dj->type == JOBTYPE_DECONSTRUCT_WORKSHOP && dj->step == STEP_WORKING && dj->workRequired > 0) {
                    progress = dj->progress / GameHoursToGameSeconds(dj->workRequired);
                    barColor = RED;
                }
            }
        }

        if (progress > 0.0f) {
            float sx = offset.x + ws->x * size;
            float sy = offset.y + ws->y * size - 6;
            float barWidth = ws->width * size;
            DrawRectangle((int)sx, (int)sy, (int)barWidth, 4, DARKGRAY);
            DrawRectangle((int)sx, (int)sy, (int)(barWidth * progress), 4, barColor);
        }
    }
    
    // Draw path of assigned crafter when hovering over a workshop
    if (hoveredWorkshop >= 0 && hoveredWorkshop < MAX_WORKSHOPS) {
        Workshop* ws = &workshops[hoveredWorkshop];
        if (ws->active && ws->assignedCrafter >= 0) {
            Mover* m = &movers[ws->assignedCrafter];
            if (m->active && m->pathIndex >= 0) {
                float msx = offset.x + m->x * zoom;
                float msy = offset.y + m->y * zoom;
                DrawMoverPath(ws->assignedCrafter, m, msx, msy, viewZ, YELLOW, 2.0f, 2.0f, 0.6f);
                DrawCircle((int)msx, (int)msy, 4.0f * zoom, YELLOW);
            }
        }
    }
}

// Draw highlighting when in stockpile linking mode
static void DrawLinkingModeHighlights(void) {
    if (workSubMode != SUBMODE_LINKING_STOCKPILES || linkingWorkshopIdx < 0) return;
    if (linkingWorkshopIdx >= workshopCount) return;
    
    Workshop* ws = &workshops[linkingWorkshopIdx];
    if (!ws->active) return;
    
    float size = CELL_SIZE * zoom;
    
    // Highlight workshop being linked (yellow pulsing outline)
    float pulse = sinf((float)GetTime() * 3.0f) * 0.3f + 0.7f;  // 0.7-1.0
    Color highlightColor = ColorAlpha(YELLOW, pulse);
    
    for (int dy = 0; dy < ws->height; dy++) {
        for (int dx = 0; dx < ws->width; dx++) {
            int wx = ws->x + dx;
            int wy = ws->y + dy;
            
            if ((int)ws->z != currentViewZ) continue;  // Only highlight on current z-level
            
            float sx = offset.x + wx * size;
            float sy = offset.y + wy * size;
            
            DrawRectangleLines((int)sx, (int)sy, (int)size, (int)size, highlightColor);
        }
    }
    
    // Highlight hovered stockpile (green if linkable, red if not)
    if (hoveredStockpile >= 0 && hoveredStockpile < stockpileHighWater) {
        Stockpile* sp = &stockpiles[hoveredStockpile];
        if (sp->active && (int)sp->z == currentViewZ) {
            bool alreadyLinked = IsStockpileLinked(linkingWorkshopIdx, hoveredStockpile);
            bool slotsFull = ws->linkedInputCount >= MAX_LINKED_STOCKPILES;
            
            Color stockpileHighlight = GREEN;
            if (alreadyLinked || slotsFull) {
                stockpileHighlight = RED;
            }
            stockpileHighlight = ColorAlpha(stockpileHighlight, 0.8f);
            
            // Draw outline around stockpile
            for (int dy = 0; dy < sp->height; dy++) {
                for (int dx = 0; dx < sp->width; dx++) {
                    int sx = (int)(offset.x + (sp->x + dx) * size);
                    int sy = (int)(offset.y + (sp->y + dy) * size);
                    DrawRectangleLines(sx, sy, (int)size, (int)size, stockpileHighlight);
                }
            }
        }
    }
}

// Draw status icons on workshop tiles based on their current state
static void DrawWorkshopStatusOverlay(void) {
    float size = CELL_SIZE * zoom;
    int viewZ = currentViewZ;
    
    for (int i = 0; i < workshopCount; i++) {
        Workshop* ws = &workshops[i];
        if (!ws->active) continue;
        if ((int)ws->z != viewZ) continue;
        
        // Determine icon and color based on visual state
        int spriteIdx = -1;
        Color tint = WHITE;
        bool pulse = false;
        
        switch (ws->visualState) {
            case WORKSHOP_VISUAL_WORKING:
                // No icon when working - silence is golden
                continue;
                
            case WORKSHOP_VISUAL_OUTPUT_FULL:
                spriteIdx = SPRITE_full_block;        // full block for "blocked"
                tint = (Color){255, 100, 100, 255};   // red
                break;
                
            case WORKSHOP_VISUAL_INPUT_EMPTY:
                spriteIdx = SPRITE_division;          // division sign as "waiting"
                tint = (Color){255, 200, 50, 255};    // yellow
                break;
                
            case WORKSHOP_VISUAL_NO_WORKER:
                spriteIdx = SPRITE_light_shade;       // light shade for "idle/no worker"
                tint = (Color){150, 150, 150, 200};   // gray, semi-transparent
                break;
        }
        
        if (spriteIdx < 0) continue;
        
        // Apply pulse effect for working state
        if (pulse) {
            float pulseVal = sinf((float)GetTime() * 4.0f) * 0.3f + 0.7f;  // 0.7-1.0
            tint.a = (unsigned char)(255 * pulseVal);
        }
        
        // Draw icon at center of workshop
        float centerX = ws->x + ws->width * 0.5f;
        float centerY = ws->y + ws->height * 0.5f;
        
        float sx = offset.x + centerX * size;
        float sy = offset.y + centerY * size;
        
        // Icon is half the cell size, centered
        float iconSize = size * 0.5f;
        sx -= iconSize * 0.5f;
        sy -= iconSize * 0.5f;
        
        Rectangle src = SpriteGetRect(spriteIdx);
        Rectangle dest = { sx, sy, iconSize, iconSize };
        FastSprite(atlas, src, dest, tint);
    }
}

static void DrawHaulDestinations(void) {
    float size = CELL_SIZE * zoom;
    int viewZ = currentViewZ;

    for (int i = 0; i < activeJobCount; i++) {
        int jobIdx = activeJobList[i];
        Job* job = &jobs[jobIdx];
        if (job->type != JOBTYPE_HAUL) continue;
        if (job->targetStockpile < 0) continue;
        
        Stockpile* sp = &stockpiles[job->targetStockpile];
        if (!sp->active) continue;
        if (sp->z != viewZ) continue;
        
        float sx = offset.x + job->targetSlotX * size;
        float sy = offset.y + job->targetSlotY * size;
        
        Rectangle src = SpriteGetRect(SPRITE_stockpile);
        Rectangle dest = { sx, sy, size, size };
        FastSprite(atlas, src, dest, (Color){255, 200, 100, 180});
    }
}

// Designation overlay + progress bar colors, indexed by DesignationType
// {overlayColor, progressBarColor} — {0,0,0,0} means no overlay for that type
static const Color designationOverlayColors[DESIGNATION_TYPE_COUNT] = {
    [DESIGNATION_NONE]           = {0, 0, 0, 0},
    [DESIGNATION_MINE]           = {100, 220, 255, 200},
    [DESIGNATION_CHANNEL]        = {255, 150, 200, 200},
    [DESIGNATION_DIG_RAMP]       = {180, 120, 220, 200},
    [DESIGNATION_REMOVE_FLOOR]   = {255, 220, 100, 200},
    [DESIGNATION_REMOVE_RAMP]    = {100, 220, 220, 200},
    [DESIGNATION_CHOP]           = {180, 100, 50, 200},
    [DESIGNATION_CHOP_FELLED]    = {140, 80, 40, 200},
    [DESIGNATION_GATHER_SAPLING] = {150, 255, 150, 200},
    [DESIGNATION_PLANT_SAPLING]  = {50, 180, 80, 200},
    [DESIGNATION_GATHER_GRASS]   = {200, 230, 100, 200},
    [DESIGNATION_GATHER_TREE]    = {160, 180, 80, 200},
    [DESIGNATION_CLEAN]          = {180, 220, 255, 200},
    [DESIGNATION_HARVEST_BERRY]  = {200, 100, 220, 200},
    [DESIGNATION_KNAP]           = {200, 150, 100, 200},
    [DESIGNATION_DIG_ROOTS]      = {160, 120, 60, 200},
    [DESIGNATION_EXPLORE]        = {100, 200, 255, 200},
    [DESIGNATION_FARM]           = {120, 80, 40, 200},
    [DESIGNATION_REMOVE_BELT]    = {230, 120, 60, 200},
    [DESIGNATION_BLAST]          = {220, 40, 40, 200},
    [DESIGNATION_CLOSE_DOOR]     = {120, 200, 255, 200},
    [DESIGNATION_OPEN_DOOR]      = {255, 220, 120, 200},
    [DESIGNATION_PULL_LEVER]     = {255, 160, 60, 200},
    [DESIGNATION_WORK_PUMP]      = {90, 160, 230, 200},
};

static const Color designationProgressColors[DESIGNATION_TYPE_COUNT] = {
    [DESIGNATION_NONE]           = {0, 0, 0, 0},
    [DESIGNATION_MINE]           = {135, 206, 235, 255},  // SKYBLUE
    [DESIGNATION_CHANNEL]        = {255, 0, 255, 255},    // MAGENTA
    [DESIGNATION_DIG_RAMP]       = {160, 100, 200, 255},
    [DESIGNATION_REMOVE_FLOOR]   = {255, 203, 0, 255},    // GOLD
    [DESIGNATION_REMOVE_RAMP]    = {50, 200, 200, 255},
    [DESIGNATION_CHOP]           = {200, 120, 60, 255},
    [DESIGNATION_CHOP_FELLED]    = {170, 100, 50, 255},
    [DESIGNATION_GATHER_SAPLING] = {100, 220, 100, 255},
    [DESIGNATION_PLANT_SAPLING]  = {30, 150, 60, 255},
    [DESIGNATION_GATHER_GRASS]   = {160, 200, 60, 255},
    [DESIGNATION_GATHER_TREE]    = {130, 160, 50, 255},
    [DESIGNATION_CLEAN]          = {150, 200, 240, 255},
    [DESIGNATION_HARVEST_BERRY]  = {220, 120, 240, 255},
    [DESIGNATION_KNAP]           = {180, 130, 80, 255},
    [DESIGNATION_DIG_ROOTS]      = {140, 100, 40, 255},
    [DESIGNATION_EXPLORE]        = {80, 180, 240, 255},
    [DESIGNATION_FARM]           = {100, 60, 20, 255},
    [DESIGNATION_REMOVE_BELT]    = {210, 100, 40, 255},
    [DESIGNATION_BLAST]          = {255, 60, 30, 255},
    [DESIGNATION_CLOSE_DOOR]     = {90, 170, 240, 255},
    [DESIGNATION_OPEN_DOOR]      = {240, 200, 90, 255},
    [DESIGNATION_PULL_LEVER]     = {240, 140, 40, 255},
    [DESIGNATION_WORK_PUMP]      = {70, 140, 220, 255},
};

// Active job overlay colors, indexed by JobType
// {0,0,0,0} means no overlay for that job type
static const Color jobOverlayColors[JOBTYPE_COUNT] = {
    [JOBTYPE_MINE]           = {255, 200, 100, 180},
    [JOBTYPE_CHANNEL]        = {255, 180, 150, 180},
    [JOBTYPE_DIG_RAMP]       = {200, 150, 240, 180},
    [JOBTYPE_REMOVE_FLOOR]   = {255, 200, 80, 180},
    [JOBTYPE_REMOVE_RAMP]    = {80, 200, 200, 180},
    [JOBTYPE_CHOP]           = {220, 140, 80, 180},
    [JOBTYPE_GATHER_SAPLING] = {180, 255, 180, 180},
    [JOBTYPE_PLANT_SAPLING]  = {80, 200, 100, 180},
    [JOBTYPE_CLEAN]          = {200, 230, 255, 180},
    [JOBTYPE_REMOVE_BELT]    = {230, 120, 60, 180},
    [JOBTYPE_BLAST]          = {220, 40, 40, 180},
    [JOBTYPE_DOOR]           = {160, 210, 255, 180},
    [JOBTYPE_PULL_LEVER]     = {255, 170, 80, 180},
    [JOBTYPE_WORK_PUMP]      = {100, 170, 240, 180},
    [JOBTYPE_HARVEST_BERRY]  = {220, 140, 240, 180},
};

// One-way ladders and doors: a small arrow on the cell. Ladders: up-only points north (up
// the screen), green; down-only south, orange. Doors: the way through, light blue.
// Seen from above through open air: the first non-empty cell at most 4 levels down, dimmer
// the deeper it is.
static void DrawOneWayLadders(void) {
    float size = CELL_SIZE * zoom;
    if (currentViewZ < 0 || currentViewZ >= gridDepth) return;
    int minX, minY, maxX, maxY;
    GetVisibleCellRange(size, &minX, &minY, &maxX, &maxY);
    for (int y = minY; y < maxY; y++) {
        for (int x = minX; x < maxX; x++) {
            if (!SparseLayerHasBlock(&oneWayLayer, x, y)) { x |= STORE_MASK; continue; }
            int z = currentViewZ, depth = 0;
            while (z > 0 && depth < 4 && GRID(x, y, z) == CELL_AIR && !HAS_FLOOR(x, y, z)) { z--; depth++; }
            uint8_t ow = ONE_WAY(x, y, z);
            if (ow == ONEWAY_NONE) continue;
            CellType ct = GRID(x, y, z);
            float fx, fy;   // arrow direction on screen
            Color c;
            if (IsLadderCell(ct) && (ow == ONEWAY_UP || ow == ONEWAY_DOWN)) {
                fx = 0.0f; fy = ow == ONEWAY_UP ? -1.0f : 1.0f;
                c = ow == ONEWAY_UP ? (Color){120, 230, 120, 220} : (Color){240, 170, 80, 220};
            } else if (CellIsDoor(ct) && ow >= ONEWAY_N && ow <= ONEWAY_W) {
                static const float ax[4] = {0, 1, 0, -1}, ay[4] = {-1, 0, 1, 0};
                fx = ax[ow - ONEWAY_N]; fy = ay[ow - ONEWAY_N];
                c = (Color){130, 200, 255, 230};
            } else continue;
            c.a = (unsigned char)(c.a * (1.0f - 0.18f * depth));
            float cx = offset.x + (x + 0.5f) * size, cy = offset.y + (y + 0.5f) * size, r = size * 0.3f;
            // tip ahead, base corners behind on either side (px,py = perpendicular)
            float px = -fy, py = fx;
            Vector2 tip = { cx + fx * r, cy + fy * r };
            Vector2 a = { cx - fx * r * 0.5f + px * r, cy - fy * r * 0.5f + py * r };
            Vector2 b = { cx - fx * r * 0.5f - px * r, cy - fy * r * 0.5f - py * r };
            DrawTriangle(tip, a, b, c);
            DrawTriangle(tip, b, a, c);   // one of the two windings is skipped (back face)
        }
    }
}

static void DrawMiningDesignations(void) {
    // Early exit if no designations
    if (activeDesignationCount == 0) return;
    
    float size = CELL_SIZE * zoom;
    int viewZ = currentViewZ;
    Rectangle spriteSrc = SpriteGetRect(SPRITE_stockpile);

    // Draw designation overlays + progress bars (visible cells, chunks that hold any)
    int minX, minY, maxX, maxY;
    GetVisibleCellRange(size, &minX, &minY, &maxX, &maxY);
    for (int y = minY; y < maxY; y++) {
        for (int x = minX; x < maxX; x++) {
            if (!SparseLayerHasBlock(&designationLayer, x, y)) continue;
            Designation* d = GetDesignation(x, y, viewZ);
            if (!d) continue;
            if (d->type <= DESIGNATION_NONE || d->type >= DESIGNATION_TYPE_COUNT) continue;

            Color overlay = designationOverlayColors[d->type];
            if (overlay.a == 0) continue;

            float sx = offset.x + x * size;
            float sy = offset.y + y * size;
            Rectangle dest = { sx, sy, size, size };
            FastSprite(atlas, spriteSrc, dest, overlay);

            if (d->progress > 0.0f) {
                float barWidth = size * 0.8f;
                float barHeight = 4.0f;
                float barX = sx + size * 0.1f;
                float barY = sy + size - 8.0f;
                DrawRectangle((int)barX, (int)barY, (int)barWidth, (int)barHeight, DARKGRAY);
                DrawRectangle((int)barX, (int)barY, (int)(barWidth * d->progress), (int)barHeight,
                              designationProgressColors[d->type]);
            }
        }
    }

    // Draw active job overlays (brighter tint for assigned/in-progress jobs)
    for (int i = 0; i < activeJobCount; i++) {
        int jobIdx = activeJobList[i];
        Job* job = &jobs[jobIdx];
        if (job->type <= JOBTYPE_NONE || job->type >= JOBTYPE_COUNT) continue;
        if (job->targetMineZ != viewZ) continue;

        Color overlay = jobOverlayColors[job->type];
        if (overlay.a == 0) continue;

        float sx = offset.x + job->targetMineX * size;
        float sy = offset.y + job->targetMineY * size;
        Rectangle dest = { sx, sy, size, size };
        FastSprite(atlas, spriteSrc, dest, overlay);
    }
    
    // Draw path of assigned mover when hovering over a designation
    if (hoveredDesignationX >= 0) {
        Designation* d = GetDesignation(hoveredDesignationX, hoveredDesignationY, hoveredDesignationZ);
        if (d && d->assignedMover >= 0) {
            Mover* m = &movers[d->assignedMover];
            if (m->active && m->pathIndex >= 0) {
                float msx = offset.x + m->x * zoom;
                float msy = offset.y + m->y * zoom;
                DrawMoverPath(d->assignedMover, m, msx, msy, viewZ, ORANGE, 2.0f, 2.0f, 0.6f);
                DrawCircle((int)msx, (int)msy, 4.0f * zoom, ORANGE);
            }
        }
    }
}

static void DrawBlueprints(void) {
    float size = CELL_SIZE * zoom;
    int viewZ = currentViewZ;

    for (int i = 0; i < MAX_BLUEPRINTS; i++) {
        Blueprint* bp = &blueprints[i];
        if (!bp->active || bp->z != viewZ) continue;

        float sx = offset.x + bp->x * size;
        float sy = offset.y + bp->y * size;

        Color tint;
        if (bp->state == BLUEPRINT_CLEARING) {
            tint = (Color){255, 180, 80, 200};  // orange — clearing items
        } else if (bp->state == BLUEPRINT_AWAITING_MATERIALS) {
            tint = (Color){100, 150, 255, 200};
        } else if (bp->state == BLUEPRINT_READY_TO_BUILD) {
            tint = (Color){100, 220, 255, 200};
        } else {
            tint = (Color){100, 255, 150, 200};
        }

        Rectangle src = SpriteGetRect(SPRITE_stockpile);
        Rectangle dest = { sx, sy, size, size };
        FastSprite(atlas, src, dest, tint);

        if (bp->state == BLUEPRINT_BUILDING && bp->progress > 0.0f) {
            float barWidth = size * 0.8f;
            float barHeight = 4.0f;
            float barX = sx + size * 0.1f;
            float barY = sy + size - 8.0f;
            DrawRectangle((int)barX, (int)barY, (int)barWidth, (int)barHeight, DARKGRAY);
            DrawRectangle((int)barX, (int)barY, (int)(barWidth * bp->progress), (int)barHeight, GREEN);
        }

        if (bp->state == BLUEPRINT_CLEARING) {
            const char* text = "CLR";
            int textW = MeasureTextUI(text, 10);
            DrawTextShadow(text, (int)(sx + size/2 - textW/2), (int)(sy + 2), 10, WHITE);
        } else if (bp->state == BLUEPRINT_AWAITING_MATERIALS) {
            int delivered = BlueprintStageDeliveredCount(bp);
            int required = BlueprintStageRequiredCount(bp);
            const char* text = TextFormat("%d/%d", delivered, required);
            int textW = MeasureTextUI(text, 10);
            DrawTextShadow(text, (int)(sx + size/2 - textW/2), (int)(sy + 2), 10, WHITE);
        }

        // Stage indicator for multi-stage recipes
        {
            const ConstructionRecipe* recipe = GetConstructionRecipe(bp->recipeIndex);
            if (recipe && recipe->stageCount > 1) {
                const char* stageText = TextFormat("S%d", bp->stage + 1);
                DrawTextShadow(stageText, (int)(sx + size - 14), (int)(sy + size - 12), 8, YELLOW);
            }

            // Workshop blueprint: draw ghost footprint over all template tiles
            if (recipe && recipe->buildCategory == BUILD_WORKSHOP) {
                const WorkshopDef* def = &workshopDefs[bp->workshopType];
                int ox = bp->workshopOriginX;
                int oy = bp->workshopOriginY;
                for (int ty = 0; ty < def->height; ty++) {
                    for (int tx = 0; tx < def->width; tx++) {
                        int wx = ox + tx;
                        int wy = oy + ty;
                        if (wx == bp->x && wy == bp->y) continue; // skip work tile (already drawn)
                        char c = def->template[ty * def->width + tx];
                        float tsx = offset.x + wx * size;
                        float tsy = offset.y + wy * size;
                        Color ghost = (c == WT_BLOCK)
                            ? (Color){tint.r, tint.g, tint.b, 120}
                            : (Color){tint.r, tint.g, tint.b, 80};
                        Rectangle gsrc = SpriteGetRect(SPRITE_stockpile);
                        Rectangle gdest = { tsx, tsy, size, size };
                        FastSprite(atlas, gsrc, gdest, ghost);
                    }
                }
            }
        }
    }

    for (int i = 0; i < activeJobCount; i++) {
        int jobIdx = activeJobList[i];
        Job* job = &jobs[jobIdx];
        if (job->type != JOBTYPE_HAUL_TO_BLUEPRINT && job->type != JOBTYPE_BUILD) continue;
        if (job->targetBlueprint < 0 || job->targetBlueprint >= MAX_BLUEPRINTS) continue;

        Blueprint* bp = &blueprints[job->targetBlueprint];
        if (!bp->active || bp->z != viewZ) continue;

        float sx = offset.x + bp->x * size;
        float sy = offset.y + bp->y * size;

        Rectangle src = SpriteGetRect(SPRITE_stockpile);
        Rectangle dest = { sx, sy, size, size };
        FastSprite(atlas, src, dest, (Color){255, 200, 100, 180});
    }
}

static void DrawTerrainBrushPreview(void) {
    if (inputAction != ACTION_SANDBOX_SCULPT) return;

    Vector2 gp = ScreenToGrid(GetMousePosition());
    int mouseX = (int)gp.x;
    int mouseY = (int)gp.y;

    float size = CELL_SIZE * zoom;
    int radius = terrainBrushRadius;
    int radiusSq = radius * radius;

    // Color by mode (left=raise/green, right=lower/red)
    bool isLowerMode = IsMouseButtonDown(MOUSE_BUTTON_RIGHT);

    Color fillColor, lineColor;
    if (isLowerMode) {
        fillColor = (Color){220, 80, 80, 60};      // Red for lower
        lineColor = (Color){255, 100, 100, 200};
    } else {
        fillColor = (Color){80, 220, 80, 60};      // Green for raise
        lineColor = (Color){100, 255, 100, 200};
    }

    // Draw affected cells
    for (int dy = -radius; dy <= radius; dy++) {
        for (int dx = -radius; dx <= radius; dx++) {
            int distSq = dx * dx + dy * dy;
            if (distSq > radiusSq) continue;

            int x = mouseX + dx;
            int y = mouseY + dy;

            if (x < 0 || x >= gridWidth || y < 0 || y >= gridHeight) continue;

            float px = offset.x + x * size;
            float py = offset.y + y * size;

            // Validate operation
            int z = currentViewZ;
            bool valid = false;
            if (isLowerMode) {
                valid = (GRID(x, y, z) == CELL_WALL && IsWallNatural(x, y, z));
            } else {
                valid = (GRID(x, y, z) == CELL_AIR && z > 0 &&
                        CellIsSolid(GRID(x, y, z-1)));
            }

            Color cellColor = valid ? fillColor : (Color){100, 100, 100, 40};
            DrawRectangle((int)px, (int)py, (int)size, (int)size, cellColor);
        }
    }

    // Circle outline
    float centerX = offset.x + (mouseX + 0.5f) * size;
    float centerY = offset.y + (mouseY + 0.5f) * size;
    float circleRadius = (radius + 0.5f) * size;
    DrawCircleLines((int)centerX, (int)centerY, circleRadius, lineColor);
}

static void DrawWorkshopPlacementPreview(void) {
    // Only show when a specific workshop build action is selected
    WorkshopType type = -1;
    switch (inputAction) {
        case ACTION_WORK_WORKSHOP_CAMPFIRE:     type = WORKSHOP_CAMPFIRE; break;
        case ACTION_WORK_WORKSHOP_DRYING_RACK:  type = WORKSHOP_DRYING_RACK; break;
        case ACTION_WORK_WORKSHOP_ROPE_MAKER:   type = WORKSHOP_ROPE_MAKER; break;
        case ACTION_WORK_WORKSHOP_CHARCOAL_PIT: type = WORKSHOP_CHARCOAL_PIT; break;
        case ACTION_WORK_WORKSHOP_HEARTH:       type = WORKSHOP_HEARTH; break;
        case ACTION_WORK_WORKSHOP_STONECUTTER:  type = WORKSHOP_STONECUTTER; break;
        case ACTION_WORK_WORKSHOP_SAWMILL:      type = WORKSHOP_SAWMILL; break;
        case ACTION_WORK_WORKSHOP_KILN:         type = WORKSHOP_KILN; break;
        case ACTION_WORK_WORKSHOP_CARPENTER:    type = WORKSHOP_CARPENTER; break;
        // Also show for sandbox draw workshop actions
        case ACTION_DRAW_WORKSHOP_CAMPFIRE:     type = WORKSHOP_CAMPFIRE; break;
        case ACTION_DRAW_WORKSHOP_DRYING_RACK:  type = WORKSHOP_DRYING_RACK; break;
        case ACTION_DRAW_WORKSHOP_ROPE_MAKER:   type = WORKSHOP_ROPE_MAKER; break;
        case ACTION_DRAW_WORKSHOP_CHARCOAL_PIT: type = WORKSHOP_CHARCOAL_PIT; break;
        case ACTION_DRAW_WORKSHOP_HEARTH:       type = WORKSHOP_HEARTH; break;
        case ACTION_DRAW_WORKSHOP_STONECUTTER:  type = WORKSHOP_STONECUTTER; break;
        case ACTION_DRAW_WORKSHOP_SAWMILL:      type = WORKSHOP_SAWMILL; break;
        case ACTION_DRAW_WORKSHOP_KILN:         type = WORKSHOP_KILN; break;
        case ACTION_DRAW_WORKSHOP_CARPENTER:    type = WORKSHOP_CARPENTER; break;
        default: return;
    }

    const WorkshopDef* def = &workshopDefs[type];
    Vector2 gp = ScreenToGrid(GetMousePosition());
    int mouseX = (int)gp.x;
    int mouseY = (int)gp.y;
    int z = currentViewZ;
    float size = CELL_SIZE * zoom;

    for (int ty = 0; ty < def->height; ty++) {
        for (int tx = 0; tx < def->width; tx++) {
            int cx = mouseX + tx;
            int cy = mouseY + ty;
            if (cx < 0 || cx >= gridWidth || cy < 0 || cy >= gridHeight) continue;

            float px = offset.x + cx * size;
            float py = offset.y + cy * size;

            char c = def->template[ty * def->width + tx];

            // Check if placement is valid at this cell
            bool valid = IsCellWalkableAt(z, cy, cx) && FindWorkshopAt(cx, cy, z) < 0;

            Color fillColor;
            if (!valid) {
                fillColor = (Color){220, 60, 60, 80};   // Red = blocked
            } else if (c == WT_BLOCK) {
                fillColor = (Color){80, 140, 220, 100};  // Blue = machinery
            } else if (c == WT_WORK) {
                fillColor = (Color){80, 220, 80, 100};   // Green = work tile
            } else if (c == WT_OUTPUT) {
                fillColor = (Color){220, 200, 80, 100};  // Yellow = output
            } else if (c == WT_FUEL) {
                fillColor = (Color){220, 140, 60, 100};  // Orange = fuel
            } else {
                fillColor = (Color){150, 150, 150, 60};  // Gray = floor
            }

            DrawRectangle((int)px, (int)py, (int)size, (int)size, fillColor);
            DrawRectangleLines((int)px, (int)py, (int)size, (int)size,
                              (Color){fillColor.r, fillColor.g, fillColor.b, 180});
        }
    }
}

// =============================================================================
// Phase 5: Lightning Flash & Mist Rendering
// =============================================================================

static void DrawLightningFlash(void) {
    float intensity = GetLightningFlashIntensity();
    if (intensity <= 0.0f) return;
    
    // Full-screen white flash
    int alpha = (int)(intensity * 180.0f);  // Max 180 alpha for a bright flash
    if (alpha > 255) alpha = 255;
    
    DrawRectangle(0, 0, GetScreenWidth(), GetScreenHeight(), (Color){255, 255, 255, (unsigned char)alpha});
}

static void DrawMist(void) {
    float mistIntensity = GetMistIntensity();
    if (mistIntensity <= 0.01f) return;

    // Uniform fog overlay with subtle per-cell variation
    float size = CELL_SIZE * zoom;
    int z = currentViewZ;

    int minX, minY, maxX, maxY;
    GetVisibleCellRange(size, &minX, &minY, &maxX, &maxY);

    // Slow drift over time for subtle animation
    float t = (float)GetTime() * 0.3f;

    for (int y = minY; y < maxY; y++) {
        for (int x = minX; x < maxX; x++) {
            if (!IsCellVisibleFromAbove(x, y, z, z + 1)) continue;

            // Per-cell hash for spatial variation (no radial pattern)
            unsigned int h = (unsigned int)(x * 7919 + y * 6271);
            h ^= h >> 13; h *= 0x5bd1e995; h ^= h >> 15;
            float cellNoise = (float)(h & 0xFF) / 255.0f;  // 0..1

            // Subtle variation: ±20% around base intensity
            float variation = 0.8f + cellNoise * 0.4f;
            float fogStrength = mistIntensity * variation;

            // Slight temporal shimmer using cell position + time
            float shimmer = sinf((float)x * 0.4f + t) * cosf((float)y * 0.3f + t * 0.7f);
            fogStrength += shimmer * 0.03f * mistIntensity;

            int alpha = (int)(fogStrength * 160.0f);
            if (alpha < 5) continue;
            if (alpha > 200) alpha = 200;

            Rectangle dest = {offset.x + x * size, offset.y + y * size, size, size};
            FastRect(dest, (Color){200, 200, 210, (unsigned char)alpha});
        }
    }
}

// --- Front View Mode ---
// Renders the world from the front: screen X = world X, screen Y = world Z (bottom to top)
// Multiple world-Y slices shown as depth layers (back rows dimmed, front row bright)

static void DrawFrontView(void) {
    PROFILE_BEGIN(FrontView);
    float size = CELL_SIZE * zoom;
    Color skyColor = (forceDaylight ? WHITE : GetSkyColorForTime(timeOfDay));

    // Visible X range (reuse frustum culling logic)
    int screenW = GetScreenWidth();
    int screenH = GetScreenHeight();
    int minX = 0, maxX = gridWidth;
    if (cullDrawing) {
        minX = (int)((-offset.x) / size) - 1;
        maxX = (int)((-offset.x + screenW) / size) + 2;
        if (minX < 0) minX = 0;
        if (maxX > gridWidth) maxX = gridWidth;
    }

    // Visible Z range (screen Y maps to world Z, inverted: high Z at top)
    int minZ = 0, maxZ = gridDepth;
    if (cullDrawing) {
        // screenY = offset.y + (gridDepth - 1 - z) * size
        // z = gridDepth - 1 - (screenY - offset.y) / size
        int zFromTop = (int)((screenH - offset.y) / size);
        int zFromBot = (int)((-offset.y) / size) - 1;
        minZ = gridDepth - 1 - zFromTop;
        maxZ = gridDepth - zFromBot;
        if (minZ < 0) minZ = 0;
        if (maxZ > gridDepth) maxZ = gridDepth;
    }

    // Draw depth layers back to front
    int depthLayers = frontViewDepth;
    if (depthLayers < 1) depthLayers = 1;
    int startY = frontViewY - depthLayers + 1;
    if (startY < 0) startY = 0;

    for (int layer = 0; layer < depthLayers; layer++) {
        int worldY = startY + layer;
        if (worldY < 0 || worldY >= gridHeight) continue;

        // Dimming: back layers darker, front layer full brightness
        float brightness = (depthLayers > 1) ? 0.3f + 0.7f * ((float)layer / (float)(depthLayers - 1)) : 1.0f;
        unsigned char b = (unsigned char)(brightness * 255);
        Color layerTint = {b, b, b, 255};

        // Depth offset per layer = floor thickness, so floor strips tile seamlessly on flat ground
        float floorThickness = size * 0.25f;
        if (floorThickness < 3.0f) floorThickness = 3.0f;
        float layerOffsetY = (depthLayers - 1 - layer) * floorThickness;

        for (int z = minZ; z < maxZ; z++) {
            // Screen Y: z=0 at bottom, higher z goes up
            float screenY = offset.y + (gridDepth - 1 - z) * size - layerOffsetY;

            for (int x = minX; x < maxX; x++) {
                CellType cell = GRID(x, worldY, z);
                float screenX = offset.x + x * size;
                Rectangle dest = {screenX, screenY, size, size};

                Color lightTint = GetLightColor(x, worldY, z, skyColor);
                Color baseTint = MultiplyColor(layerTint, lightTint);

                if (cell == CELL_AIR) {
                    // Floor surfaces: squished sprite on all layers, edge details on front only
                    float floorThickness = size * 0.25f;
                    if (floorThickness < 3.0f) floorThickness = 3.0f;

                    int floorSprite = -1;
                    MaterialType floorMat = MAT_NONE;
                    if (HAS_FLOOR(x, worldY, z)) {
                        floorSprite = GetFloorSpriteAt(x, worldY, z);
                        floorMat = GetFloorMaterial(x, worldY, z);
                    } else if (z > 0 && CellIsSolid(GRID(x, worldY, z-1))) {
                        floorMat = GetWallMaterial(x, worldY, z-1);
                        floorSprite = MaterialFloorSprite(floorMat);
                    }

                    if (floorSprite >= 0) {
                        Color matTint = MultiplyColor(MaterialTint(floorMat), baseTint);
                        float floorTop = screenY + size - floorThickness;

                        // Top surface: squished sprite (all layers)
                        Rectangle surfaceDest = {screenX, floorTop, size, floorThickness};
                        FastSprite(atlas, SpriteGetRect(floorSprite), surfaceDest, matTint);
                    }
                    // else: empty air, draw nothing
                } else if (CellIsRamp(cell)) {
                    // Ramps: directional front-view sprites
                    int sprite;
                    if (cell == CELL_RAMP_E)      sprite = SPRITE_triangle_e;
                    else if (cell == CELL_RAMP_W)  sprite = SPRITE_triangle_w;
                    else                           sprite = SPRITE_full_block; // N/S ramps seen head-on
                    Color tint = baseTint;
                    MaterialType rampMat = GetWallMaterial(x, worldY, z);
                    if (rampMat != MAT_NONE) tint = MultiplyColor(tint, MaterialTint(rampMat));
                    FastSprite(atlas, SpriteGetRect(sprite), dest, tint);
                } else {
                    // Solid cell (wall, dirt, tree, etc)
                    int sprite = GetWallSpriteAt(x, worldY, z, cell);
                    Color tint = baseTint;
                    if ((cell == CELL_WALL && !IsWallNatural(x, worldY, z)) || CellIsDoor(cell) || cell == CELL_WINDOW) {
                        tint = MultiplyColor(tint, MaterialTint(GetWallMaterial(x, worldY, z)));
                    }
                    FastSprite(atlas, SpriteGetRect(sprite), dest, tint);
                }
            }
        }

        // Draw grass overlay for this layer
        for (int z = minZ; z < maxZ; z++) {
            if (z <= 0) continue;
            int zBelow = z - 1;
            float screenY = offset.y + (gridDepth - 1 - z) * size - layerOffsetY;

            for (int x = minX; x < maxX; x++) {
                if (!IsWallNatural(x, worldY, zBelow) || !IsSoilMaterial(GetWallMaterial(x, worldY, zBelow))) continue;
                CellType cellHere = GRID(x, worldY, z);
                if (cellHere != CELL_AIR) continue;
                if (HAS_FLOOR(x, worldY, z)) continue;

                VegetationType veg = GetVegetation(x, worldY, zBelow);
                int surface = GET_CELL_SURFACE(x, worldY, zBelow);
                int grassSprite;
                bool isReeds = (veg == VEG_REEDS);
                if (isReeds)                         grassSprite = SPRITE_grass_taller;
                else if (veg >= VEG_GRASS_TALLER)    grassSprite = SPRITE_grass_taller;
                else if (veg >= VEG_GRASS_TALL)      grassSprite = SPRITE_grass_tall;
                else if (veg >= VEG_GRASS_SHORT)     grassSprite = SPRITE_grass;
                else if (surface == SURFACE_TRAMPLED) grassSprite = SPRITE_grass_trampled;
                else continue;

                float screenX = offset.x + x * size;
                Rectangle grassDest = {screenX, screenY, size, size};
                Color grassLight = GetLightColor(x, worldY, zBelow, skyColor);
                Color grassTint = MultiplyColor(layerTint, grassLight);
                if (isReeds) grassTint = MultiplyColor(grassTint, (Color){120, 200, 180, 255});
                else grassTint = MultiplyColor(grassTint, biomePresets[selectedBiome].grassTint);
                DrawGrassSprite(grassSprite, grassDest, grassTint, x, worldY, zBelow);
            }
        }

        // Draw plant overlay for this layer
        for (int i = 0; i < plantCount; i++) {
            Plant* p = &plants[i];
            if (!p->active) continue;
            if (p->y != worldY) continue;
            if (p->x < minX || p->x >= maxX) continue;
            if (p->z < minZ || p->z >= maxZ) continue;
            if (p->stage != PLANT_STAGE_RIPE) continue;

            float screenX = offset.x + p->x * size;
            float screenY = offset.y + (gridDepth - 1 - p->z) * size - layerOffsetY;
            Rectangle dest = {screenX, screenY, size, size};
            float inset = size * 0.25f;

            switch (p->type) {
                case PLANT_BERRY_BUSH: {
                    Color t = MultiplyColor(layerTint, (Color){220, 50, 50, 255});
                    DrawInsetSprite(SPRITE_division, dest, inset, t);
                    break;
                }
                case PLANT_WILD_WHEAT: {
                    Color t = MultiplyColor(layerTint, (Color){220, 190, 80, 255});
                    DrawInsetSprite(SPRITE_grass_taller, dest, inset, t);
                    break;
                }
                case PLANT_WILD_LENTILS: {
                    Color t = MultiplyColor(layerTint, (Color){100, 160, 60, 255});
                    DrawInsetSprite(SPRITE_grass_tall, dest, inset, t);
                    break;
                }
                case PLANT_WILD_FLAX: {
                    Color t = MultiplyColor(layerTint, (Color){140, 180, 220, 255});
                    DrawInsetSprite(SPRITE_grass_tall, dest, inset, t);
                    break;
                }
                default: break;
            }
        }

        // Draw stockpile tiles for this layer
        for (int i = 0; i < stockpileHighWater; i++) {
            Stockpile* sp = &stockpiles[i];
            if (!sp->active) continue;
            if (sp->z < minZ || sp->z >= maxZ) continue;
            float spScreenY = offset.y + (gridDepth - 1 - sp->z) * size - layerOffsetY;
            for (int dy = 0; dy < sp->height; dy++) {
                if (sp->y + dy != worldY) continue;
                for (int dx = 0; dx < sp->width; dx++) {
                    int slotIdx = dy * sp->width + dx;
                    if (!sp->cells[slotIdx]) continue;
                    int gx = sp->x + dx;
                    if (gx < minX || gx >= maxX) continue;
                    float spScreenX = offset.x + gx * size;
                    Rectangle dest = {spScreenX, spScreenY, size, size};
                    FastSprite(atlas, SpriteGetRect(SPRITE_stockpile), dest, layerTint);
                }
            }
        }

        // Draw workshops for this layer
        for (int i = 0; i < MAX_WORKSHOPS; i++) {
            Workshop* ws = &workshops[i];
            if (!ws->active) continue;
            if (ws->z < minZ || ws->z >= maxZ) continue;
            float wsScreenY = offset.y + (gridDepth - 1 - ws->z) * size - layerOffsetY;
            for (int dy = 0; dy < ws->height; dy++) {
                if (ws->y + dy != worldY) continue;
                for (int dx = 0; dx < ws->width; dx++) {
                    int gx = ws->x + dx;
                    if (gx < minX || gx >= maxX) continue;
                    float wsScreenX = offset.x + gx * size;
                    Rectangle dest = {wsScreenX, wsScreenY, size, size};
                    char tile = ws->template[dy * ws->width + dx];
                    int wsSprite = SPRITE_generic;
                    Color wsTint = layerTint;
                    switch (tile) {
                        case WT_BLOCK:
                            wsTint = MultiplyColor(layerTint, (Color){140, 100, 60, 255});
                            break;
                        case WT_WORK:
                            if (ws->type == WORKSHOP_STOVE) wsSprite = SPRITE_stove;
                            else if (ws->type == WORKSHOP_COUNTER) wsSprite = SPRITE_counter;
                            if (wsSprite == SPRITE_generic) wsTint = MultiplyColor(layerTint, (Color){150, 220, 150, 255});
                            break;
                        case WT_OUTPUT:
                            wsTint = MultiplyColor(layerTint, (Color){150, 180, 220, 255});
                            break;
                        default:
                            wsTint = MultiplyColor(layerTint, (Color){200, 180, 140, 255});
                            break;
                    }
                    FastSprite(atlas, SpriteGetRect(wsSprite), dest, wsTint);
                }
            }
        }

        // Draw furniture for this layer
        for (int i = 0; i < furnitureHighWater; i++) {
            Furniture* f = &furniture[i];
            if (!f->active) continue;
            if (f->y != worldY) continue;
            if (f->z < minZ || f->z >= maxZ) continue;
            if (f->x < minX || f->x >= maxX) continue;
            float fScreenX = offset.x + f->x * size;
            float fScreenY = offset.y + (gridDepth - 1 - f->z) * size - layerOffsetY;
            int fSprite = FurnitureSprite(f->type);
            Rectangle dest = {fScreenX, fScreenY, size, size};
            FastSprite(atlas, SpriteGetRect(fSprite), dest, MultiplyColor(layerTint, FurnitureTint(f->type)));
        }

        // Draw fire for this layer
        if (fireActiveCells > 0) {
            for (int z = minZ; z < maxZ; z++) {
                float screenY = offset.y + (gridDepth - 1 - z) * size - layerOffsetY;
                for (int x = minX; x < maxX; x++) {
                    const FireCell* fc = &FIRE(x, worldY, z);
                    int level = fc->level;

                    if (level == 0 && HAS_CELL_FLAG(x, worldY, z, CELL_FLAG_BURNED)) {
                        Rectangle dest = {offset.x + x * size, screenY, size, size};
                        Color burnTint = {30, 22, 15, 100};
                        burnTint.a = (unsigned char)(burnTint.a * brightness);
                        FastRect(dest, burnTint);
                        continue;
                    }
                    if (level <= 0) continue;

                    Color fireColor = FireLevelColor(level);
                    fireColor.a = (unsigned char)(fireColor.a * brightness);
                    Rectangle dest = {offset.x + x * size, screenY, size, size};
                    FastRect(dest, fireColor);
                }
            }
        }

        // Draw smoke for this layer
        if (smokeActiveCells > 0) {
            for (int z = minZ; z < maxZ; z++) {
                float screenY = offset.y + (gridDepth - 1 - z) * size - layerOffsetY;
                for (int x = minX; x < maxX; x++) {
                    int level = GetSmokeLevel(x, worldY, z);
                    if (level <= 0) continue;

                    int alpha = 30 + (level * 25);
                    if (alpha > 205) alpha = 205;
                    alpha = (int)(alpha * brightness);
                    Rectangle dest = {offset.x + x * size, screenY, size, size};
                    FastRect(dest, (Color){80, 80, 90, (unsigned char)alpha});
                }
            }
        }

        // Draw steam for this layer
        if (steamActiveCells > 0) {
            for (int z = minZ; z < maxZ; z++) {
                float screenY = offset.y + (gridDepth - 1 - z) * size - layerOffsetY;
                for (int x = minX; x < maxX; x++) {
                    int level = GetSteamLevel(x, worldY, z);
                    if (level <= 0) continue;

                    int alpha = 40 + (level * 20);
                    if (alpha > 180) alpha = 180;
                    alpha = (int)(alpha * brightness);
                    Rectangle dest = {offset.x + x * size, screenY, size, size};
                    FastRect(dest, (Color){220, 220, 230, (unsigned char)alpha});
                }
            }
        }

        // Draw water for this layer
        for (int z = minZ; z < maxZ; z++) {
            float screenY = offset.y + (gridDepth - 1 - z) * size - layerOffsetY;
            for (int x = minX; x < maxX; x++) {
                uint16_t water = WATER(x, worldY, z).level;
                if (water == 0) continue;
                float screenX = offset.x + x * size;
                float waterHeight = size * ((float)water / 7.0f);
                Rectangle waterDest = {screenX, screenY + (size - waterHeight), size, waterHeight};
                unsigned char alpha = (unsigned char)(brightness * 180);
                FastRect(waterDest, (Color){30, 100, 200, alpha});
            }
        }

        // Draw stockpile items for this layer
        for (int i = 0; i < stockpileHighWater; i++) {
            Stockpile* sp = &stockpiles[i];
            if (!sp->active) continue;
            if (sp->z < minZ || sp->z >= maxZ) continue;
            float spScreenY = offset.y + (gridDepth - 1 - sp->z) * size - layerOffsetY;
            for (int dy = 0; dy < sp->height; dy++) {
                if (sp->y + dy != worldY) continue;
                for (int dx = 0; dx < sp->width; dx++) {
                    int slotIdx = dy * sp->width + dx;
                    if (!sp->cells[slotIdx]) continue;
                    int gx = sp->x + dx;
                    if (gx < minX || gx >= maxX) continue;
                    float spScreenX = offset.x + gx * size;

                    int slotItemIdx = sp->slots[slotIdx];
                    bool isContainer = slotItemIdx >= 0 && slotItemIdx < MAX_ITEMS
                        && items[slotItemIdx].active && ItemIsContainer(items[slotItemIdx].type);

                    if (isContainer) {
                        ItemType ctype = items[slotItemIdx].type;
                        int sprite = ItemSpriteForTypeMaterial(ctype, items[slotItemIdx].material);
                        float itemSz = size * ITEM_SIZE_STOCKPILE * 1.2f;
                        Color tint = MultiplyColor(layerTint, MaterialTint((MaterialType)items[slotItemIdx].material));
                        tint = MultiplyColor(tint, ItemTypeTint(ctype));
                        float ix = spScreenX + size * 0.5f - itemSz * 0.5f;
                        float iy = spScreenY + size * 0.5f - itemSz * 0.5f;
                        Rectangle dest = {ix, iy, itemSz, itemSz};
                        if (ItemUsesBorder(ctype)) {
                            Color borderTint = MultiplyColor(layerTint, ItemBorderTint(ctype));
                            DrawItemWithBorder(sprite, dest, tint, borderTint);
                        } else {
                            FastSprite(atlas, SpriteGetRect(sprite), dest, tint);
                        }
                    } else {
                        if (sp->slotCounts[slotIdx] <= 0) continue;
                        ItemType type = sp->slotTypes[slotIdx];
                        int sprite = ItemSpriteForTypeMaterial(type, sp->slotMaterials[slotIdx]);
                        int visibleCount = sp->slotCounts[slotIdx] > 5 ? 5 : sp->slotCounts[slotIdx];
                        float itemSz = size * ITEM_SIZE_STOCKPILE;
                        float stackOffset = size * 0.08f;
                        Color tint = MultiplyColor(layerTint, MaterialTint((MaterialType)sp->slotMaterials[slotIdx]));
                        tint = MultiplyColor(tint, ItemTypeTint(type));
                        for (int s = 0; s < visibleCount; s++) {
                            float ix = spScreenX + size * 0.5f - itemSz * 0.5f - s * stackOffset;
                            float iy = spScreenY + size * 0.5f - itemSz * 0.5f - s * stackOffset;
                            Rectangle dest = {ix, iy, itemSz, itemSz};
                            if (ItemUsesBorder(type)) {
                                Color borderTint = MultiplyColor(layerTint, ItemBorderTint(type));
                                DrawItemWithBorder(sprite, dest, tint, borderTint);
                            } else {
                                FastSprite(atlas, SpriteGetRect(sprite), dest, tint);
                            }
                        }
                    }
                }
            }
        }

        // Draw items for this layer (after cells, before movers)
        float itemSize = size * 0.6f;
        for (int i = 0; i < itemHighWaterMark; i++) {
            Item* it = &items[i];
            if (!it->active) continue;
            if (it->state == ITEM_CARRIED || it->state == ITEM_IN_STOCKPILE) continue;

            int itemCellY = (int)(it->y / CELL_SIZE);
            if (itemCellY != worldY) continue;

            float isx = offset.x + (it->x / CELL_SIZE) * size + (size - itemSize) / 2.0f;
            float isy = offset.y + (gridDepth - 1 - (int)it->z) * size - layerOffsetY + (size - itemSize) / 2.0f;
            Rectangle itemDest = {isx, isy, itemSize, itemSize};

            int sprite = ItemSpriteForTypeMaterial(it->type, it->material);
            Color tint = MultiplyColor((Color){b, b, b, 255}, MaterialTint(it->material));
            FastSprite(atlas, SpriteGetRect(sprite), itemDest, tint);
        }

        // Draw movers for this layer (after cells+items)
        // Use fractional Y to interpolate offset/brightness for smooth depth transitions
        float moverSize = size * MOVER_SIZE;
        for (int i = 0; i < moverCount; i++) {
            Mover* m = &movers[i];
            if (!m->active) continue;
            if (m->transportState == TRANSPORT_RIDING) continue;

            int moverCellY = (int)(m->y / CELL_SIZE);
            if (moverCellY != worldY) continue;

            // Fractional layer position for smooth interpolation
            float fracY = m->y / CELL_SIZE;  // e.g. 5.7
            float fracLayer = fracY - startY; // continuous layer index
            float fracBrightness = (depthLayers > 1) ? 0.3f + 0.7f * (fracLayer / (float)(depthLayers - 1)) : 1.0f;
            if (fracBrightness < 0.3f) fracBrightness = 0.3f;
            if (fracBrightness > 1.0f) fracBrightness = 1.0f;
            float fracLayerOffsetY = (depthLayers - 1 - fracLayer) * floorThickness;

            float msx = offset.x + (m->x / CELL_SIZE) * size;
            float msy = offset.y + (gridDepth - 1 - m->z) * size - fracLayerOffsetY;

            float moverOffset = (size - moverSize) / 2.0f;
            Rectangle moverDest = {msx + moverOffset, msy + moverOffset, moverSize, moverSize};

            unsigned char mb = (unsigned char)(fracBrightness * 255);
            Color moverColor = {mb, mb, mb, 255};
            Color lightTint = GetLightColor((int)(m->x / CELL_SIZE), moverCellY, (int)m->z, skyColor);
            moverColor = MultiplyColor(moverColor, lightTint);

            FastSprite(atlas, SpriteGetRect(SPRITE_head), moverDest, moverColor);
        }
    }

    // HUD label
    DrawTextShadow(TextFormat("FRONT VIEW  Y: %d  depth: %d  [</>: Y-slice] [[ ]]: depth]", frontViewY, frontViewDepth), 10, screenH - 60, 16, WHITE);
    PROFILE_END(FrontView);
}


// Water flow overlay (setting flowOverlay): an arrow per cell pointing the way water has been
// moving (GetWaterFlow), on the view level or the one below (where the water you see lies).
// Zoomed out, one arrow sums a block of cells. Length and brightness grow with the current.
void DrawWaterFlow(void) {
    if (!showWaterFlow) return;
    float size = CELL_SIZE * zoom;
    int minX, minY, maxX, maxY;
    GetVisibleCellRange(size, &minX, &minY, &maxX, &maxY);
    int step = size >= 10.0f ? 1 : (int)ceilf(10.0f / size);
    int z0 = currentViewZ, z1 = currentViewZ - 1;
    for (int by = minY - minY % step; by < maxY; by += step) {
        for (int bx = minX - minX % step; bx < maxX; bx += step) {
            float sx = 0.0f, sy = 0.0f;
            int n = 0;
            for (int y = by; y < by + step && y < gridHeight; y++) {
                for (int x = bx; x < bx + step && x < gridWidth; x++) {
                    if (x < 0 || y < 0) continue;
                    float fx, fy;
                    if (GetWaterFlow(x, y, z0, &fx, &fy) || (z1 >= 0 && GetWaterFlow(x, y, z1, &fx, &fy))) {
                        sx += fx; sy += fy; n++;
                    }
                }
            }
            if (n == 0) continue;
            sx /= n; sy /= n;
            float m = sqrtf(sx * sx + sy * sy);
            if (m < 0.05f) continue;
            float t = log2f(1.0f + m) / log2f(1.0f + 32.0f);   // 0..1, saturates at 32 units per half-life
            if (t > 1.0f) t = 1.0f;
            float cell = size * step;
            float len = cell * (0.25f + 0.6f * t);
            float ux = sx / m, uy = sy / m;
            float cx = offset.x + (bx + step * 0.5f) * size, cy = offset.y + (by + step * 0.5f) * size;
            Vector2 a = {cx - ux * len * 0.5f, cy - uy * len * 0.5f};
            Vector2 b = {cx + ux * len * 0.5f, cy + uy * len * 0.5f};
            Color c = {(unsigned char)(60 + 195 * t), (unsigned char)(200 + 55 * t), 255, (unsigned char)(140 + 115 * t)};
            float w = cell >= 16.0f ? 2.0f : 1.0f;
            DrawLineEx(a, b, w, c);
            float h = len * 0.35f;   // arrow head
            DrawLineEx(b, (Vector2){b.x - (ux - uy * 0.6f) * h, b.y - (uy + ux * 0.6f) * h}, w, c);
            DrawLineEx(b, (Vector2){b.x - (ux + uy * 0.6f) * h, b.y - (uy - ux * 0.6f) * h}, w, c);
        }
    }
}

// The bottom bar's swatch before a tool's choice (play_hud.c): what the choice is made of. A
// material choice: its item (granite blocks, oak log, pine planks); a recipe choice: the input
// that gives the result its material (or the last stage's first input). False: no swatch.
bool BarChoiceSprite(const ActionOption* o, int i, int* sprite, Color* tint) {
    *tint = WHITE;
    if (o->materialAt) {
        int mat = 0, item = 0;
        o->materialAt(o->ctx, i, &mat, &item);
        if (item == ITEM_DIRT) { *sprite = SPRITE_full_block; *tint = (Color){125, 90, 60, 255}; return true; }   // its sprite reads near black
        *sprite = ItemSpriteForTypeMaterial((ItemType)item, (uint8_t)mat);
        *tint = ItemTypeTint((ItemType)item);
        return true;
    }
    if (!o->recipeAt) return false;
    int r = o->recipeAt(o->ctx, i);
    if (r < 0) return false;
    if (BarToolSprite(ACTION_NONE, r, sprite, tint)) return true;   // furniture: the piece itself
    const ConstructionRecipe* rec = GetConstructionRecipe(r);
    if (!rec || rec->stageCount <= 0) return false;
    int st = rec->materialFromStage >= 0 ? rec->materialFromStage : rec->stageCount - 1;
    int slot = rec->materialFromSlot >= 0 ? rec->materialFromSlot : 0;
    if (st >= rec->stageCount || slot >= rec->stages[st].inputCount) return false;
    const ConstructionInput* in = &rec->stages[st].inputs[slot];
    if (in->anyBuildingMat || in->altCount <= 0) return false;
    ItemType it = in->alternatives[0].itemType;
    MaterialType m = rec->resultMaterial != MAT_NONE ? rec->resultMaterial : MAT_NONE;
    *sprite = ItemSpriteForTypeMaterial(it, (uint8_t)m);
    *tint = ItemTypeTint(it);
    return true;
}
