#include "action_registry.h"
#include <string.h>

// Centralized registry for all InputAction metadata.
// This is the single source of truth for action names, keys, bar display text,
// mode/submode requirements, and parent-child relationships.
// Adding a new action here automatically gives it a bar button, key binding,
// and back-one-level support.

const ActionDef ACTION_REGISTRY[] = {
    // ACTION_NONE - no action selected
    {
        .action = ACTION_NONE,
        .name = "NONE",
        .barDisplayText = NULL,
        .barKey = 0,
        .barUnderlinePos = -1,
        .requiredMode = MODE_NORMAL,
        .requiredSubMode = SUBMODE_NONE,
        .parentAction = ACTION_NONE,
        .canDrag = false,
        .canErase = false
    },
    
    // ========================================================================
    // MODE_DRAW actions (top-level)
    // ========================================================================
    
    {
        .action = ACTION_DRAW_WALL,
        .twin = ACTION_WORK_CONSTRUCT,
        .hints = { "L-drag place", "R-drag erase" },
        .name = "WALL",
        .barDisplayText = "Wall",
        .barKey = 'w',
        .barUnderlinePos = 0,
        .requiredMode = MODE_DRAW,
        .requiredSubMode = SUBMODE_NONE,
        .parentAction = ACTION_NONE,
        .canDrag = true,
        .canErase = true
    },
    {
        .action = ACTION_DRAW_FLOOR,
        .twin = ACTION_WORK_FLOOR,
        .hints = { "L-drag place" },
        .name = "FLOOR",
        .barDisplayText = "Floor",
        .barKey = 'f',
        .barUnderlinePos = 0,
        .requiredMode = MODE_DRAW,
        .requiredSubMode = SUBMODE_NONE,
        .parentAction = ACTION_NONE,
        .canDrag = true,
        .canErase = false
    },
    {
        .action = ACTION_DRAW_LADDER,
        .twin = ACTION_WORK_LADDER,
        .hints = { "L-drag place" },
        .name = "LADDER",
        .barDisplayText = "Ladder",
        .barKey = 'l',
        .barUnderlinePos = 0,
        .requiredMode = MODE_DRAW,
        .requiredSubMode = SUBMODE_NONE,
        .parentAction = ACTION_NONE,
        .canDrag = true,
        .canErase = false
    },
    {
        .action = ACTION_DRAW_RAMP,
        .twin = ACTION_WORK_RAMP,
        .hints = { "L-drag place", "R-drag erase" },
        .name = "RAMP",
        .barDisplayText = "Ramp",
        .barKey = 'r',
        .barUnderlinePos = 0,
        .requiredMode = MODE_DRAW,
        .requiredSubMode = SUBMODE_NONE,
        .parentAction = ACTION_NONE,
        .canDrag = false,
        .canErase = true
    },
    {
        .action = ACTION_DRAW_STOCKPILE,
        .tab = TOOLTAB_BUILD, .group = "Zones",
        .hints = { "L-drag create", "R-drag erase" },
        .name = "STOCKPILE",
        .barDisplayText = "Stockpile",
        .barKey = 's',
        .barUnderlinePos = 0,
        .requiredMode = MODE_DRAW,
        .requiredSubMode = SUBMODE_NONE,
        .parentAction = ACTION_NONE,
        .canDrag = true,
        .canErase = true
    },
    {
        .action = ACTION_DRAW_REFUSE_PILE,
        .tab = TOOLTAB_BUILD, .group = "Zones",
        .hints = { "L-drag create", "R-drag erase" },
        .name = "REFUSE_PILE",
        .barDisplayText = "Refuse pile",
        .barKey = 'e',
        .barUnderlinePos = 1,
        .requiredMode = MODE_DRAW,
        .requiredSubMode = SUBMODE_NONE,
        .parentAction = ACTION_NONE,
        .canDrag = true,
        .canErase = true
    },

    // DRAW > SOIL (category)
    {
        .action = ACTION_DRAW_SOIL,
        .tab = TOOLTAB_DEV, .group = "Soil", .devOnly = true,
        .name = "SOIL",
        .barDisplayText = "sOil",
        .barKey = 'o',
        .barUnderlinePos = 1,
        .requiredMode = MODE_DRAW,
        .requiredSubMode = SUBMODE_NONE,
        .parentAction = ACTION_NONE,
        .canDrag = false,
        .canErase = false
    },
    
    // DRAW > TRANSPORT (category)
    {
        .action = ACTION_DRAW_TRANSPORT,
        .tab = TOOLTAB_BUILD, .group = "Transport", .devOnly = true,
        .name = "TRANSPORT",
        .barDisplayText = "traiN",
        .barKey = 'n',
        .barUnderlinePos = 4,
        .requiredMode = MODE_DRAW,
        .requiredSubMode = SUBMODE_NONE,
        .parentAction = ACTION_NONE,
        .canDrag = false,
        .canErase = false
    },
    
    // DRAW > WORKSHOP (category)
    {
        .action = ACTION_DRAW_WORKSHOP,
        .twin = ACTION_WORK_WORKSHOP,
        .name = "WORKSHOP",
        .barDisplayText = "workshop(T)",
        .barKey = 't',
        .barUnderlinePos = 9,
        .requiredMode = MODE_DRAW,
        .requiredSubMode = SUBMODE_NONE,
        .parentAction = ACTION_NONE,
        .canDrag = false,
        .canErase = false
    },
    
    // ========================================================================
    // MODE_DRAW > SOIL children
    // ========================================================================
    
    {
        .action = ACTION_DRAW_SOIL_DIRT,
        .hints = { "L-drag place", "+Shift=pile mode" },
        .name = "DIRT",
        .barDisplayText = "Dirt",
        .barKey = 'd',
        .barUnderlinePos = 0,
        .requiredMode = MODE_DRAW,
        .requiredSubMode = SUBMODE_NONE,
        .parentAction = ACTION_DRAW_SOIL,
        .canDrag = true,
        .canErase = false
    },
    {
        .action = ACTION_DRAW_SOIL_CLAY,
        .hints = { "L-drag place", "+Shift=pile mode" },
        .name = "CLAY",
        .barDisplayText = "Clay",
        .barKey = 'c',
        .barUnderlinePos = 0,
        .requiredMode = MODE_DRAW,
        .requiredSubMode = SUBMODE_NONE,
        .parentAction = ACTION_DRAW_SOIL,
        .canDrag = true,
        .canErase = false
    },
    {
        .action = ACTION_DRAW_SOIL_GRAVEL,
        .hints = { "L-drag place", "+Shift=pile mode" },
        .name = "GRAVEL",
        .barDisplayText = "Gravel",
        .barKey = 'g',
        .barUnderlinePos = 0,
        .requiredMode = MODE_DRAW,
        .requiredSubMode = SUBMODE_NONE,
        .parentAction = ACTION_DRAW_SOIL,
        .canDrag = true,
        .canErase = false
    },
    {
        .action = ACTION_DRAW_SOIL_SAND,
        .hints = { "L-drag place", "+Shift=pile mode" },
        .name = "SAND",
        .barDisplayText = "Sand",
        .barKey = 's',
        .barUnderlinePos = 0,
        .requiredMode = MODE_DRAW,
        .requiredSubMode = SUBMODE_NONE,
        .parentAction = ACTION_DRAW_SOIL,
        .canDrag = true,
        .canErase = false
    },
    {
        .action = ACTION_DRAW_SOIL_PEAT,
        .hints = { "L-drag place", "+Shift=pile mode" },
        .name = "PEAT",
        .barDisplayText = "Peat",
        .barKey = 'p',
        .barUnderlinePos = 0,
        .requiredMode = MODE_DRAW,
        .requiredSubMode = SUBMODE_NONE,
        .parentAction = ACTION_DRAW_SOIL,
        .canDrag = true,
        .canErase = false
    },
    {
        .action = ACTION_DRAW_SOIL_ROCK,
        .hints = { "L-drag place", "+Shift=pile mode" },
        .name = "ROCK",
        .barDisplayText = "rocK",
        .barKey = 'k',
        .barUnderlinePos = 3,
        .requiredMode = MODE_DRAW,
        .requiredSubMode = SUBMODE_NONE,
        .parentAction = ACTION_DRAW_SOIL,
        .canDrag = true,
        .canErase = false
    },
    
    // ========================================================================
    // MODE_DRAW > WORKSHOP children
    // ========================================================================
    
    {
        .action = ACTION_DRAW_WORKSHOP_STONECUTTER,
        .twin = ACTION_WORK_WORKSHOP_STONECUTTER,
        .hints = { "L-click place" },
        .name = "STONECUTTER",
        .barDisplayText = "Stonecutter",
        .barKey = 's',
        .barUnderlinePos = 0,
        .requiredMode = MODE_DRAW,
        .requiredSubMode = SUBMODE_NONE,
        .parentAction = ACTION_DRAW_WORKSHOP,
        .canDrag = true,
        .canErase = false
    },
    {
        .action = ACTION_DRAW_WORKSHOP_SAWMILL,
        .twin = ACTION_WORK_WORKSHOP_SAWMILL,
        .hints = { "L-click place" },
        .name = "SAWMILL",
        .barDisplayText = "sAwmill",
        .barKey = 'a',
        .barUnderlinePos = 1,
        .requiredMode = MODE_DRAW,
        .requiredSubMode = SUBMODE_NONE,
        .parentAction = ACTION_DRAW_WORKSHOP,
        .canDrag = true,
        .canErase = false
    },
    {
        .action = ACTION_DRAW_WORKSHOP_KILN,
        .twin = ACTION_WORK_WORKSHOP_KILN,
        .hints = { "L-click place" },
        .name = "KILN",
        .barDisplayText = "Kiln",
        .barKey = 'k',
        .barUnderlinePos = 0,
        .requiredMode = MODE_DRAW,
        .requiredSubMode = SUBMODE_NONE,
        .parentAction = ACTION_DRAW_WORKSHOP,
        .canDrag = true,
        .canErase = false
    },
    {
        .action = ACTION_DRAW_WORKSHOP_CHARCOAL_PIT,
        .twin = ACTION_WORK_WORKSHOP_CHARCOAL_PIT,
        .hints = { "L-click place" },
        .name = "CHARCOAL PIT",
        .barDisplayText = "Charcoal pit",
        .barKey = 'c',
        .barUnderlinePos = 0,
        .requiredMode = MODE_DRAW,
        .requiredSubMode = SUBMODE_NONE,
        .parentAction = ACTION_DRAW_WORKSHOP,
        .canDrag = true,
        .canErase = false
    },
    {
        .action = ACTION_DRAW_WORKSHOP_HEARTH,
        .twin = ACTION_WORK_WORKSHOP_HEARTH,
        .hints = { "L-click place" },
        .name = "HEARTH",
        .barDisplayText = "Hearth",
        .barKey = 'h',
        .barUnderlinePos = 0,
        .requiredMode = MODE_DRAW,
        .requiredSubMode = SUBMODE_NONE,
        .parentAction = ACTION_DRAW_WORKSHOP,
        .canDrag = true,
        .canErase = false
    },
    {
        .action = ACTION_DRAW_WORKSHOP_DRYING_RACK,
        .twin = ACTION_WORK_WORKSHOP_DRYING_RACK,
        .hints = { "L-click place" },
        .name = "DRYING RACK",
        .barDisplayText = "Drying rack",
        .barKey = 'd',
        .barUnderlinePos = 0,
        .requiredMode = MODE_DRAW,
        .requiredSubMode = SUBMODE_NONE,
        .parentAction = ACTION_DRAW_WORKSHOP,
        .canDrag = true,
        .canErase = false
    },
    {
        .action = ACTION_DRAW_WORKSHOP_ROPE_MAKER,
        .twin = ACTION_WORK_WORKSHOP_ROPE_MAKER,
        .hints = { "L-click place" },
        .name = "ROPE MAKER",
        .barDisplayText = "Rope maker",
        .barKey = 'r',
        .barUnderlinePos = 0,
        .requiredMode = MODE_DRAW,
        .requiredSubMode = SUBMODE_NONE,
        .parentAction = ACTION_DRAW_WORKSHOP,
        .canDrag = true,
        .canErase = false
    },
    {
        .action = ACTION_DRAW_WORKSHOP_CARPENTER,
        .twin = ACTION_WORK_WORKSHOP_CARPENTER,
        .hints = { "L-click place" },
        .name = "CARPENTER",
        .barDisplayText = "Carpenter",
        .barKey = 'p',
        .barUnderlinePos = 3,
        .requiredMode = MODE_DRAW,
        .requiredSubMode = SUBMODE_NONE,
        .parentAction = ACTION_DRAW_WORKSHOP,
        .canDrag = true,
        .canErase = false
    },
    {
        .action = ACTION_DRAW_WORKSHOP_CAMPFIRE,
        .twin = ACTION_WORK_WORKSHOP_CAMPFIRE,
        .name = "FIRE PIT",
        .barDisplayText = "Fire pit",
        .barKey = 'f',
        .barUnderlinePos = 0,
        .requiredMode = MODE_DRAW,
        .requiredSubMode = SUBMODE_NONE,
        .parentAction = ACTION_DRAW_WORKSHOP,
        .canDrag = true,
        .canErase = false
    },
    {
        .action = ACTION_DRAW_WORKSHOP_GROUND_FIRE,
        .twin = ACTION_WORK_WORKSHOP_GROUND_FIRE,
        .name = "GROUND FIRE",
        .barDisplayText = "Ground fire",
        .barKey = 'g',
        .barUnderlinePos = 0,
        .requiredMode = MODE_DRAW,
        .requiredSubMode = SUBMODE_NONE,
        .parentAction = ACTION_DRAW_WORKSHOP,
        .canDrag = true,
        .canErase = false
    },
    {
        .action = ACTION_DRAW_WORKSHOP_BUTCHER,
        .twin = ACTION_WORK_WORKSHOP_BUTCHER,
        .name = "BUTCHER",
        .barDisplayText = "Butcher",
        .barKey = 'b',
        .barUnderlinePos = 0,
        .requiredMode = MODE_DRAW,
        .requiredSubMode = SUBMODE_NONE,
        .parentAction = ACTION_DRAW_WORKSHOP,
        .canDrag = true,
        .canErase = false
    },
    {
        .action = ACTION_DRAW_WORKSHOP_COMPOST_PILE,
        .twin = ACTION_WORK_WORKSHOP_COMPOST_PILE,
        .name = "COMPOST_PILE",
        .barDisplayText = "Compost Pile",
        .barKey = 'o',
        .barUnderlinePos = 1,
        .requiredMode = MODE_DRAW,
        .requiredSubMode = SUBMODE_NONE,
        .parentAction = ACTION_DRAW_WORKSHOP,
        .canDrag = true,
        .canErase = false
    },
    {
        .action = ACTION_DRAW_WORKSHOP_QUERN,
        .twin = ACTION_WORK_WORKSHOP_QUERN,
        .name = "QUERN",
        .barDisplayText = "Quern",
        .barKey = 'q',
        .barUnderlinePos = 0,
        .requiredMode = MODE_DRAW,
        .requiredSubMode = SUBMODE_NONE,
        .parentAction = ACTION_DRAW_WORKSHOP,
        .canDrag = true,
        .canErase = false
    },
    {
        .action = ACTION_DRAW_WORKSHOP_LOOM,
        .twin = ACTION_WORK_WORKSHOP_LOOM,
        .name = "LOOM",
        .barDisplayText = "Loom",
        .barKey = 'l',
        .barUnderlinePos = 0,
        .requiredMode = MODE_DRAW,
        .requiredSubMode = SUBMODE_NONE,
        .parentAction = ACTION_DRAW_WORKSHOP,
        .canDrag = true,
        .canErase = false
    },
    {
        .action = ACTION_DRAW_WORKSHOP_TANNING_RACK,
        .twin = ACTION_WORK_WORKSHOP_TANNING_RACK,
        .name = "TANNING_RACK",
        .barDisplayText = "Tanning Rack",
        .barKey = 'n',
        .barUnderlinePos = 2,
        .requiredMode = MODE_DRAW,
        .requiredSubMode = SUBMODE_NONE,
        .parentAction = ACTION_DRAW_WORKSHOP,
        .canDrag = true,
        .canErase = false
    },
    {
        .action = ACTION_DRAW_WORKSHOP_TAILOR,
        .twin = ACTION_WORK_WORKSHOP_TAILOR,
        .name = "TAILOR",
        .barDisplayText = "Tailor",
        .barKey = 't',
        .barUnderlinePos = 0,
        .requiredMode = MODE_DRAW,
        .requiredSubMode = SUBMODE_NONE,
        .parentAction = ACTION_DRAW_WORKSHOP,
        .canDrag = true,
        .canErase = false
    },
    {
        .action = ACTION_DRAW_WORKSHOP_MUD_MIXER,
        .twin = ACTION_WORK_WORKSHOP_MUD_MIXER,
        .name = "MUD MIXER",
        .barDisplayText = "Mud mixer",
        .barKey = 'm',
        .barUnderlinePos = 0,
        .requiredMode = MODE_DRAW,
        .requiredSubMode = SUBMODE_NONE,
        .parentAction = ACTION_DRAW_WORKSHOP,
        .canDrag = true,
        .canErase = false
    },
    {
        .action = ACTION_DRAW_WORKSHOP_STOVE,
        .twin = ACTION_WORK_WORKSHOP_STOVE,
        .name = "STOVE",
        .barDisplayText = "Stove",
        .barKey = 'v',
        .barUnderlinePos = 3,
        .requiredMode = MODE_DRAW,
        .requiredSubMode = SUBMODE_NONE,
        .parentAction = ACTION_DRAW_WORKSHOP,
        .canDrag = true,
        .canErase = false
    },
    {
        .action = ACTION_DRAW_WORKSHOP_COUNTER,
        .twin = ACTION_WORK_WORKSHOP_COUNTER,
        .name = "COUNTER",
        .barDisplayText = "coUnter",
        .barKey = 'u',
        .barUnderlinePos = 2,
        .requiredMode = MODE_DRAW,
        .requiredSubMode = SUBMODE_NONE,
        .parentAction = ACTION_DRAW_WORKSHOP,
        .canDrag = true,
        .canErase = false
    },

    // ========================================================================
    // MODE_DRAW > TRANSPORT children
    // ========================================================================
    
    {
        .action = ACTION_DRAW_TRACK,
        .name = "TRACK",
        .barDisplayText = "Track",
        .barKey = 't',
        .barUnderlinePos = 0,
        .requiredMode = MODE_DRAW,
        .requiredSubMode = SUBMODE_NONE,
        .parentAction = ACTION_DRAW_TRANSPORT,
        .canDrag = true,
        .canErase = true
    },
    {
        .action = ACTION_DRAW_TRAIN,
        .name = "TRAIN",
        .barDisplayText = "traiN",
        .barKey = 'n',
        .barUnderlinePos = 4,
        .requiredMode = MODE_DRAW,
        .requiredSubMode = SUBMODE_NONE,
        .parentAction = ACTION_DRAW_TRANSPORT,
        .canDrag = false,
        .canErase = true
    },
    {
        .action = ACTION_DRAW_PLATFORM,
        .name = "PLATFORM",
        .barDisplayText = "Platform",
        .barKey = 'p',
        .barUnderlinePos = 0,
        .requiredMode = MODE_DRAW,
        .requiredSubMode = SUBMODE_NONE,
        .parentAction = ACTION_DRAW_TRANSPORT,
        .canDrag = true,
        .canErase = true
    },
    {
        .action = ACTION_DRAW_WIDETRACK,
        .name = "WIDE TRACK",
        .barDisplayText = "Wide track",
        .barKey = 'w',
        .barUnderlinePos = 0,
        .requiredMode = MODE_DRAW,
        .requiredSubMode = SUBMODE_NONE,
        .parentAction = ACTION_DRAW_TRANSPORT,
        .canDrag = true,
        .canErase = true
    },
    {
        .action = ACTION_WORK_HARVEST_BERRY,
        .name = "HARVEST BERRY",
        .barDisplayText = "harvest Berry",
        .barKey = 'b',
        .barUnderlinePos = 8,
        .requiredMode = MODE_WORK,
        .requiredSubMode = SUBMODE_HARVEST,
        .parentAction = ACTION_NONE,
        .canDrag = true,
        .canErase = true
    },
    {
        .action = ACTION_WORK_KNAP,
        .name = "KNAP",
        .barDisplayText = "Knap stone",
        .barKey = 'k',
        .barUnderlinePos = 0,
        .requiredMode = MODE_WORK,
        .requiredSubMode = SUBMODE_HARVEST,
        .parentAction = ACTION_NONE,
        .canDrag = true,
        .canErase = true
    },
    {
        .action = ACTION_WORK_DIG_ROOTS,
        .name = "DIG ROOTS",
        .barDisplayText = "dig Roots",
        .barKey = 'r',
        .barUnderlinePos = 4,
        .requiredMode = MODE_WORK,
        .requiredSubMode = SUBMODE_HARVEST,
        .parentAction = ACTION_NONE,
        .canDrag = true,
        .canErase = true
    },
    
    // ========================================================================
    // MODE_WORK > SUBMODE_DIG actions
    // ========================================================================
    
    {
        .action = ACTION_WORK_MINE,
        .name = "MINE",
        .barDisplayText = "Mine",
        .barKey = 'm',
        .barUnderlinePos = 0,
        .requiredMode = MODE_WORK,
        .requiredSubMode = SUBMODE_DIG,
        .parentAction = ACTION_NONE,
        .canDrag = true,
        .canErase = true
    },
    {
        .action = ACTION_WORK_CHANNEL,
        .name = "CHANNEL",
        .barDisplayText = "cHannel",
        .barKey = 'h',
        .barUnderlinePos = 1,
        .requiredMode = MODE_WORK,
        .requiredSubMode = SUBMODE_DIG,
        .parentAction = ACTION_NONE,
        .canDrag = true,
        .canErase = true
    },
    {
        .action = ACTION_WORK_DIG_RAMP,
        .name = "DIG RAMP",
        .barDisplayText = "dig Ramp",
        .barKey = 'r',
        .barUnderlinePos = 4,
        .requiredMode = MODE_WORK,
        .requiredSubMode = SUBMODE_DIG,
        .parentAction = ACTION_NONE,
        .canDrag = false,
        .canErase = true
    },
    {
        .action = ACTION_WORK_REMOVE_FLOOR,
        .name = "REMOVE FLOOR",
        .barDisplayText = "remove Floor",
        .barKey = 'f',
        .barUnderlinePos = 7,
        .requiredMode = MODE_WORK,
        .requiredSubMode = SUBMODE_DIG,
        .parentAction = ACTION_NONE,
        .canDrag = true,
        .canErase = true
    },
    {
        .action = ACTION_WORK_REMOVE_RAMP,
        .name = "REMOVE RAMP",
        .barDisplayText = "remove ramp(Z)",
        .barKey = 'z',
        .barUnderlinePos = 12,
        .requiredMode = MODE_WORK,
        .requiredSubMode = SUBMODE_DIG,
        .parentAction = ACTION_NONE,
        .canDrag = false,
        .canErase = true
    },
    {
        .action = ACTION_WORK_BLAST,
        .name = "BLAST",
        .barDisplayText = "Blast",
        .barKey = 'b',
        .barUnderlinePos = 0,
        .requiredMode = MODE_WORK,
        .requiredSubMode = SUBMODE_DIG,
        .parentAction = ACTION_NONE,
        .canDrag = true,
        .canErase = true
    },
    
    // ========================================================================
    // MODE_WORK > SUBMODE_BUILD actions
    // ========================================================================
    
    {
        .action = ACTION_WORK_CONSTRUCT,
        .twin = ACTION_DRAW_WALL,
        .hints = { "L-drag designate", "R-drag cancel" },
        .name = "WALL",
        .barDisplayText = "Wall",
        .barKey = 'w',
        .barUnderlinePos = 0,
        .requiredMode = MODE_WORK,
        .requiredSubMode = SUBMODE_BUILD,
        .parentAction = ACTION_NONE,
        .canDrag = true,
        .canErase = true
    },
    {
        .action = ACTION_WORK_FLOOR,
        .twin = ACTION_DRAW_FLOOR,
        .hints = { "L-drag designate", "R-drag cancel" },
        .name = "FLOOR",
        .barDisplayText = "Floor",
        .barKey = 'f',
        .barUnderlinePos = 0,
        .requiredMode = MODE_WORK,
        .requiredSubMode = SUBMODE_BUILD,
        .parentAction = ACTION_NONE,
        .canDrag = true,
        .canErase = true
    },
    {
        .action = ACTION_WORK_LADDER,
        .twin = ACTION_DRAW_LADDER,
        .hints = { "L-drag designate", "R-drag cancel" },
        .name = "LADDER",
        .barDisplayText = "Ladder",
        .barKey = 'l',
        .barUnderlinePos = 0,
        .requiredMode = MODE_WORK,
        .requiredSubMode = SUBMODE_BUILD,
        .parentAction = ACTION_NONE,
        .canDrag = true,
        .canErase = true
    },
    {
        .action = ACTION_WORK_RAMP,
        .twin = ACTION_DRAW_RAMP,
        .hints = { "L-drag designate", "R-drag cancel" },
        .name = "RAMP",
        .barDisplayText = "Ramp",
        .barKey = 'r',
        .barUnderlinePos = 0,
        .requiredMode = MODE_WORK,
        .requiredSubMode = SUBMODE_BUILD,
        .parentAction = ACTION_NONE,
        .canDrag = false,
        .canErase = true
    },
    {
        .action = ACTION_WORK_FURNITURE,
        .tab = TOOLTAB_OBJECTS, .group = "Furniture",
        .hints = { "L-drag designate", "R-drag cancel" },
        .name = "FURNITURE",
        .barDisplayText = "Furniture",
        .barKey = 'u',
        .barUnderlinePos = 1,
        .requiredMode = MODE_WORK,
        .requiredSubMode = SUBMODE_BUILD,
        .parentAction = ACTION_NONE,
        .canDrag = true,
        .canErase = true
    },
    
    {
        .action = ACTION_WORK_DOOR,
        .hints = { "L-drag designate", "R-drag cancel" },
        .name = "DOOR",
        .barDisplayText = "Door",
        .barKey = 'd',
        .barUnderlinePos = 0,
        .requiredMode = MODE_WORK,
        .requiredSubMode = SUBMODE_BUILD,
        .parentAction = ACTION_NONE,
        .canDrag = true,
        .canErase = true
    },
    {
        .action = ACTION_WORK_FENCE,   // railings and gates: a pen for animals (choices: railing, gate)
        .hints = { "L-drag designate", "R-drag cancel" },
        .name = "FENCE",
        .barDisplayText = "feNce",
        .barKey = 'n',
        .barUnderlinePos = 2,
        .requiredMode = MODE_WORK,
        .requiredSubMode = SUBMODE_BUILD,
        .parentAction = ACTION_NONE,
        .canDrag = true,
        .canErase = true
    },
    {
        .action = ACTION_WORK_BELT,
        .hints = { "L-drag designate", "R-drag remove" },
        .name = "BELT",
        .barDisplayText = "Belt",
        .barKey = 'b',
        .barUnderlinePos = 0,
        .requiredMode = MODE_WORK,
        .requiredSubMode = SUBMODE_BUILD,
        .parentAction = ACTION_NONE,
        .canDrag = true,
        .canErase = true
    },
    {
        .action = ACTION_WORK_DRAIN,
        .hints = { "L-drag: a drain from corner to corner (along x, then y)", "1 bricks per cell", "R-drag remove" },
        .name = "DRAIN",
        .barDisplayText = "Pipe drain",
        .barKey = 'p',
        .barUnderlinePos = 0,
        .requiredMode = MODE_WORK,
        .requiredSubMode = SUBMODE_BUILD,
        .parentAction = ACTION_NONE,
        .canDrag = true,
        .canErase = true
    },
    {
        .action = ACTION_WORK_DRAIN_OUTLET,
        .hints = { "Click: where a drain flows out (2 bricks)", "R-click remove" },
        .name = "OUTLET",
        .barDisplayText = "Outlet",
        .barKey = 'o',
        .barUnderlinePos = 0,
        .requiredMode = MODE_WORK,
        .requiredSubMode = SUBMODE_BUILD,
        .parentAction = ACTION_NONE,
        .canDrag = true,
        .canErase = true
    },
    {
        .action = ACTION_WORK_SHAFT,
        .hints = { "Shaft: from here up one level", "On a shaft top: one more level", "L-drag designate", "R-drag take down" },
        .name = "ELEVATOR",
        .barDisplayText = "Elevator",
        .barKey = 'e',
        .barUnderlinePos = 0,
        .requiredMode = MODE_WORK,
        .requiredSubMode = SUBMODE_BUILD,
        .parentAction = ACTION_NONE,
        .canDrag = true,
        .canErase = true
    },
    
    {
        .action = ACTION_WORK_WORKSHOP,
        .tab = TOOLTAB_OBJECTS, .group = "Workshops",
        .twin = ACTION_DRAW_WORKSHOP,
        .name = "WORKSHOP",
        .barDisplayText = "worksHop",
        .barKey = 'h',
        .barUnderlinePos = 5,
        .requiredMode = MODE_WORK,
        .requiredSubMode = SUBMODE_BUILD,
        .parentAction = ACTION_NONE,
        .canDrag = false,
        .canErase = false
    },
    {
        .action = ACTION_WORK_WORKSHOP_CAMPFIRE,
        .twin = ACTION_DRAW_WORKSHOP_CAMPFIRE,
        .name = "FIRE PIT",
        .barDisplayText = "Fire pit",
        .barKey = 'f',
        .barUnderlinePos = 0,
        .requiredMode = MODE_WORK,
        .requiredSubMode = SUBMODE_BUILD,
        .parentAction = ACTION_WORK_WORKSHOP,
        .canDrag = false,
        .canErase = true
    },
    {
        .action = ACTION_WORK_WORKSHOP_GROUND_FIRE,
        .twin = ACTION_DRAW_WORKSHOP_GROUND_FIRE,
        .name = "GROUND FIRE",
        .barDisplayText = "Ground fire",
        .barKey = 'g',
        .barUnderlinePos = 0,
        .requiredMode = MODE_WORK,
        .requiredSubMode = SUBMODE_BUILD,
        .parentAction = ACTION_WORK_WORKSHOP,
        .canDrag = false,
        .canErase = true
    },
    {
        .action = ACTION_WORK_WORKSHOP_BUTCHER,
        .twin = ACTION_DRAW_WORKSHOP_BUTCHER,
        .name = "BUTCHER",
        .barDisplayText = "Butcher",
        .barKey = 'b',
        .barUnderlinePos = 0,
        .requiredMode = MODE_WORK,
        .requiredSubMode = SUBMODE_BUILD,
        .parentAction = ACTION_WORK_WORKSHOP,
        .canDrag = false,
        .canErase = true
    },
    {
        .action = ACTION_WORK_WORKSHOP_COMPOST_PILE,
        .twin = ACTION_DRAW_WORKSHOP_COMPOST_PILE,
        .name = "COMPOST PILE",
        .barDisplayText = "Compost Pile",
        .barKey = 'o',
        .barUnderlinePos = 1,
        .requiredMode = MODE_WORK,
        .requiredSubMode = SUBMODE_BUILD,
        .parentAction = ACTION_WORK_WORKSHOP,
        .canDrag = false,
        .canErase = true
    },
    {
        .action = ACTION_WORK_WORKSHOP_QUERN,
        .twin = ACTION_DRAW_WORKSHOP_QUERN,
        .name = "QUERN",
        .barDisplayText = "Quern",
        .barKey = 'q',
        .barUnderlinePos = 0,
        .requiredMode = MODE_WORK,
        .requiredSubMode = SUBMODE_BUILD,
        .parentAction = ACTION_WORK_WORKSHOP,
        .canDrag = false,
        .canErase = true
    },
    {
        .action = ACTION_WORK_WORKSHOP_LOOM,
        .twin = ACTION_DRAW_WORKSHOP_LOOM,
        .name = "LOOM",
        .barDisplayText = "Loom",
        .barKey = 'l',
        .barUnderlinePos = 0,
        .requiredMode = MODE_WORK,
        .requiredSubMode = SUBMODE_BUILD,
        .parentAction = ACTION_WORK_WORKSHOP,
        .canDrag = false,
        .canErase = true
    },
    {
        .action = ACTION_WORK_WORKSHOP_TANNING_RACK,
        .twin = ACTION_DRAW_WORKSHOP_TANNING_RACK,
        .name = "TANNING_RACK",
        .barDisplayText = "Tanning Rack",
        .barKey = 'n',
        .barUnderlinePos = 2,
        .requiredMode = MODE_WORK,
        .requiredSubMode = SUBMODE_BUILD,
        .parentAction = ACTION_WORK_WORKSHOP,
        .canDrag = false,
        .canErase = true
    },
    {
        .action = ACTION_WORK_WORKSHOP_TAILOR,
        .twin = ACTION_DRAW_WORKSHOP_TAILOR,
        .name = "TAILOR",
        .barDisplayText = "Tailor",
        .barKey = 't',
        .barUnderlinePos = 0,
        .requiredMode = MODE_WORK,
        .requiredSubMode = SUBMODE_BUILD,
        .parentAction = ACTION_WORK_WORKSHOP,
        .canDrag = false,
        .canErase = true
    },
    {
        .action = ACTION_WORK_WORKSHOP_DRYING_RACK,
        .twin = ACTION_DRAW_WORKSHOP_DRYING_RACK,
        .name = "DRYING RACK",
        .barDisplayText = "Drying Rack",
        .barKey = 'd',
        .barUnderlinePos = 0,
        .requiredMode = MODE_WORK,
        .requiredSubMode = SUBMODE_BUILD,
        .parentAction = ACTION_WORK_WORKSHOP,
        .canDrag = false,
        .canErase = true
    },
    {
        .action = ACTION_WORK_WORKSHOP_ROPE_MAKER,
        .twin = ACTION_DRAW_WORKSHOP_ROPE_MAKER,
        .name = "ROPE MAKER",
        .barDisplayText = "Rope Maker",
        .barKey = 'm',
        .barUnderlinePos = 5,
        .requiredMode = MODE_WORK,
        .requiredSubMode = SUBMODE_BUILD,
        .parentAction = ACTION_WORK_WORKSHOP,
        .canDrag = false,
        .canErase = true
    },
    {
        .action = ACTION_WORK_WORKSHOP_CHARCOAL_PIT,
        .twin = ACTION_DRAW_WORKSHOP_CHARCOAL_PIT,
        .name = "CHARCOAL PIT",
        .barDisplayText = "Charcoal Pit",
        .barKey = 'c',
        .barUnderlinePos = 0,
        .requiredMode = MODE_WORK,
        .requiredSubMode = SUBMODE_BUILD,
        .parentAction = ACTION_WORK_WORKSHOP,
        .canDrag = false,
        .canErase = true
    },
    {
        .action = ACTION_WORK_WORKSHOP_HEARTH,
        .twin = ACTION_DRAW_WORKSHOP_HEARTH,
        .name = "HEARTH",
        .barDisplayText = "Hearth",
        .barKey = 'h',
        .barUnderlinePos = 0,
        .requiredMode = MODE_WORK,
        .requiredSubMode = SUBMODE_BUILD,
        .parentAction = ACTION_WORK_WORKSHOP,
        .canDrag = false,
        .canErase = true
    },
    {
        .action = ACTION_WORK_WORKSHOP_STONECUTTER,
        .twin = ACTION_DRAW_WORKSHOP_STONECUTTER,
        .name = "STONECUTTER",
        .barDisplayText = "Stonecutter",
        .barKey = 's',
        .barUnderlinePos = 0,
        .requiredMode = MODE_WORK,
        .requiredSubMode = SUBMODE_BUILD,
        .parentAction = ACTION_WORK_WORKSHOP,
        .canDrag = false,
        .canErase = true
    },
    {
        .action = ACTION_WORK_WORKSHOP_SAWMILL,
        .twin = ACTION_DRAW_WORKSHOP_SAWMILL,
        .name = "SAWMILL",
        .barDisplayText = "Sawmill",
        .barKey = 'w',
        .barUnderlinePos = 2,
        .requiredMode = MODE_WORK,
        .requiredSubMode = SUBMODE_BUILD,
        .parentAction = ACTION_WORK_WORKSHOP,
        .canDrag = false,
        .canErase = true
    },
    {
        .action = ACTION_WORK_WORKSHOP_KILN,
        .twin = ACTION_DRAW_WORKSHOP_KILN,
        .name = "KILN",
        .barDisplayText = "Kiln",
        .barKey = 'k',
        .barUnderlinePos = 0,
        .requiredMode = MODE_WORK,
        .requiredSubMode = SUBMODE_BUILD,
        .parentAction = ACTION_WORK_WORKSHOP,
        .canDrag = false,
        .canErase = true
    },
    {
        .action = ACTION_WORK_WORKSHOP_CARPENTER,
        .twin = ACTION_DRAW_WORKSHOP_CARPENTER,
        .name = "CARPENTER",
        .barDisplayText = "Carpenter",
        .barKey = 'p',
        .barUnderlinePos = 3,
        .requiredMode = MODE_WORK,
        .requiredSubMode = SUBMODE_BUILD,
        .parentAction = ACTION_WORK_WORKSHOP,
        .canDrag = false,
        .canErase = true
    },
    {
        .action = ACTION_WORK_WORKSHOP_MUD_MIXER,
        .twin = ACTION_DRAW_WORKSHOP_MUD_MIXER,
        .name = "MUD MIXER",
        .barDisplayText = "Mud mixer",
        .barKey = 'x',
        .barUnderlinePos = 6,
        .requiredMode = MODE_WORK,
        .requiredSubMode = SUBMODE_BUILD,
        .parentAction = ACTION_WORK_WORKSHOP,
        .canDrag = false,
        .canErase = true
    },
    {
        .action = ACTION_WORK_WORKSHOP_STOVE,
        .twin = ACTION_DRAW_WORKSHOP_STOVE,
        .name = "STOVE",
        .barDisplayText = "stoVe",
        .barKey = 'v',
        .barUnderlinePos = 3,
        .requiredMode = MODE_WORK,
        .requiredSubMode = SUBMODE_BUILD,
        .parentAction = ACTION_WORK_WORKSHOP,
        .canDrag = false,
        .canErase = true
    },
    {
        .action = ACTION_WORK_WORKSHOP_COUNTER,
        .twin = ACTION_DRAW_WORKSHOP_COUNTER,
        .name = "COUNTER",
        .barDisplayText = "coUnter",
        .barKey = 'u',
        .barUnderlinePos = 2,
        .requiredMode = MODE_WORK,
        .requiredSubMode = SUBMODE_BUILD,
        .parentAction = ACTION_WORK_WORKSHOP,
        .canDrag = false,
        .canErase = true
    },

    // ========================================================================
    // MODE_WORK > SUBMODE_HARVEST actions
    // ========================================================================
    
    {
        .action = ACTION_WORK_CHOP,
        .name = "CHOP TREE",
        .barDisplayText = "Chop tree",
        .barKey = 'c',
        .barUnderlinePos = 0,
        .requiredMode = MODE_WORK,
        .requiredSubMode = SUBMODE_HARVEST,
        .parentAction = ACTION_NONE,
        .canDrag = false,
        .canErase = true
    },
    {
        .action = ACTION_WORK_CHOP_FELLED,
        .name = "CHOP FELLED",
        .barDisplayText = "chop Felled",
        .barKey = 'f',
        .barUnderlinePos = 5,
        .requiredMode = MODE_WORK,
        .requiredSubMode = SUBMODE_HARVEST,
        .parentAction = ACTION_NONE,
        .canDrag = false,
        .canErase = true
    },
    {
        .action = ACTION_WORK_GATHER_GRASS,
        .name = "GATHER GRASS",
        .barDisplayText = "gather Grass",
        .barKey = 'g',
        .barUnderlinePos = 7,
        .requiredMode = MODE_WORK,
        .requiredSubMode = SUBMODE_HARVEST,
        .parentAction = ACTION_NONE,
        .canDrag = true,
        .canErase = true
    },
    {
        .action = ACTION_WORK_GATHER_REEDS,
        .name = "GATHER REEDS",
        .barDisplayText = "gather rEeds",
        .barKey = 'e',
        .barUnderlinePos = 8,
        .requiredMode = MODE_WORK,
        .requiredSubMode = SUBMODE_HARVEST,
        .parentAction = ACTION_NONE,
        .canDrag = true,
        .canErase = true
    },
    {
        .action = ACTION_WORK_GATHER_SAPLING,
        .name = "GATHER SAPLING",
        .barDisplayText = "gather Sapling",
        .barKey = 's',
        .barUnderlinePos = 7,
        .requiredMode = MODE_WORK,
        .requiredSubMode = SUBMODE_HARVEST,
        .parentAction = ACTION_NONE,
        .canDrag = false,
        .canErase = true
    },
    {
        .action = ACTION_WORK_GATHER_TREE,
        .name = "GATHER TREE",
        .barDisplayText = "gather Tree",
        .barKey = 't',
        .barUnderlinePos = 7,
        .requiredMode = MODE_WORK,
        .requiredSubMode = SUBMODE_HARVEST,
        .parentAction = ACTION_NONE,
        .canDrag = true,
        .canErase = true
    },
    {
        .action = ACTION_WORK_PLANT_SAPLING,
        .name = "PLANT SAPLING",
        .barDisplayText = "Plant sapling",
        .barKey = 'p',
        .barUnderlinePos = 0,
        .requiredMode = MODE_WORK,
        .requiredSubMode = SUBMODE_HARVEST,
        .parentAction = ACTION_NONE,
        .canDrag = false,
        .canErase = true
    },
    
    // ========================================================================
    // MODE_WORK > SUBMODE_NONE (top-level WORK actions)
    // ========================================================================
    
    {
        .action = ACTION_WORK_OPERATE_DOOR,
        .tab = TOOLTAB_ORDERS,
        .name = "DOORS",
        .barDisplayText = "dOors",
        .barKey = 'o',
        .barUnderlinePos = 1,
        .requiredMode = MODE_WORK,
        .requiredSubMode = SUBMODE_NONE,
        .parentAction = ACTION_NONE,
        .canDrag = true,
        .canErase = true
    },
    {
        .action = ACTION_WORK_CLEAN,
        .tab = TOOLTAB_ORDERS,
        .name = "CLEAN",
        .barDisplayText = "Clean",
        .barKey = 'c',
        .barUnderlinePos = 0,
        .requiredMode = MODE_WORK,
        .requiredSubMode = SUBMODE_NONE,
        .parentAction = ACTION_NONE,
        .canDrag = true,
        .canErase = true
    },
    {
        .action = ACTION_WORK_GATHER,
        .tab = TOOLTAB_BUILD, .group = "Zones",
        .name = "GATHER",
        .barDisplayText = "Gather",
        .barKey = 'g',
        .barUnderlinePos = 0,
        .requiredMode = MODE_WORK,
        .requiredSubMode = SUBMODE_NONE,
        .parentAction = ACTION_NONE,
        .canDrag = true,
        .canErase = true
    },
    {
        .action = ACTION_WORK_EXPLORE,
        .tab = TOOLTAB_ORDERS,
        .name = "EXPLORE",
        .barDisplayText = "Explore",
        .barKey = 'e',
        .barUnderlinePos = 0,
        .requiredMode = MODE_WORK,
        .requiredSubMode = SUBMODE_NONE,
        .parentAction = ACTION_NONE,
        .canDrag = false,
        .canErase = true
    },
    {
        .action = ACTION_WORK_HUNT,
        .tab = TOOLTAB_ORDERS,
        .name = "HUNT",
        .barDisplayText = "hUnt",
        .barKey = 'u',
        .barUnderlinePos = 1,
        .requiredMode = MODE_WORK,
        .requiredSubMode = SUBMODE_NONE,
        .parentAction = ACTION_NONE,
        .canDrag = true,
        .canErase = true
    },
    {
        .action = ACTION_WORK_FARM,
        .tab = TOOLTAB_BUILD, .group = "Zones",
        .hints = { "L-drag designate", "R-drag cancel" },
        .name = "FARM",
        .barDisplayText = "Farm",
        .barKey = 'f',
        .barUnderlinePos = 0,
        .requiredMode = MODE_WORK,
        .requiredSubMode = SUBMODE_NONE,
        .parentAction = ACTION_NONE,
        .canDrag = true,
        .canErase = true
    },

    // ========================================================================
    // MODE_SANDBOX actions
    // ========================================================================
    
    {
        .action = ACTION_SANDBOX_WATER,
        .hints = { "L-drag add", "R-drag remove", "+Shift=source/drain" },
        .name = "WATER",
        .barDisplayText = "Water",
        .barKey = 'w',
        .barUnderlinePos = 0,
        .requiredMode = MODE_SANDBOX,
        .requiredSubMode = SUBMODE_NONE,
        .parentAction = ACTION_NONE,
        .canDrag = true,
        .canErase = true
    },
    {
        .action = ACTION_SANDBOX_FIRE,
        .hints = { "L-drag ignite", "R-drag extinguish", "+Shift=source" },
        .name = "FIRE",
        .barDisplayText = "Fire",
        .barKey = 'f',
        .barUnderlinePos = 0,
        .requiredMode = MODE_SANDBOX,
        .requiredSubMode = SUBMODE_NONE,
        .parentAction = ACTION_NONE,
        .canDrag = true,
        .canErase = true
    },
    {
        .action = ACTION_SANDBOX_HEAT,
        .name = "HEAT",
        .barDisplayText = "Heat",
        .barKey = 'h',
        .barUnderlinePos = 0,
        .requiredMode = MODE_SANDBOX,
        .requiredSubMode = SUBMODE_NONE,
        .parentAction = ACTION_NONE,
        .canDrag = true,
        .canErase = true
    },
    {
        .action = ACTION_SANDBOX_COLD,
        .name = "COLD",
        .barDisplayText = "cOld",
        .barKey = 'o',
        .barUnderlinePos = 1,
        .requiredMode = MODE_SANDBOX,
        .requiredSubMode = SUBMODE_NONE,
        .parentAction = ACTION_NONE,
        .canDrag = true,
        .canErase = true
    },
    {
        .action = ACTION_SANDBOX_SMOKE,
        .name = "SMOKE",
        .barDisplayText = "sMoke",
        .barKey = 'm',
        .barUnderlinePos = 1,
        .requiredMode = MODE_SANDBOX,
        .requiredSubMode = SUBMODE_NONE,
        .parentAction = ACTION_NONE,
        .canDrag = true,
        .canErase = true
    },
    {
        .action = ACTION_SANDBOX_STEAM,
        .name = "STEAM",
        .barDisplayText = "stEam",
        .barKey = 'e',
        .barUnderlinePos = 2,
        .requiredMode = MODE_SANDBOX,
        .requiredSubMode = SUBMODE_NONE,
        .parentAction = ACTION_NONE,
        .canDrag = true,
        .canErase = true
    },
    {
        .action = ACTION_SANDBOX_GRASS,
        .name = "GRASS",
        .barDisplayText = "Grass",
        .barKey = 'g',
        .barUnderlinePos = 0,
        .requiredMode = MODE_SANDBOX,
        .requiredSubMode = SUBMODE_NONE,
        .parentAction = ACTION_NONE,
        .canDrag = true,
        .canErase = true
    },
    {
        .action = ACTION_SANDBOX_TREE,
        .hints = { "L-click place", "R-drag remove" },
        .name = "TREE",
        .barDisplayText = "tRee",
        .barKey = 'r',
        .barUnderlinePos = 1,
        .requiredMode = MODE_SANDBOX,
        .requiredSubMode = SUBMODE_NONE,
        .parentAction = ACTION_NONE,
        .canDrag = false,
        .canErase = true
    },
    {
        .action = ACTION_SANDBOX_SCULPT,
        .hints = { "L-drag raise", "R-drag lower" },
        .name = "SCULPT",
        .barDisplayText = "sCulpt",
        .barKey = 'c',
        .barUnderlinePos = 1,
        .requiredMode = MODE_SANDBOX,
        .requiredSubMode = SUBMODE_NONE,
        .parentAction = ACTION_NONE,
        .canDrag = true,
        .canErase = true
    },
    {
        .action = ACTION_SANDBOX_LIGHT,
        .hints = { "L-drag place", "R-drag remove" },
        .name = "LIGHT",
        .barDisplayText = "Light",
        .barKey = 'l',
        .barUnderlinePos = 0,
        .requiredMode = MODE_SANDBOX,
        .requiredSubMode = SUBMODE_NONE,
        .parentAction = ACTION_NONE,
        .canDrag = false,
        .canErase = true
    },
    {
        .action = ACTION_SANDBOX_BUSH,
        .name = "BUSH",
        .barDisplayText = "Bush",
        .barKey = 'b',
        .barUnderlinePos = 0,
        .requiredMode = MODE_SANDBOX,
        .requiredSubMode = SUBMODE_NONE,
        .parentAction = ACTION_NONE,
        .canDrag = true,
        .canErase = true
    },
    {
        .action = ACTION_SANDBOX_MOVER,
        .name = "MOVER",
        .barDisplayText = "moVer",
        .barKey = 'v',
        .barUnderlinePos = 2,
        .requiredMode = MODE_SANDBOX,
        .requiredSubMode = SUBMODE_NONE,
        .parentAction = ACTION_NONE,
        .canDrag = false,
        .canErase = true
    },

    // DRAW > CITY (category): town roads and lots (town.c, docs/vision/town.md)
    {
        .action = ACTION_DRAW_TOWN,
        .tab = TOOLTAB_BUILD, .group = "Town", .devOnly = true,
        .name = "CITY",
        .barDisplayText = "City",
        .barKey = 'c',
        .barUnderlinePos = 0,
        .requiredMode = MODE_DRAW,
        .requiredSubMode = SUBMODE_NONE,
        .parentAction = ACTION_NONE,
        .canDrag = false,
        .canErase = false
    },
    {
        .action = ACTION_DRAW_ROAD,
        .hints = { "L-drag pave a road", "R-drag remove roads" },
        .name = "ROAD",
        .barDisplayText = "Road",
        .barKey = 'r',
        .barUnderlinePos = 0,
        .requiredMode = MODE_DRAW,
        .requiredSubMode = SUBMODE_NONE,
        .parentAction = ACTION_DRAW_TOWN,
        .canDrag = true,
        .canErase = true
    },
    {
        .action = ACTION_DRAW_LOT_HOME,
        .hints = { "L-drag a home lot along a road", "R-drag remove lots" },
        .name = "HOME",
        .barDisplayText = "Home",
        .barKey = 'h',
        .barUnderlinePos = 0,
        .requiredMode = MODE_DRAW,
        .requiredSubMode = SUBMODE_NONE,
        .parentAction = ACTION_DRAW_TOWN,
        .canDrag = true,
        .canErase = true
    },
    {
        .action = ACTION_DRAW_LOT_WORK,
        .hints = { "L-drag a bakery lot along a road", "R-drag remove lots" },
        .name = "BAKERY",
        .barDisplayText = "Bakery",
        .barKey = 'b',
        .barUnderlinePos = 0,
        .requiredMode = MODE_DRAW,
        .requiredSubMode = SUBMODE_NONE,
        .parentAction = ACTION_DRAW_TOWN,
        .canDrag = true,
        .canErase = true
    },
    {
        .action = ACTION_DRAW_LOT_MILL,
        .hints = { "L-drag a mill lot along a road", "R-drag remove lots" },
        .name = "MILL",
        .barDisplayText = "Mill",
        .barKey = 'm',
        .barUnderlinePos = 0,
        .requiredMode = MODE_DRAW,
        .requiredSubMode = SUBMODE_NONE,
        .parentAction = ACTION_DRAW_TOWN,
        .canDrag = true,
        .canErase = true
    },
    {
        .action = ACTION_DRAW_LOT_FARM,
        .hints = { "L-drag a wheat farm along a road", "R-drag remove lots" },
        .name = "FARM",
        .barDisplayText = "Farm",
        .barKey = 'f',
        .barUnderlinePos = 0,
        .requiredMode = MODE_DRAW,
        .requiredSubMode = SUBMODE_NONE,
        .parentAction = ACTION_DRAW_TOWN,
        .canDrag = true,
        .canErase = true
    },
    {
        .action = ACTION_DRAW_LOT_GRANARY,
        .hints = { "L-drag a granary lot along a road", "R-drag remove lots" },
        .name = "GRANARY",
        .barDisplayText = "Granary",
        .barKey = 'g',
        .barUnderlinePos = 0,
        .requiredMode = MODE_DRAW,
        .requiredSubMode = SUBMODE_NONE,
        .parentAction = ACTION_DRAW_TOWN,
        .canDrag = true,
        .canErase = true
    },
    {
        .action = ACTION_DRAW_LOT_BARRACKS,
        .hints = { "L-drag a barracks lot along a road: many beds, no toilet", "R-drag remove lots" },
        .name = "BARRACKS",
        .barDisplayText = "Barracks",
        .barKey = 'k',
        .barUnderlinePos = 6,
        .requiredMode = MODE_DRAW,
        .requiredSubMode = SUBMODE_NONE,
        .parentAction = ACTION_DRAW_TOWN,
        .canDrag = true,
        .canErase = true
    },
    {
        .action = ACTION_DRAW_LOT_TOILETS,
        .hints = { "L-drag public toilets along a road (workplaces have none)", "R-drag remove lots" },
        .name = "TOILETS",
        .barDisplayText = "Toilets",
        .barKey = 'o',
        .barUnderlinePos = 1,
        .requiredMode = MODE_DRAW,
        .requiredSubMode = SUBMODE_NONE,
        .parentAction = ACTION_DRAW_TOWN,
        .canDrag = true,
        .canErase = true
    },
    {
        .action = ACTION_DRAW_LOT_PASTURE,
        .hints = { "L-drag a pasture along a road: grass, railings, a gate, a trough, a herd (7x7 or more)", "R-drag remove lots" },
        .name = "PASTURE",
        .barDisplayText = "Pasture",
        .barKey = 'p',
        .barUnderlinePos = 0,
        .requiredMode = MODE_DRAW,
        .requiredSubMode = SUBMODE_NONE,
        .parentAction = ACTION_DRAW_TOWN,
        .canDrag = true,
        .canErase = true
    },
    {
        .action = ACTION_DRAW_LOT_MARKET,
        .hints = { "L-drag a supermarket along a road: all bread goes there, people pick it up", "R-drag remove lots" },
        .name = "SUPERMARKET",
        .barDisplayText = "Supermarket",
        .barKey = 's',
        .barUnderlinePos = 0,
        .requiredMode = MODE_DRAW,
        .requiredSubMode = SUBMODE_NONE,
        .parentAction = ACTION_DRAW_TOWN,
        .canDrag = true,
        .canErase = true
    },
    {
        .action = ACTION_DRAW_LOT_DINER,
        .hints = { "L-drag a diner along a road: burgers from bread and cooked meat, people eat there", "R-drag remove lots" },
        .name = "DINER",
        .barDisplayText = "Diner",
        .barKey = 'd',
        .barUnderlinePos = 0,
        .requiredMode = MODE_DRAW,
        .requiredSubMode = SUBMODE_NONE,
        .parentAction = ACTION_DRAW_TOWN,
        .canDrag = true,
        .canErase = true
    },
    {
        .action = ACTION_DRAW_LOT_DAIRY,
        .hints = { "L-drag a dairy along a road: milks the pastures' cows, makes cheese, people pick it up", "R-drag remove lots" },
        .name = "DAIRY",
        .barDisplayText = "Dairy",
        .barKey = 'y',
        .barUnderlinePos = 4,
        .requiredMode = MODE_DRAW,
        .requiredSubMode = SUBMODE_NONE,
        .parentAction = ACTION_DRAW_TOWN,
        .canDrag = true,
        .canErase = true
    },
    {
        .action = ACTION_DRAW_LOT_TANNERY,
        .hints = { "L-drag a tannery along a road: tans the butcher's hides, makes shoes, people fetch a new pair", "R-drag remove lots" },
        .name = "TANNERY",
        .barDisplayText = "Tannery",
        .barKey = 'n',
        .barUnderlinePos = 2,
        .requiredMode = MODE_DRAW,
        .requiredSubMode = SUBMODE_NONE,
        .parentAction = ACTION_DRAW_TOWN,
        .canDrag = true,
        .canErase = true
    },
    {
        .action = ACTION_DRAW_LOT_BREWERY,
        .hints = { "L-drag a brewery along a road: beer and cola in reusable bottles (a crate to start), for the diner and supermarket", "R-drag remove lots" },
        .name = "BREWERY",
        .barDisplayText = "Brewery",
        .barKey = 'w',
        .barUnderlinePos = 3,
        .requiredMode = MODE_DRAW,
        .requiredSubMode = SUBMODE_NONE,
        .parentAction = ACTION_DRAW_TOWN,
        .canDrag = true,
        .canErase = true
    },
    {
        .action = ACTION_DRAW_LOT_BEET_FARM,
        .hints = { "L-drag a sugar beet farm along a road: beets for the brewery's cola (6x5 is one farmhand and plenty)", "R-drag remove lots" },
        .name = "BEET_FARM",
        .barDisplayText = "Beet Farm",
        .barKey = 'e',
        .barUnderlinePos = 1,
        .requiredMode = MODE_DRAW,
        .requiredSubMode = SUBMODE_NONE,
        .parentAction = ACTION_DRAW_TOWN,
        .canDrag = true,
        .canErase = true
    },
    {
        .action = ACTION_DRAW_LOT_BUTCHER,
        .hints = { "L-drag a butcher along a road: the town culls its pastures past their keep, for meat", "R-drag remove lots" },
        .name = "BUTCHER",
        .barDisplayText = "Butcher",
        .barKey = 'u',
        .barUnderlinePos = 1,
        .requiredMode = MODE_DRAW,
        .requiredSubMode = SUBMODE_NONE,
        .parentAction = ACTION_DRAW_TOWN,
        .canDrag = true,
        .canErase = true
    },
    {
        .action = ACTION_DRAW_LOT_PEAT_PIT,
        .hints = { "L-drag a peat pit along a road: a seam of peat at the back, dug for the glass kiln's fuel (6x5 is plenty)", "R-drag remove lots" },
        .name = "PEAT_PIT",
        .barDisplayText = "Peat Pit",
        .barKey = 't',
        .barUnderlinePos = 3,
        .requiredMode = MODE_DRAW,
        .requiredSubMode = SUBMODE_NONE,
        .parentAction = ACTION_DRAW_TOWN,
        .canDrag = true,
        .canErase = true
    },
    {
        .action = ACTION_DRAW_LOT_SAND_PIT,
        .hints = { "L-drag a sand pit along a road: a seam of sand at the back, dug for the glass kiln's glass (6x5 is plenty)", "R-drag remove lots" },
        .name = "SAND_PIT",
        .barDisplayText = "Sand Pit",
        .barKey = 'a',
        .barUnderlinePos = 1,
        .requiredMode = MODE_DRAW,
        .requiredSubMode = SUBMODE_NONE,
        .parentAction = ACTION_DRAW_TOWN,
        .canDrag = true,
        .canErase = true
    },
    {
        .action = ACTION_DRAW_LOT_GLASS_KILN,
        .hints = { "L-drag a glass kiln along a road: peat to charcoal, sand to glass, glass to bottles for the brewery (9x7)", "R-drag remove lots" },
        .name = "GLASS_KILN",
        .barDisplayText = "Glass Kiln",
        .barKey = 'l',
        .barUnderlinePos = 1,
        .requiredMode = MODE_DRAW,
        .requiredSubMode = SUBMODE_NONE,
        .parentAction = ACTION_DRAW_TOWN,
        .canDrag = true,
        .canErase = true
    },
    {
        .action = ACTION_DRAW_LOT_WOODLOT,
        .hints = { "L-drag a woodlot along a road: a grove of pines felled for logs while the town is short (7x7 is plenty)", "R-drag remove lots" },
        .name = "WOODLOT",
        .barDisplayText = "Woodlot",
        .barKey = 'c',
        .barUnderlinePos = -1,
        .requiredMode = MODE_DRAW,
        .requiredSubMode = SUBMODE_NONE,
        .parentAction = ACTION_DRAW_TOWN,
        .canDrag = true,
        .canErase = true
    },
    {
        .action = ACTION_DRAW_LOT_WOODSHOP,
        .hints = { "L-drag a woodshop along a road: logs to planks, kegs for the brewery, wooden cups for the diner (9x7)", "R-drag remove lots" },
        .name = "WOODSHOP",
        .barDisplayText = "Woodshop",
        .barKey = 'j',
        .barUnderlinePos = -1,
        .requiredMode = MODE_DRAW,
        .requiredSubMode = SUBMODE_NONE,
        .parentAction = ACTION_DRAW_TOWN,
        .canDrag = true,
        .canErase = true
    },
    {
        .action = ACTION_DRAW_LOT_FLAX_FARM,
        .hints = { "L-drag a flax farm along a road: flax fibre for the tailor's loom (6x5 is one farmhand)", "R-drag remove lots" },
        .name = "FLAX_FARM",
        .barDisplayText = "Flax Farm",
        .barKey = 'x',
        .barUnderlinePos = 3,
        .requiredMode = MODE_DRAW,
        .requiredSubMode = SUBMODE_NONE,
        .parentAction = ACTION_DRAW_TOWN,
        .canDrag = true,
        .canErase = true
    },
    {
        .action = ACTION_DRAW_LOT_TAILOR,
        .hints = { "L-drag a tailor along a road: a loom weaves linen, a bench sews tunics (and vests from spare leather); people fetch new clothes there (7x6)", "R-drag remove lots" },
        .name = "TAILOR",
        .barDisplayText = "Tailor",
        .barKey = 'v',
        .barUnderlinePos = -1,
        .requiredMode = MODE_DRAW,
        .requiredSubMode = SUBMODE_NONE,
        .parentAction = ACTION_DRAW_TOWN,
        .canDrag = true,
        .canErase = true
    },

};

