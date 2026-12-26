#include "construction.h"
#include "../entities/item_defs.h"

// Static recipe table
const ConstructionRecipe constructionRecipes[CONSTRUCTION_RECIPE_COUNT] = {
    [CONSTRUCTION_DRY_STONE_WALL] = {
        .name = "Dry Stone Wall",
        .buildCategory = BUILD_WALL,
        .stageCount = 1,
        .stages = {{
            .inputs = {{
                .alternatives = {
                    { .itemType = ITEM_ROCK },
                    { .itemType = ITEM_BLOCKS },
                },
                .altCount = 2,
                .count = 3,
                .anyBuildingMat = false,
            }},
            .inputCount = 1,
            .buildTime = 1.5f,
        }},
        .resultMaterial = MAT_NONE,    // inherited from delivered rocks/blocks
        .materialFromStage = 0,
        .materialFromSlot = 0,
    },
    [CONSTRUCTION_WATTLE_DAUB_WALL] = {
        .name = "Wattle & Daub Wall",
        .buildCategory = BUILD_WALL,
        .stageCount = 2,
        .stages = {
            {   // Stage 0: Frame
                .inputs = {
                    {   // Slot 0: sticks
                        .alternatives = {{ .itemType = ITEM_STICKS }},
                        .altCount = 1,
                        .count = 2,
                        .anyBuildingMat = false,
                    },
                    {   // Slot 1: cordage
                        .alternatives = {{ .itemType = ITEM_CORDAGE }},
                        .altCount = 1,
                        .count = 1,
                        .anyBuildingMat = false,
                    },
                },
                .inputCount = 2,
                .buildTime = 0.5f,
            },
            {   // Stage 1: Fill
                .inputs = {{
                    .alternatives = {
                        { .itemType = ITEM_DIRT },
                        { .itemType = ITEM_CLAY },
                    },
                    .altCount = 2,
                    .count = 2,
                    .anyBuildingMat = false,
                }},
                .inputCount = 1,
                .buildTime = 1.0f,
            },
        },
        .resultMaterial = MAT_NONE,    // inherited from fill material (dirt or clay)
        .materialFromStage = 1,        // material comes from fill stage
        .materialFromSlot = 0,
    },
    [CONSTRUCTION_PLANK_WALL] = {
        .name = "Plank Wall",
        .buildCategory = BUILD_WALL,
        .stageCount = 2,
        .stages = {
            {   // Stage 0: Frame
                .inputs = {
                    {   // Slot 0: sticks
                        .alternatives = {{ .itemType = ITEM_STICKS }},
                        .altCount = 1,
                        .count = 2,
                        .anyBuildingMat = false,
                    },
                    {   // Slot 1: cordage
                        .alternatives = {{ .itemType = ITEM_CORDAGE }},
                        .altCount = 1,
                        .count = 1,
                        .anyBuildingMat = false,
                    },
                },
                .inputCount = 2,
                .buildTime = 0.5f,
            },
            {   // Stage 1: Clad
                .inputs = {{
                    .alternatives = {{ .itemType = ITEM_PLANKS }},
                    .altCount = 1,
                    .count = 2,
                    .anyBuildingMat = false,
                }},
                .inputCount = 1,
                .buildTime = 1.0f,
            },
        },
        .resultMaterial = MAT_NONE,    // inherited from planks
        .materialFromStage = 1,        // material comes from clad stage
        .materialFromSlot = 0,
    },
    [CONSTRUCTION_RAMP] = {
        .name = "Ramp",
        .buildCategory = BUILD_RAMP,
        .stageCount = 1,
        .stages = {{
            .inputs = {{
                .alternatives = {0},   // ignored when anyBuildingMat is true
                .altCount = 0,
                .count = 1,
                .anyBuildingMat = true,
            }},
            .inputCount = 1,
            .buildTime = 1.0f,
        }},
        .resultMaterial = MAT_NONE,    // inherited from delivered item
        .materialFromStage = 0,
        .materialFromSlot = 0,
    },
    [CONSTRUCTION_LOG_WALL] = {
        .name = "Log Wall",
        .buildCategory = BUILD_WALL,
        .stageCount = 1,
        .stages = {{
            .inputs = {{
                .alternatives = {{ .itemType = ITEM_LOG }},
                .altCount = 1,
                .count = 2,
                .anyBuildingMat = false,
            }},
            .inputCount = 1,
            .buildTime = 1.5f,
        }},
        .resultMaterial = MAT_NONE,    // inherited from log material (oak, pine, etc.)
        .materialFromStage = 0,
        .materialFromSlot = 0,
    },
    [CONSTRUCTION_BRICK_WALL] = {
        .name = "Brick Wall",
        .buildCategory = BUILD_WALL,
        .stageCount = 1,
        .stages = {{
            .inputs = {{
                .alternatives = {{ .itemType = ITEM_BRICKS }},
                .altCount = 1,
                .count = 3,
                .anyBuildingMat = false,
            }},
            .inputCount = 1,
            .buildTime = 2.0f,
        }},
        .resultMaterial = MAT_BRICK,   // fixed material
        .materialFromStage = -1,
        .materialFromSlot = -1,
    },
    [CONSTRUCTION_PLANK_FLOOR] = {
        .name = "Plank Floor",
        .buildCategory = BUILD_FLOOR,
        .stageCount = 1,
        .stages = {{
            .inputs = {{
                .alternatives = {{ .itemType = ITEM_PLANKS }},
                .altCount = 1,
                .count = 2,
                .anyBuildingMat = false,
            }},
            .inputCount = 1,
            .buildTime = 1.0f,
        }},
        .resultMaterial = MAT_NONE,    // inherited from plank material
        .materialFromStage = 0,
        .materialFromSlot = 0,
    },
    [CONSTRUCTION_BRICK_FLOOR] = {
        .name = "Brick Floor",
        .buildCategory = BUILD_FLOOR,
        .stageCount = 1,
        .stages = {{
            .inputs = {{
                .alternatives = {{ .itemType = ITEM_BRICKS }},
                .altCount = 1,
                .count = 2,
                .anyBuildingMat = false,
            }},
            .inputCount = 1,
            .buildTime = 1.5f,
        }},
        .resultMaterial = MAT_BRICK,   // fixed material
        .materialFromStage = -1,
        .materialFromSlot = -1,
    },
    [CONSTRUCTION_THATCH_FLOOR] = {
        .name = "Thatch Floor",
        .buildCategory = BUILD_FLOOR,
        .stageCount = 2,
        .stages = {
            {   // Stage 0: Base layer
                .inputs = {{
                    .alternatives = {
                        { .itemType = ITEM_DIRT },
                        { .itemType = ITEM_GRAVEL },
                        { .itemType = ITEM_SAND },
                    },
                    .altCount = 3,
                    .count = 1,
                    .anyBuildingMat = false,
                }},
                .inputCount = 1,
                .buildTime = 0.25f,
            },
            {   // Stage 1: Thatch layer
                .inputs = {{
                    .alternatives = {{ .itemType = ITEM_DRIED_GRASS }},
                    .altCount = 1,
                    .count = 1,
                    .anyBuildingMat = false,
                }},
                .inputCount = 1,
                .buildTime = 0.75f,
            },
        },
        .resultMaterial = MAT_DIRT,    // fixed material
        .materialFromStage = -1,
        .materialFromSlot = -1,
    },
    [CONSTRUCTION_LADDER] = {
        .name = "Ladder",
        .buildCategory = BUILD_LADDER,
        .stageCount = 1,
        .stages = {{
            .inputs = {{
                .alternatives = {
                    { .itemType = ITEM_LOG },
                    { .itemType = ITEM_PLANKS },
                },
                .altCount = 2,
                .count = 1,
                .anyBuildingMat = false,
            }},
            .inputCount = 1,
            .buildTime = 0.5f,
        }},
        .resultMaterial = MAT_NONE,    // inherited from log/plank material
        .materialFromStage = 0,
        .materialFromSlot = 0,
    },
    [CONSTRUCTION_LEAF_PILE] = {
        .name = "Leaf Pile",
        .buildCategory = BUILD_FURNITURE,
        .stageCount = 1,
        .stages = {{
            .inputs = {{
                .alternatives = {{ .itemType = ITEM_LEAVES }},
                .altCount = 1,
                .count = 4,
                .anyBuildingMat = false,
            }},
            .inputCount = 1,
            .buildTime = 0.25f,
        }},
        .resultMaterial = MAT_NONE,    // inherited from leaves material
        .materialFromStage = 0,
        .materialFromSlot = 0,
    },
    [CONSTRUCTION_GRASS_PILE] = {
        .name = "Grass Pile",
        .buildCategory = BUILD_FURNITURE,
        .stageCount = 1,
        .stages = {{
            .inputs = {{
                .alternatives = {{ .itemType = ITEM_GRASS }},
                .altCount = 1,
                .count = 10,
                .anyBuildingMat = false,
            }},
            .inputCount = 1,
            .buildTime = 0.25f,
        }},
        .resultMaterial = MAT_NONE,
        .materialFromStage = 0,
        .materialFromSlot = 0,
    },
    [CONSTRUCTION_PLANK_BED] = {
        .name = "Plank Bed",
        .buildCategory = BUILD_FURNITURE,
        .stageCount = 1,
        .stages = {{
            .inputs = {{
                .alternatives = {{ .itemType = ITEM_PLANK_BED }},
                .altCount = 1,
                .count = 1,
                .anyBuildingMat = false,
            }},
            .inputCount = 1,
            .buildTime = 1.5f,
        }},
        .resultMaterial = MAT_NONE,    // inherited from bed item material
        .materialFromStage = 0,
        .materialFromSlot = 0,
    },
    [CONSTRUCTION_CHAIR] = {
        .name = "Chair",
        .buildCategory = BUILD_FURNITURE,
        .stageCount = 1,
        .stages = {{
            .inputs = {{
                .alternatives = {{ .itemType = ITEM_CHAIR }},
                .altCount = 1,
                .count = 1,
                .anyBuildingMat = false,
            }},
            .inputCount = 1,
            .buildTime = 0.75f,
        }},
        .resultMaterial = MAT_NONE,    // inherited from chair item material
        .materialFromStage = 0,
        .materialFromSlot = 0,
    },
    // =========================================================================
    // Workshop construction recipes
    // =========================================================================
    [CONSTRUCTION_WORKSHOP_CAMPFIRE] = {
        .name = "Fire Pit",
        .buildCategory = BUILD_WORKSHOP,
        .stageCount = 1,
        .stages = {{
            .inputs = {
                {
                    .alternatives = {{ .itemType = ITEM_STICKS }},
                    .altCount = 1,
                    .count = 5,
                    .anyBuildingMat = false,
                },
                {
                    .alternatives = {{ .itemType = ITEM_ROCK }},
                    .altCount = 1,
                    .count = 3,
                    .anyBuildingMat = false,
                },
            },
            .inputCount = 2,
            .buildTime = 0.5f,
        }},
        .resultMaterial = MAT_NONE,
        .materialFromStage = -1,
        .materialFromSlot = -1,
    },
    [CONSTRUCTION_WORKSHOP_DRYING_RACK] = {
        .name = "Drying Rack",
        .buildCategory = BUILD_WORKSHOP,
        .stageCount = 1,
        .stages = {{
            .inputs = {{
                .alternatives = {{ .itemType = ITEM_STICKS }},
                .altCount = 1,
                .count = 4,
                .anyBuildingMat = false,
            }},
            .inputCount = 1,
            .buildTime = 0.75f,
        }},
        .resultMaterial = MAT_NONE,
        .materialFromStage = -1,
        .materialFromSlot = -1,
    },
    [CONSTRUCTION_WORKSHOP_ROPE_MAKER] = {
        .name = "Rope Maker",
        .buildCategory = BUILD_WORKSHOP,
        .stageCount = 1,
        .stages = {{
            .inputs = {{
                .alternatives = {{ .itemType = ITEM_STICKS }},
                .altCount = 1,
                .count = 4,
                .anyBuildingMat = false,
            }},
            .inputCount = 1,
            .buildTime = 1.0f,
        }},
        .resultMaterial = MAT_NONE,
        .materialFromStage = -1,
        .materialFromSlot = -1,
    },
    [CONSTRUCTION_WORKSHOP_CHARCOAL_PIT] = {
        .name = "Charcoal Pit",
        .buildCategory = BUILD_WORKSHOP,
        .stageCount = 1,
        .stages = {{
            .inputs = {{
                .alternatives = {{ .itemType = ITEM_LOG }},
                .altCount = 1,
                .count = 2,
                .anyBuildingMat = false,
            }},
            .inputCount = 1,
            .buildTime = 4.0f,
        }},
        .resultMaterial = MAT_NONE,
        .materialFromStage = -1,
        .materialFromSlot = -1,
    },
    [CONSTRUCTION_WORKSHOP_HEARTH] = {
        .name = "Hearth",
        .buildCategory = BUILD_WORKSHOP,
        .stageCount = 1,
        .stages = {{
            .inputs = {{
                .alternatives = {{ .itemType = ITEM_ROCK }},
                .altCount = 1,
                .count = 5,
                .anyBuildingMat = false,
            }},
            .inputCount = 1,
            .buildTime = 3.0f,
        }},
        .resultMaterial = MAT_NONE,
        .materialFromStage = -1,
        .materialFromSlot = -1,
    },
    [CONSTRUCTION_WORKSHOP_STONECUTTER] = {
        .name = "Stonecutter",
        .buildCategory = BUILD_WORKSHOP,
        .stageCount = 1,
        .stages = {{
            .inputs = {
                {
                    .alternatives = {{ .itemType = ITEM_ROCK }},
                    .altCount = 1,
                    .count = 5,
                    .anyBuildingMat = false,
                },
                {
                    .alternatives = {{ .itemType = ITEM_LOG }},
                    .altCount = 1,
                    .count = 2,
                    .anyBuildingMat = false,
                },
            },
            .inputCount = 2,
            .buildTime = 3.0f,
        }},
        .resultMaterial = MAT_NONE,
        .materialFromStage = -1,
        .materialFromSlot = -1,
    },
    [CONSTRUCTION_WORKSHOP_SAWMILL] = {
        .name = "Sawmill",
        .buildCategory = BUILD_WORKSHOP,
        .stageCount = 1,
        .stages = {{
            .inputs = {
                {
                    .alternatives = {{ .itemType = ITEM_LOG }},
                    .altCount = 1,
                    .count = 3,
                    .anyBuildingMat = false,
                },
                {
                    .alternatives = {{ .itemType = ITEM_CORDAGE }},
                    .altCount = 1,
                    .count = 2,
                    .anyBuildingMat = false,
                },
            },
            .inputCount = 2,
            .buildTime = 4.0f,
        }},
        .resultMaterial = MAT_NONE,
        .materialFromStage = -1,
        .materialFromSlot = -1,
    },
    [CONSTRUCTION_WORKSHOP_KILN] = {
        .name = "Kiln",
        .buildCategory = BUILD_WORKSHOP,
        .stageCount = 1,
        .stages = {{
            .inputs = {
                {
                    .alternatives = {{ .itemType = ITEM_ROCK }},
                    .altCount = 1,
                    .count = 8,
                    .anyBuildingMat = false,
                },
                {
                    .alternatives = {{ .itemType = ITEM_CLAY }},
                    .altCount = 1,
                    .count = 2,
                    .anyBuildingMat = false,
                },
            },
            .inputCount = 2,
            .buildTime = 6.0f,
        }},
        .resultMaterial = MAT_NONE,
        .materialFromStage = -1,
        .materialFromSlot = -1,
    },
    [CONSTRUCTION_WORKSHOP_CARPENTER] = {
        .name = "Carpenter",
        .buildCategory = BUILD_WORKSHOP,
        .stageCount = 1,
        .stages = {{
            .inputs = {
                {
                    .alternatives = {{ .itemType = ITEM_PLANKS }},
                    .altCount = 1,
                    .count = 4,
                    .anyBuildingMat = false,
                },
                {
                    .alternatives = {{ .itemType = ITEM_CORDAGE }},
                    .altCount = 1,
                    .count = 2,
                    .anyBuildingMat = false,
                },
            },
            .inputCount = 2,
            .buildTime = 3.0f,
        }},
        .resultMaterial = MAT_NONE,
        .materialFromStage = -1,
        .materialFromSlot = -1,
    },
    [CONSTRUCTION_WORKSHOP_GROUND_FIRE] = {
        .name = "Ground Fire",
        .buildCategory = BUILD_WORKSHOP,
        .stageCount = 1,
        .stages = {{
            .inputs = {{
                .alternatives = {{ .itemType = ITEM_STICKS }},
                .altCount = 1,
                .count = 3,
                .anyBuildingMat = false,
            }},
            .inputCount = 1,
            .buildTime = 0.25f,
        }},
        .resultMaterial = MAT_NONE,
        .materialFromStage = -1,
        .materialFromSlot = -1,
    },
    [CONSTRUCTION_WORKSHOP_BUTCHER] = {
        .name = "Butcher",
        .buildCategory = BUILD_WORKSHOP,
        .stageCount = 1,
        .stages = {{
            .inputs = {
                {
                    .alternatives = {{ .itemType = ITEM_STICKS }},
                    .altCount = 1,
                    .count = 2,
                    .anyBuildingMat = false,
                },
                {
                    .alternatives = {{ .itemType = ITEM_ROCK }},
                    .altCount = 1,
                    .count = 1,
                    .anyBuildingMat = false,
                },
            },
            .inputCount = 2,
            .buildTime = 0.75f,
        }},
        .resultMaterial = MAT_NONE,
        .materialFromStage = -1,
        .materialFromSlot = -1,
    },
    [CONSTRUCTION_WORKSHOP_COMPOST_PILE] = {
        .name = "Compost Pile",
        .buildCategory = BUILD_WORKSHOP,
        .stageCount = 1,
        .stages = {{
            .inputs = {
                {
                    .alternatives = {{ .itemType = ITEM_STICKS }},
                    .altCount = 1,
                    .count = 4,
                    .anyBuildingMat = false,
                },
            },
            .inputCount = 1,
            .buildTime = 0.5f,
        }},
        .resultMaterial = MAT_NONE,
        .materialFromStage = -1,
        .materialFromSlot = -1,
    },
    [CONSTRUCTION_WORKSHOP_QUERN] = {
        .name = "Quern",
        .buildCategory = BUILD_WORKSHOP,
        .stageCount = 1,
        .stages = {{
            .inputs = {
                {
                    .alternatives = {{ .itemType = ITEM_ROCK }},
                    .altCount = 1,
                    .count = 2,
                    .anyBuildingMat = false,
                },
            },
            .inputCount = 1,
            .buildTime = 0.5f,
        }},
        .resultMaterial = MAT_NONE,
        .materialFromStage = -1,
        .materialFromSlot = -1,
    },
    [CONSTRUCTION_WORKSHOP_LOOM] = {
        .name = "Loom",
        .buildCategory = BUILD_WORKSHOP,
        .stageCount = 1,
        .stages = {{
            .inputs = {
                {
                    .alternatives = {{ .itemType = ITEM_STICKS }},
                    .altCount = 1,
                    .count = 4,
                    .anyBuildingMat = false,
                },
                {
                    .alternatives = {{ .itemType = ITEM_CORDAGE }},
                    .altCount = 1,
                    .count = 2,
                    .anyBuildingMat = false,
                },
            },
            .inputCount = 2,
            .buildTime = 1.0f,
        }},
        .resultMaterial = MAT_NONE,
        .materialFromStage = -1,
        .materialFromSlot = -1,
    },
    [CONSTRUCTION_WORKSHOP_TANNING_RACK] = {
        .name = "Tanning Rack",
        .buildCategory = BUILD_WORKSHOP,
        .stageCount = 1,
        .stages = {{
            .inputs = {
                {
                    .alternatives = {{ .itemType = ITEM_STICKS }},
                    .altCount = 1,
                    .count = 4,
                    .anyBuildingMat = false,
                },
            },
            .inputCount = 1,
            .buildTime = 0.5f,
        }},
        .resultMaterial = MAT_NONE,
        .materialFromStage = -1,
        .materialFromSlot = -1,
    },
    [CONSTRUCTION_WORKSHOP_TAILOR] = {
        .name = "Tailor",
        .buildCategory = BUILD_WORKSHOP,
        .stageCount = 1,
        .stages = {{
            .inputs = {
                {
                    .alternatives = {{ .itemType = ITEM_STICKS }},
                    .altCount = 1,
                    .count = 4,
                    .anyBuildingMat = false,
                },
                {
                    .alternatives = {{ .itemType = ITEM_PLANKS }},
                    .altCount = 1,
                    .count = 2,
                    .anyBuildingMat = false,
                },
            },
            .inputCount = 2,
            .buildTime = 1.0f,
        }},
        .resultMaterial = MAT_NONE,
        .materialFromStage = -1,
        .materialFromSlot = -1,
    },
    // === PRIMITIVE RECIPES ===
    [CONSTRUCTION_LEAF_WALL] = {
        .name = "Leaf Wall",
        .buildCategory = BUILD_WALL,
        .stageCount = 1,
        .stages = {{
            .inputs = {
                {
                    .alternatives = {{ .itemType = ITEM_STICKS }},
                    .altCount = 1,
                    .count = 4,
                    .anyBuildingMat = false,
                },
                {
                    .alternatives = {{ .itemType = ITEM_LEAVES }},
                    .altCount = 1,
                    .count = 4,
                    .anyBuildingMat = false,
                },
            },
            .inputCount = 2,
            .buildTime = 0.5f,
        }},
        .resultMaterial = MAT_NONE,
        .materialFromStage = 0,
        .materialFromSlot = 0,
    },
    [CONSTRUCTION_STICK_WALL] = {
        .name = "Stick Wall",
        .buildCategory = BUILD_WALL,
        .stageCount = 1,
        .stages = {{
            .inputs = {
                {
                    .alternatives = {{ .itemType = ITEM_STICKS }},
                    .altCount = 1,
                    .count = 4,
                    .anyBuildingMat = false,
                },
                {
                    .alternatives = {{ .itemType = ITEM_CORDAGE }},
                    .altCount = 1,
                    .count = 2,
                    .anyBuildingMat = false,
                },
            },
            .inputCount = 2,
            .buildTime = 0.75f,
        }},
        .resultMaterial = MAT_NONE,
        .materialFromStage = 0,
        .materialFromSlot = 0,
    },
    [CONSTRUCTION_LEAF_ROOF] = {
        .name = "Leaf Roof",
        .buildCategory = BUILD_FLOOR,
        .stageCount = 1,
        .stages = {{
            .inputs = {
                {
                    .alternatives = {{ .itemType = ITEM_POLES }},
                    .altCount = 1,
                    .count = 2,
                    .anyBuildingMat = false,
                },
                {
                    .alternatives = {{ .itemType = ITEM_LEAVES }},
                    .altCount = 1,
                    .count = 3,
                    .anyBuildingMat = false,
                },
            },
            .inputCount = 2,
            .buildTime = 0.75f,
        }},
        .resultMaterial = MAT_NONE,
        .materialFromStage = 0,
        .materialFromSlot = 0,
    },
    [CONSTRUCTION_BARK_ROOF] = {
        .name = "Bark Roof",
        .buildCategory = BUILD_FLOOR,
        .stageCount = 1,
        .stages = {{
            .inputs = {
                {
                    .alternatives = {{ .itemType = ITEM_POLES }},
                    .altCount = 1,
                    .count = 2,
                    .anyBuildingMat = false,
                },
                {
                    .alternatives = {{ .itemType = ITEM_BARK }},
                    .altCount = 1,
                    .count = 2,
                    .anyBuildingMat = false,
                },
            },
            .inputCount = 2,
            .buildTime = 1.0f,
        }},
        .resultMaterial = MAT_NONE,
        .materialFromStage = 0,
        .materialFromSlot = 0,
    },
    [CONSTRUCTION_POLE_WALL] = {
        .name = "Pole Wall",
        .buildCategory = BUILD_WALL,
        .stageCount = 1,
        .stages = {{
            .inputs = {
                {
                    .alternatives = {{ .itemType = ITEM_POLES }},
                    .altCount = 1,
                    .count = 4,
                    .anyBuildingMat = false,
                },
                {
                    .alternatives = {{ .itemType = ITEM_CORDAGE }},
                    .altCount = 1,
                    .count = 1,
                    .anyBuildingMat = false,
                },
            },
            .inputCount = 2,
            .buildTime = 0.75f,
        }},
        .resultMaterial = MAT_NONE,
        .materialFromStage = 0,
        .materialFromSlot = 0,
    },
    // === DOOR RECIPES ===
    [CONSTRUCTION_LEAF_DOOR] = {
        .name = "Leaf Door",
        .buildCategory = BUILD_DOOR,
        .stageCount = 1,
        .stages = {{
            .inputs = {
                {
                    .alternatives = {{ .itemType = ITEM_POLES }},
                    .altCount = 1,
                    .count = 2,
                    .anyBuildingMat = false,
                },
                {
                    .alternatives = {{ .itemType = ITEM_LEAVES }},
                    .altCount = 1,
                    .count = 2,
                    .anyBuildingMat = false,
                },
            },
            .inputCount = 2,
            .buildTime = 0.5f,
        }},
        .resultMaterial = MAT_NONE,
        .materialFromStage = 0,
        .materialFromSlot = 0,
    },
    [CONSTRUCTION_POLE_DOOR] = {
        .name = "Pole Door",
        .buildCategory = BUILD_DOOR,
        .stageCount = 1,
        .stages = {{
            .inputs = {
                {
                    .alternatives = {{ .itemType = ITEM_POLES }},
                    .altCount = 1,
                    .count = 3,
                    .anyBuildingMat = false,
                },
                {
                    .alternatives = {{ .itemType = ITEM_CORDAGE }},
                    .altCount = 1,
                    .count = 1,
                    .anyBuildingMat = false,
                },
            },
            .inputCount = 2,
            .buildTime = 0.75f,
        }},
        .resultMaterial = MAT_NONE,
        .materialFromStage = 0,
        .materialFromSlot = 0,
    },
    [CONSTRUCTION_PLANK_DOOR] = {
        .name = "Plank Door",
        .buildCategory = BUILD_DOOR,
        .stageCount = 1,
        .stages = {{
            .inputs = {{
                .alternatives = {{ .itemType = ITEM_PLANKS }},
                .altCount = 1,
                .count = 3,
                .anyBuildingMat = false,
            }},
            .inputCount = 1,
            .buildTime = 1.5f,
        }},
        .resultMaterial = MAT_NONE,
        .materialFromStage = 0,
        .materialFromSlot = 0,
    },
    // Mud/cob construction recipes
    [CONSTRUCTION_MUD_WALL] = {
        .name = "Mud Wall",
        .buildCategory = BUILD_WALL,
        .stageCount = 1,
        .stages = {{
            .inputs = {{
                .alternatives = {{ .itemType = ITEM_MUD }},
                .altCount = 1,
                .count = 4,
                .anyBuildingMat = false,
            }},
            .inputCount = 1,
            .buildTime = 1.5f,
        }},
        .resultMaterial = MAT_MUD,
        .materialFromStage = -1,
        .materialFromSlot = -1,
    },
    [CONSTRUCTION_COB_WALL] = {
        .name = "Cob Wall",
        .buildCategory = BUILD_WALL,
        .stageCount = 1,
        .stages = {{
            .inputs = {{
                .alternatives = {{ .itemType = ITEM_COB }},
                .altCount = 1,
                .count = 3,
                .anyBuildingMat = false,
            }},
            .inputCount = 1,
            .buildTime = 2.0f,
        }},
        .resultMaterial = MAT_COB,
        .materialFromStage = -1,
        .materialFromSlot = -1,
    },
    [CONSTRUCTION_MUD_FLOOR] = {
        .name = "Mud Floor",
        .buildCategory = BUILD_FLOOR,
        .stageCount = 1,
        .stages = {{
            .inputs = {{
                .alternatives = {{ .itemType = ITEM_MUD }},
                .altCount = 1,
                .count = 2,
                .anyBuildingMat = false,
            }},
            .inputCount = 1,
            .buildTime = 1.0f,
        }},
        .resultMaterial = MAT_MUD,
        .materialFromStage = -1,
        .materialFromSlot = -1,
    },
    [CONSTRUCTION_WORKSHOP_MUD_MIXER] = {
        .name = "Mud Mixer",
        .buildCategory = BUILD_WORKSHOP,
        .stageCount = 1,
        .stages = {{
            .inputs = {{
                .alternatives = {{ .itemType = ITEM_STICKS }},
                .altCount = 1,
                .count = 4,
                .anyBuildingMat = false,
            }},
            .inputCount = 1,
            .buildTime = 0.75f,
        }},
        .resultMaterial = MAT_NONE,
        .materialFromStage = -1,
        .materialFromSlot = -1,
    },
    [CONSTRUCTION_REED_ROOF] = {
        .name = "Reed Roof",
        .buildCategory = BUILD_FLOOR,
        .stageCount = 2,
        .stages = {
            {   // Stage 0: Pole frame
                .inputs = {{
                    .alternatives = {{ .itemType = ITEM_POLES }},
                    .altCount = 1,
                    .count = 2,
                    .anyBuildingMat = false,
                }},
                .inputCount = 1,
                .buildTime = 0.5f,
            },
            {   // Stage 1: Reed thatching
                .inputs = {{
                    .alternatives = {{ .itemType = ITEM_REEDS }},
                    .altCount = 1,
                    .count = 4,
                    .anyBuildingMat = false,
                }},
                .inputCount = 1,
                .buildTime = 0.75f,
            },
        },
        .resultMaterial = MAT_DIRT,
        .materialFromStage = -1,
        .materialFromSlot = -1,
    },
    // Glass & mortar construction recipes
    [CONSTRUCTION_GLASS_WINDOW] = {
        .name = "Glass Window",
        .buildCategory = BUILD_WALL,
        .stageCount = 1,
        .stages = {{
            .inputs = {
                {
                    .alternatives = {{ .itemType = ITEM_GLASS }},
                    .altCount = 1,
                    .count = 2,
                    .anyBuildingMat = false,
                },
                {
                    .alternatives = {{ .itemType = ITEM_STICKS }},
                    .altCount = 1,
                    .count = 2,
                    .anyBuildingMat = false,
                },
            },
            .inputCount = 2,
            .buildTime = 1.5f,
        }},
        .resultMaterial = MAT_NONE,
        .materialFromStage = -1,
        .materialFromSlot = -1,
    },
    [CONSTRUCTION_MORTAR_WALL] = {
        .name = "Mortar Wall",
        .buildCategory = BUILD_WALL,
        .stageCount = 1,
        .stages = {{
            .inputs = {
                {
                    .alternatives = {{ .itemType = ITEM_MORTAR }},
                    .altCount = 1,
                    .count = 3,
                    .anyBuildingMat = false,
                },
                {
                    .alternatives = {{ .itemType = ITEM_ROCK }},
                    .altCount = 1,
                    .count = 2,
                    .anyBuildingMat = false,
                },
            },
            .inputCount = 2,
            .buildTime = 2.0f,
        }},
        .resultMaterial = MAT_NONE,
        .materialFromStage = 0,
        .materialFromSlot = 1,  // Rock material determines wall appearance
    },
    // Kitchen stations (dollhouse): built in Work mode like any workshop
    [CONSTRUCTION_WORKSHOP_STOVE] = {
        .name = "Stove",
        .buildCategory = BUILD_WORKSHOP,
        .stageCount = 1,
        .stages = {{
            .inputs = {
                {
                    .alternatives = {{ .itemType = ITEM_BRICKS }},
                    .altCount = 1,
                    .count = 4,
                    .anyBuildingMat = false,
                },
                {
                    .alternatives = {{ .itemType = ITEM_CLAY }},
                    .altCount = 1,
                    .count = 2,
                    .anyBuildingMat = false,
                },
            },
            .inputCount = 2,
            .buildTime = 4.0f,
        }},
        .resultMaterial = MAT_NONE,
        .materialFromStage = -1,
        .materialFromSlot = -1,
    },
    [CONSTRUCTION_WORKSHOP_SMOKEHOUSE] = {
        .name = "Smokehouse",
        .buildCategory = BUILD_WORKSHOP,
        .stageCount = 1,
        .stages = {{
            .inputs = {
                { .alternatives = {{ .itemType = ITEM_BRICKS }}, .altCount = 1, .count = 4, .anyBuildingMat = false },
                { .alternatives = {{ .itemType = ITEM_PLANKS }}, .altCount = 1, .count = 2, .anyBuildingMat = false },
            },
            .inputCount = 2,
            .buildTime = 4.0f,
        }},
        .resultMaterial = MAT_NONE,
        .materialFromStage = -1,
        .materialFromSlot = -1,
    },
    [CONSTRUCTION_WORKSHOP_BREWING_VAT] = {
        .name = "Brewing Vat",
        .buildCategory = BUILD_WORKSHOP,
        .stageCount = 1,
        .stages = {{
            .inputs = {
                { .alternatives = {{ .itemType = ITEM_PLANKS }}, .altCount = 1, .count = 4, .anyBuildingMat = false },
                { .alternatives = {{ .itemType = ITEM_CORDAGE }}, .altCount = 1, .count = 1, .anyBuildingMat = false },
            },
            .inputCount = 2,
            .buildTime = 4.0f,
        }},
        .resultMaterial = MAT_NONE,
        .materialFromStage = -1,
        .materialFromSlot = -1,
    },
    [CONSTRUCTION_WORKSHOP_KEG_TAP] = {
        .name = "Keg Tap",
        .buildCategory = BUILD_WORKSHOP,
        .stageCount = 1,
        .stages = {{
            .inputs = {
                { .alternatives = {{ .itemType = ITEM_PLANKS }}, .altCount = 1, .count = 2, .anyBuildingMat = false },
            },
            .inputCount = 1,
            .buildTime = 2.0f,
        }},
        .resultMaterial = MAT_NONE,
        .materialFromStage = -1,
        .materialFromSlot = -1,
    },
    [CONSTRUCTION_WORKSHOP_COUNTER] = {
        .name = "Counter",
        .buildCategory = BUILD_WORKSHOP,
        .stageCount = 1,
        .stages = {{
            .inputs = {
                {
                    .alternatives = {{ .itemType = ITEM_PLANKS }},
                    .altCount = 1,
                    .count = 3,
                    .anyBuildingMat = false,
                },
            },
            .inputCount = 1,
            .buildTime = 1.5f,
        }},
        .resultMaterial = MAT_NONE,
        .materialFromStage = -1,
        .materialFromSlot = -1,
    },
    // Furniture, appended (saves store recipe indices)
    [CONSTRUCTION_TABLE] = {
        .name = "Table",
        .buildCategory = BUILD_FURNITURE,
        .stageCount = 1,
        .stages = {{
            .inputs = {{
                .alternatives = {{ .itemType = ITEM_PLANKS }},
                .altCount = 1,
                .count = 3,
                .anyBuildingMat = false,
            }},
            .inputCount = 1,
            .buildTime = 1.5f,
        }},
        .resultMaterial = MAT_NONE,    // wood of the planks
        .materialFromStage = 0,
        .materialFromSlot = 0,
    },
    // Pipes (pipes.h): bricks for now (user, 2026-11-26), a clay pipe item later
    [CONSTRUCTION_DRAIN] = {
        .name = "Drain Pipe",
        .buildCategory = BUILD_PIPE,
        .stageCount = 1,
        .stages = {{
            .inputs = {{ .alternatives = {{ .itemType = ITEM_BRICKS }}, .altCount = 1, .count = 1, .anyBuildingMat = false }},
            .inputCount = 1,
            .buildTime = 0.25f,   // game hours: dig a trench, lay the pipe, cover it
        }},
        .resultMaterial = MAT_NONE,
    },
    [CONSTRUCTION_DRAIN_OUTLET] = {
        .name = "Drain Outlet",
        .buildCategory = BUILD_PIPE,
        .stageCount = 1,
        .stages = {{
            .inputs = {{ .alternatives = {{ .itemType = ITEM_BRICKS }}, .altCount = 1, .count = 2, .anyBuildingMat = false }},
            .inputCount = 1,
            .buildTime = 0.5f,    // game hours: the drain's end, where it flows out
        }},
        .resultMaterial = MAT_NONE,
    },
    [CONSTRUCTION_BELT] = {
        .name = "Conveyor Belt",
        .buildCategory = BUILD_BELT,
        .stageCount = 1,
        .stages = {{
            .inputs = {
                {
                    .alternatives = {{ .itemType = ITEM_PLANKS }},
                    .altCount = 1,
                    .count = 2,
                    .anyBuildingMat = false,
                },
                {
                    .alternatives = {{ .itemType = ITEM_CORDAGE }},
                    .altCount = 1,
                    .count = 1,
                    .anyBuildingMat = false,
                },
            },
            .inputCount = 2,
            .buildTime = 0.5f,   // game hours: lay rollers, tie the band
        }},
        .resultMaterial = MAT_NONE,
        .materialFromStage = 0,
        .materialFromSlot = 0,
    },
    // An elevator shaft: a plank frame with a hand-hauled hoist. Built like a ladder: on a
    // floor it makes a shaft from there up one level (cutting the floor above); built on
    // the top of a shaft it extends it one more level. A car runs as soon as it spans two.
    [CONSTRUCTION_SHAFT] = {
        .name = "Elevator Shaft",
        .buildCategory = BUILD_SHAFT,
        .stageCount = 1,
        .stages = {{
            .inputs = {
                {
                    .alternatives = {{ .itemType = ITEM_PLANKS }},
                    .altCount = 1,
                    .count = 4,
                    .anyBuildingMat = false,
                },
                {
                    .alternatives = {{ .itemType = ITEM_CORDAGE }},
                    .altCount = 1,
                    .count = 2,
                    .anyBuildingMat = false,
                },
            },
            .inputCount = 2,
            .buildTime = 1.0f,   // game hours: frame the level, rig the rope
        }},
        .resultMaterial = MAT_NONE,
        .materialFromStage = 0,
        .materialFromSlot = 0,
    },
    // Survival toilet ladder (docs/todo/gameplay/survival-toilet.md)
    [CONSTRUCTION_PIT_LATRINE] = {
        .name = "Pit Latrine",
        .buildCategory = BUILD_FURNITURE,
        .stageCount = 1,
        .stages = {{
            .inputs = {{
                .alternatives = {{ .itemType = ITEM_STICKS }},
                .altCount = 1,
                .count = 4,
                .anyBuildingMat = false,
            }},
            .inputCount = 1,
            .buildTime = 1.0f,   // dig the pit, lash a seat over it
        }},
        .resultMaterial = MAT_NONE,
        .materialFromStage = 0,
        .materialFromSlot = 0,
    },
    [CONSTRUCTION_TOILET] = {
        .name = "Toilet",
        .buildCategory = BUILD_FURNITURE,
        .stageCount = 1,
        .stages = {{
            .inputs = {{
                .alternatives = {{ .itemType = ITEM_PLANKS }, { .itemType = ITEM_CLAY }},
                .altCount = 2,
                .count = 3,
                .anyBuildingMat = false,
            }},
            .inputCount = 1,
            .buildTime = 1.5f,   // a box seat over a pit (no water yet: a dry toilet)
        }},
        .resultMaterial = MAT_NONE,    // wood or clay it was made of
        .materialFromStage = 0,
        .materialFromSlot = 0,
    },
    [CONSTRUCTION_RAILING] = {
        .name = "Railing",
        .buildCategory = BUILD_WALL,   // placed like a wall; completion makes a CELL_RAILING
        .stageCount = 1,
        .stages = {{
            .inputs = {{
                .alternatives = {{ .itemType = ITEM_STICKS }, { .itemType = ITEM_PLANKS }},
                .altCount = 2,
                .count = 2,
                .anyBuildingMat = false,
            }},
            .inputCount = 1,
            .buildTime = 0.5f,   // posts and a rail
        }},
        .resultMaterial = MAT_NONE,    // the wood it was made of
        .materialFromStage = 0,
        .materialFromSlot = 0,
    },
    [CONSTRUCTION_FIRE_BARREL] = {
        .name = "Burning Barrel",
        .buildCategory = BUILD_FURNITURE,
        .stageCount = 1,
        .stages = {{
            .inputs = {{
                .alternatives = {{ .itemType = ITEM_PLANKS }},
                .altCount = 1,
                .count = 4,
                .anyBuildingMat = false,
            }},
            .inputCount = 1,
            .buildTime = 1.0f,   // staves and hoops; built empty, haulers bring the fuel
        }},
        .resultMaterial = MAT_NONE,    // the wood it was made of
        .materialFromStage = 0,
        .materialFromSlot = 0,
    },
    [CONSTRUCTION_TROUGH] = {
        .name = "Trough",
        .buildCategory = BUILD_FURNITURE,
        .stageCount = 1,
        .stages = {{
            .inputs = {{
                .alternatives = {{ .itemType = ITEM_PLANKS }, { .itemType = ITEM_LOG }},
                .altCount = 2,
                .count = 2,
                .anyBuildingMat = false,
            }},
            .inputCount = 1,
            .buildTime = 1.0f,   // built empty, haulers bring the hay
        }},
        .resultMaterial = MAT_NONE,    // the wood it was made of
        .materialFromStage = 0,
        .materialFromSlot = 0,
    },
    [CONSTRUCTION_LEVER] = {
        .name = "Lever",
        .buildCategory = BUILD_FURNITURE,   // listed with furniture; completing it places a lever (mechanisms.h)
        .stageCount = 1,
        .stages = {{
            .inputs = {
                { .alternatives = {{ .itemType = ITEM_STICKS }}, .altCount = 1, .count = 2, .anyBuildingMat = false },
                { .alternatives = {{ .itemType = ITEM_ROCK }}, .altCount = 1, .count = 1, .anyBuildingMat = false },
            },
            .inputCount = 2,
            .buildTime = 1.5f,
        }},
        .resultMaterial = MAT_NONE,
        .materialFromStage = 0,
        .materialFromSlot = 1,
    },
    [CONSTRUCTION_PRESSURE_PLATE] = {
        .name = "Pressure Plate",
        .buildCategory = BUILD_FURNITURE,   // listed with furniture; completing it places a plate (mechanisms.h)
        .stageCount = 1,
        .stages = {{
            .inputs = {{
                .alternatives = {{ .itemType = ITEM_ROCK }},
                .altCount = 1,
                .count = 2,
                .anyBuildingMat = false,
            }},
            .inputCount = 1,
            .buildTime = 1.5f,
        }},
        .resultMaterial = MAT_NONE,
        .materialFromStage = 0,
        .materialFromSlot = 0,
    },
    [CONSTRUCTION_GATE] = {
        .name = "Gate",
        .buildCategory = BUILD_DOOR,   // placed like a door (in a railing or wall line); completion makes a CELL_GATE
        .stageCount = 1,
        .stages = {{
            .inputs = {{
                .alternatives = {{ .itemType = ITEM_STICKS }, { .itemType = ITEM_PLANKS }},
                .altCount = 2,
                .count = 3,
                .anyBuildingMat = false,
            }},
            .inputCount = 1,
            .buildTime = 0.75f,   // a hinged rail and a latch
        }},
        .resultMaterial = MAT_NONE,    // the wood it was made of
        .materialFromStage = 0,
        .materialFromSlot = 0,
    },
};

