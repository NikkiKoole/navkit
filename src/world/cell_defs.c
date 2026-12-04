#include "cell_defs.h"
#include "../../assets/atlas.h"

// CellDef fields: name, sprite, flags, insulationTier, fuel, burnsInto, dropsItem, dropCount
CellDef cellDefs[] = {
    // === WALLS ===
    [CELL_WALL]        = {"wall",        SPRITE_wall,        CF_WALL,              INSULATION_TIER_STONE,  0, CELL_WALL,        ITEM_ROCK, 1},  // Base wall - material determines drops/flammability
    
    // === VERTICAL MOVEMENT ===
    // Ladders are walkable via CF_LADDER check, not CF_SOLID (so they don't render as floor in DF mode)
    [CELL_LADDER_UP]   = {"ladder up",   SPRITE_ladder_up,   CF_WALKABLE|CF_LADDER,  INSULATION_TIER_AIR,    0, CELL_LADDER_UP,   ITEM_BLOCKS, 1},
    [CELL_LADDER_DOWN] = {"ladder down", SPRITE_ladder_down, CF_WALKABLE|CF_LADDER,  INSULATION_TIER_AIR,    0, CELL_LADDER_DOWN, ITEM_BLOCKS, 1},
    [CELL_LADDER_BOTH] = {"ladder",      SPRITE_ladder,      CF_WALKABLE|CF_LADDER,  INSULATION_TIER_AIR,    0, CELL_LADDER_BOTH, ITEM_BLOCKS, 1},
    // Ramps are walkable via CF_RAMP check, directional z-transitions
    [CELL_RAMP_N]      = {"ramp north",  SPRITE_ramp_n,      CF_RAMP,                INSULATION_TIER_STONE,  0, CELL_RAMP_N,      ITEM_ROCK, 1},
    [CELL_RAMP_E]      = {"ramp east",   SPRITE_ramp_e,      CF_RAMP,                INSULATION_TIER_STONE,  0, CELL_RAMP_E,      ITEM_ROCK, 1},
    [CELL_RAMP_S]      = {"ramp south",  SPRITE_ramp_s,      CF_RAMP,                INSULATION_TIER_STONE,  0, CELL_RAMP_S,      ITEM_ROCK, 1},
    [CELL_RAMP_W]      = {"ramp west",   SPRITE_ramp_w,      CF_RAMP,                INSULATION_TIER_STONE,  0, CELL_RAMP_W,      ITEM_ROCK, 1},
    
    // === SPECIAL ===
    [CELL_AIR]         = {"air",         SPRITE_air,         0,                    INSULATION_TIER_AIR,    0, CELL_AIR,         ITEM_NONE, 0},
    // === VEGETATION ===
    [CELL_SAPLING]     = {"sapling",     SPRITE_tree_sapling_oak, 0,                   INSULATION_TIER_AIR,    0, CELL_AIR,         ITEM_NONE, 0},  // Walkable, grows into trunk (rendering uses tree type)
    [CELL_TREE_TRUNK]  = {"tree trunk",  SPRITE_tree_trunk_oak,  CF_BLOCKS_MOVEMENT | CF_SOLID, INSULATION_TIER_WOOD, 64, CELL_AIR,  ITEM_LOG, 1},     // Main trunk column - solid, choppable, burns (rendering uses tree type)
    [CELL_TREE_BRANCH] = {"tree branch", SPRITE_tree_branch_oak,  CF_BLOCKS_MOVEMENT | CF_SOLID, INSULATION_TIER_WOOD, 64, CELL_AIR,  ITEM_POLES, 1},     // Branch - solid, choppable, burns (rendering uses tree type)
    [CELL_TREE_ROOT]   = {"tree root",   SPRITE_tree_trunk_oak,  CF_BLOCKS_MOVEMENT | CF_SOLID, INSULATION_TIER_WOOD, 32, CELL_AIR,  ITEM_NONE, 0},    // Root - solid, darker sprite (rendering uses tree type)
    [CELL_TREE_FELLED] = {"felled log",  SPRITE_tree_trunk_oak,  0,                    INSULATION_TIER_WOOD,   64, CELL_AIR,         ITEM_LOG, 1},     // Felled - walkable, can be hauled (rendering uses tree type)
    [CELL_TREE_LEAVES] = {"tree leaves", SPRITE_tree_leaves_oak, 0,                    INSULATION_TIER_AIR,   32, CELL_AIR,         ITEM_NONE, 0},     // Canopy - doesn't block ground movement (rendering uses tree type)
    // === GROUND VEGETATION ===
    [CELL_BUSH]        = {"bush",        SPRITE_bush,            0,                    INSULATION_TIER_AIR,    0, CELL_AIR,         ITEM_NONE, 0},     // Walkable ground vegetation - slows movement (future: variable terrain cost)
    // === TRANSPORT ===
    [CELL_TRACK]       = {"track",       SPRITE_track_isolated,  0,                    INSULATION_TIER_AIR,    0, CELL_AIR,         ITEM_NONE, 0},     // Train track - autotiled based on neighbors
    [CELL_PLATFORM]    = {"platform",   SPRITE_dark_shade,      0,                    INSULATION_TIER_AIR,    0, CELL_AIR,         ITEM_NONE, 0},     // Platform - walkable surface next to tracks
    // === DOORS ===
    [CELL_DOOR]        = {"door",        SPRITE_door,            CF_BLOCKS_FLUIDS|CF_SOLID, INSULATION_TIER_WOOD, 64, CELL_AIR, ITEM_NONE, 0},  // Walkable, blocks fluids/light, solid for support, burns
    // === WINDOWS ===
    [CELL_WINDOW]      = {"window",      SPRITE_window,          CF_WALL,                   INSULATION_TIER_STONE, 0, CELL_AIR, ITEM_GLASS, 1},  // Wall that transmits light
    // === ELEVATORS ===
    [CELL_ELEVATOR]    = {"elevator shaft", SPRITE_dark_shade,   CF_WALKABLE|CF_SHAFT,      INSULATION_TIER_AIR,   0, CELL_AIR, ITEM_NONE, 0},  // Self-supporting like a ladder; the car moves movers between levels
    // === RAILINGS ===
    [CELL_RAILING]     = {"railing",     SPRITE_rail_ew,          CF_BLOCKS_MOVEMENT,      INSULATION_TIER_AIR,   0, CELL_AIR, ITEM_NONE, 0},  // Balcony/gallery/pen edge: stops walking, nothing else
    // === DOORS (locked) ===
    [CELL_DOOR_LOCKED] = {"locked door", SPRITE_door,            CF_WALL,                   INSULATION_TIER_WOOD, 64, CELL_AIR, ITEM_NONE, 0},  // Nobody passes: blocks movement, fluids and light; burns
    // === GATES ===
    [CELL_GATE]        = {"gate",        SPRITE_rail_ew,          0,                       INSULATION_TIER_AIR,   0, CELL_AIR, ITEM_NONE, 0},  // A pen's way in: walkable for people, a railing to animals (drawn with the rail tiles)
    // === DOORS (open) ===
    [CELL_DOOR_OPEN]   = {"open door",   SPRITE_door_open_ns,    CF_SOLID,                  INSULATION_TIER_AIR,  64, CELL_AIR, ITEM_NONE, 0},  // Walkable, lets fluids/light/heat through, solid for support (the wall above stays up), burns
};