const int ACTION_REGISTRY_COUNT = sizeof(ACTION_REGISTRY) / sizeof(ACTION_REGISTRY[0]);

const ActionDef* GetActionDef(InputAction action) {
    for (int i = 0; i < ACTION_REGISTRY_COUNT; i++) {
        if (ACTION_REGISTRY[i].action == action) {
            return &ACTION_REGISTRY[i];
        }
    }
    // Return ACTION_NONE entry if not found
    return &ACTION_REGISTRY[0];
}

int GetActionsForContext(InputMode mode, WorkSubMode subMode, InputAction parent,
                         const ActionDef** out, int maxOut) {
    int count = 0;
    for (int i = 0; i < ACTION_REGISTRY_COUNT && count < maxOut; i++) {
        const ActionDef* def = &ACTION_REGISTRY[i];
        // The Draw bar leaves out the tools that have a Work twin: they are picked in the Work
        // bar and done now or by order (buildNow, I flips it)
        if (mode == MODE_DRAW && parent == ACTION_NONE && def->twin != ACTION_NONE) continue;
        if (def->requiredMode == mode &&
            def->requiredSubMode == subMode &&
            def->parentAction == parent &&
            def->barKey != 0) {
            out[count++] = def;
        }
    }
    return count;
}

// ---- Place in the bottom bar (ToolPlace in action_registry.h) ----