const ConstructionRecipe* GetConstructionRecipe(int recipeIndex) {
    if (recipeIndex < 0 || recipeIndex >= CONSTRUCTION_RECIPE_COUNT) return NULL;
    return &constructionRecipes[recipeIndex];
}

bool ConstructionInputAcceptsItem(const ConstructionInput* input, ItemType type) {
    if (input->anyBuildingMat) {
        return ItemIsBuildingMat(type);
    }
    for (int i = 0; i < input->altCount; i++) {
        if (input->alternatives[i].itemType == type) return true;
    }
    return false;
}

int GetConstructionRecipeCountForCategory(BuildCategory cat) {
    int count = 0;
    for (int i = 0; i < CONSTRUCTION_RECIPE_COUNT; i++) {
        if (constructionRecipes[i].buildCategory == cat) count++;
    }
    return count;
}

// Maps WorkshopType enum → ConstructionRecipeIndex. Uses int to avoid
// circular dependency (workshops.h includes construction.h).
int GetConstructionRecipeForWorkshopType(int workshopType) {
    switch (workshopType) {
        case WORKSHOP_CAMPFIRE:     return CONSTRUCTION_WORKSHOP_CAMPFIRE;
        case WORKSHOP_DRYING_RACK:  return CONSTRUCTION_WORKSHOP_DRYING_RACK;
        case WORKSHOP_ROPE_MAKER:   return CONSTRUCTION_WORKSHOP_ROPE_MAKER;
        case WORKSHOP_CHARCOAL_PIT: return CONSTRUCTION_WORKSHOP_CHARCOAL_PIT;
        case WORKSHOP_HEARTH:       return CONSTRUCTION_WORKSHOP_HEARTH;
        case WORKSHOP_STONECUTTER:  return CONSTRUCTION_WORKSHOP_STONECUTTER;
        case WORKSHOP_SAWMILL:      return CONSTRUCTION_WORKSHOP_SAWMILL;
        case WORKSHOP_KILN:         return CONSTRUCTION_WORKSHOP_KILN;
        case WORKSHOP_CARPENTER:    return CONSTRUCTION_WORKSHOP_CARPENTER;
        case WORKSHOP_GROUND_FIRE:  return CONSTRUCTION_WORKSHOP_GROUND_FIRE;
        case WORKSHOP_BUTCHER:      return CONSTRUCTION_WORKSHOP_BUTCHER;
        case WORKSHOP_COMPOST_PILE: return CONSTRUCTION_WORKSHOP_COMPOST_PILE;
        case WORKSHOP_QUERN:        return CONSTRUCTION_WORKSHOP_QUERN;
        case WORKSHOP_LOOM:         return CONSTRUCTION_WORKSHOP_LOOM;
        case WORKSHOP_TANNING_RACK: return CONSTRUCTION_WORKSHOP_TANNING_RACK;
        case WORKSHOP_TAILOR:       return CONSTRUCTION_WORKSHOP_TAILOR;
        case WORKSHOP_MUD_MIXER:   return CONSTRUCTION_WORKSHOP_MUD_MIXER;
        case WORKSHOP_STOVE:       return CONSTRUCTION_WORKSHOP_STOVE;
        case WORKSHOP_COUNTER:     return CONSTRUCTION_WORKSHOP_COUNTER;
        case WORKSHOP_SMOKEHOUSE:  return CONSTRUCTION_WORKSHOP_SMOKEHOUSE;
        case WORKSHOP_BREWING_VAT: return CONSTRUCTION_WORKSHOP_BREWING_VAT;
        case WORKSHOP_KEG_TAP:     return CONSTRUCTION_WORKSHOP_KEG_TAP;
        default: return -1;
    }
}

int GetConstructionRecipeIndicesForCategory(BuildCategory cat, int* outIndices, int maxOut) {
    int count = 0;
    for (int i = 0; i < CONSTRUCTION_RECIPE_COUNT && count < maxOut; i++) {
        if (constructionRecipes[i].buildCategory == cat) {
            outIndices[count++] = i;
        }
    }
    return count;
}