// 4-bit cardinal bitmask: N=1, E=2, S=4, W=8
int GetTrackSpriteAt(int x, int y, int z) {
    int mask = TRACK_CONN(x, y, z) & 0x0F;

    static const int trackSprites[16] = {
        [0]  = SPRITE_track_isolated,  // none
        [1]  = SPRITE_track_ns,        // N only → show as NS stub
        [2]  = SPRITE_track_ew,        // E only → show as EW stub
        [3]  = SPRITE_track_ne,        // N+E
        [4]  = SPRITE_track_ns,        // S only → show as NS stub
        [5]  = SPRITE_track_ns,        // N+S
        [6]  = SPRITE_track_se,        // S+E
        [7]  = SPRITE_track_nse,       // N+E+S (T-junction)
        [8]  = SPRITE_track_ew,        // W only → show as EW stub
        [9]  = SPRITE_track_nw,        // N+W
        [10] = SPRITE_track_ew,        // E+W
        [11] = SPRITE_track_new,       // N+E+W (T-junction)
        [12] = SPRITE_track_sw,        // S+W
        [13] = SPRITE_track_nsw,       // N+S+W (T-junction)
        [14] = SPRITE_track_sew,       // E+S+W (T-junction)
        [15] = SPRITE_track_nsew,      // all (crossroads)
    };

    return trackSprites[mask];
}