const char* ToolTabName(ToolTab tab) {
    static const char* const names[TOOLTAB_COUNT] = {"", "Build", "Objects", "Orders", "People", "Dev"};
    return (tab >= 0 && tab < TOOLTAB_COUNT) ? names[tab] : "";
}

ToolPlace ActionPlace(InputAction action) {
    ToolPlace p = {TOOLTAB_NONE, NULL, ACTION_NONE, false};
    if (action == ACTION_NONE) return p;
    const ActionDef* def = GetActionDef(action);
    if (def->action != action) return p;
    // the now tool sits where its order twin does
    if (def->requiredMode == MODE_DRAW && def->twin != ACTION_NONE) return ActionPlace(def->twin);
    // a kind sits in its category's place
    if (def->parentAction != ACTION_NONE) {
        p = ActionPlace(def->parentAction);
        p.category = def->parentAction;
        return p;
    }
    if (def->tab != TOOLTAB_NONE) {
        p.tab = def->tab;
        p.group = def->group;
        p.devOnly = def->devOnly;
        return p;
    }
    switch (def->requiredMode) {
        case MODE_WORK:
            switch (def->requiredSubMode) {
                case SUBMODE_BUILD:   p.tab = TOOLTAB_BUILD;  p.group = "Structure";   break;
                case SUBMODE_DIG:     p.tab = TOOLTAB_ORDERS;  p.group = "Dig";     break;
                case SUBMODE_HARVEST: p.tab = TOOLTAB_ORDERS;  p.group = "Nature";  break;
                default: break;
            }
            break;
        case MODE_SANDBOX: p.tab = TOOLTAB_DEV; p.devOnly = true; break;
        default: break;
    }
    return p;
}

// ---- Keys in the bottom bar (action_registry.h) ----

char ToolTabKey(ToolTab tab) {
    switch (tab) {
        case TOOLTAB_BUILD:   return 'b';
        case TOOLTAB_OBJECTS: return 'o';
        case TOOLTAB_ORDERS:  return 'r';
        case TOOLTAB_PEOPLE:  return 'p';
        case TOOLTAB_DEV:     return 'd';
        default:              return 0;
    }
}

void ToolBarLabel(const char* text, char* out, int size) {
    int n = 0;
    for (int i = 0; text && text[i] && n < size - 1; i++) {
        if (text[i] == '(') break;
        char c = text[i];
        out[n++] = (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c;
    }
    while (n > 0 && out[n - 1] == ' ') n--;
    out[n] = 0;
}

bool ActionHasHow(InputAction action) {
    const ActionDef* d = GetActionDef(action);
    if (d->twin != ACTION_NONE) return true;
    if (d->requiredMode != MODE_WORK) return false;
    switch (action) {   // orders that need a person, or aren't orders: no "now"
        case ACTION_WORK_EXPLORE: case ACTION_WORK_HUNT: case ACTION_WORK_GATHER: case ACTION_WORK_BLAST:
            return false;
        default: return true;
    }
}

bool IsBarTool(const ActionDef* d) {
    if (d->action == ACTION_NONE || !d->barDisplayText) return false;
    if (d->requiredMode == MODE_DRAW && d->twin != ACTION_NONE) return false;
    for (int k = 0; k < ACTION_REGISTRY_COUNT; k++)
        if (ACTION_REGISTRY[k].parentAction == d->action) return false;   // a category
    return true;
}

static bool SameToolGroup(const char* a, const char* b) {
    return (a == NULL) == (b == NULL) && (!a || strcmp(a, b) == 0);
}

int ToolsInGroup(ToolTab tab, const char* group, InputAction* out, int maxOut) {
    int n = 0;
    for (int i = 0; i < ACTION_REGISTRY_COUNT && n < maxOut; i++) {
        const ActionDef* d = &ACTION_REGISTRY[i];
        if (!IsBarTool(d)) continue;
        ToolPlace p = ActionPlace(d->action);
        if (p.tab == tab && SameToolGroup(p.group, group)) out[n++] = d->action;
    }
    return n;
}

void AssignToolKeys(const char* const* labels, int n, char* keys) {
    bool taken[26] = {false};
    const char* reserved = "efi";
    for (int t = TOOLTAB_BUILD; t < TOOLTAB_COUNT; t++) taken[ToolTabKey((ToolTab)t) - 'a'] = true;
    for (int r = 0; reserved[r]; r++) taken[reserved[r] - 'a'] = true;
    for (int i = 0; i < n; i++) {
        keys[i] = 0;
        for (int c = 0; labels[i] && labels[i][c] && !keys[i]; c++) {
            char ch = labels[i][c];
            if (ch >= 'A' && ch <= 'Z') ch = (char)(ch - 'A' + 'a');
            if (ch >= 'a' && ch <= 'z' && !taken[ch - 'a']) keys[i] = ch;
        }
        if (keys[i]) taken[keys[i] - 'a'] = true;
    }
    // Who found no letter of its own label gets any free one (the bar shows it in a corner)
    for (int i = 0; i < n; i++) {
        for (int c = 0; c < 26 && !keys[i]; c++)
            if (!taken[c]) { keys[i] = (char)('a' + c); taken[c] = true; }
    }
}

char ToolKey(InputAction action) {
    const ActionDef* d = GetActionDef(action);
    if (d->requiredMode == MODE_DRAW && d->twin != ACTION_NONE) d = GetActionDef(d->twin);
    ToolPlace p = ActionPlace(d->action);
    InputAction tools[64];
    int n = ToolsInGroup(p.tab, p.group, tools, 64);
    char labelBuf[64][40];
    const char* labels[64];
    char keys[64];
    for (int i = 0; i < n; i++) {
        ToolBarLabel(GetActionDef(tools[i])->barDisplayText, labelBuf[i], sizeof(labelBuf[i]));
        labels[i] = labelBuf[i];
    }
    AssignToolKeys(labels, n, keys);
    for (int i = 0; i < n; i++) if (tools[i] == d->action) return keys[i];
    return 0;
}

int ToolTabGroups(ToolTab tab, const char** out, int maxOut) {
    static const char* const order[] = {"Structure", "Zones", "Furniture", "Workshops", "Dig", "Nature", NULL,
                                        "Transport", "Town", "Soil"};
    const int orderCount = (int)(sizeof(order) / sizeof(order[0]));
    const char* found[16];
    int foundCount = 0;
    for (int i = 0; i < ACTION_REGISTRY_COUNT; i++) {
        const ActionDef* d = &ACTION_REGISTRY[i];
        if (!IsBarTool(d)) continue;
        ToolPlace p = ActionPlace(d->action);
        if (p.tab != tab) continue;
        bool seen = false;
        for (int g = 0; g < foundCount; g++) if (SameToolGroup(found[g], p.group)) seen = true;
        if (!seen && foundCount < 16) found[foundCount++] = p.group;
    }
    int n = 0;
    for (int k = 0; k <= orderCount; k++) {   // the fixed order, then any other group
        for (int g = 0; g < foundCount && n < maxOut; g++) {
            bool inOrder = false;
            for (int o = 0; o < orderCount; o++) if (SameToolGroup(found[g], order[o])) inOrder = true;
            if (k < orderCount ? !SameToolGroup(found[g], order[k]) : inOrder) continue;
            out[n++] = found[g];
        }
    }
    return n;
}
