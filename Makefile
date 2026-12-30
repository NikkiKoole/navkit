CC := clang
MACOSX_DEPLOYMENT_TARGET ?= 14.0
export MACOSX_DEPLOYMENT_TARGET

# Plain `make` builds the game (otherwise the first rule below, a raylib object, would be the default).
# `make all` builds every target.
.DEFAULT_GOAL := path

# Set to 1 to generate 16x16 atlas, 0 for 8x8 only
GENERATE_16X16 ?= 0

CFLAGS  := -std=c11 -pedantic -O2 -g -I. -Ivendor -Wall -Wextra \
           -Wcast-qual -Wcast-align -Wwrite-strings -Wundef -Wformat=2 \
           -Wstrict-prototypes -Wmissing-prototypes -Wredundant-decls -Wnested-externs \
           -Wno-shadow

# Test files compile at -O0 for speed (game logic in test_unity.o stays at -O2)
TCFLAGS := -std=c11 -pedantic -O0 -g -I. -Ivendor -Wall -Wextra \
           -Wcast-qual -Wcast-align -Wwrite-strings -Wundef -Wformat=2 \
           -Wstrict-prototypes -Wmissing-prototypes -Wredundant-decls -Wnested-externs \
           -Wno-shadow

BINDIR := build/bin

# ---------------------------------------------------------------------------
# Vendored raylib (built from vendor/raylib/)
# ---------------------------------------------------------------------------
RAYLIB_DIR    := vendor/raylib
RAYLIB_BUILDDIR := build/raylib
RAYLIB_LIB    := $(RAYLIB_BUILDDIR)/libraylib.a
RAYLIB_CFLAGS := -std=c11 -O2 -I$(RAYLIB_DIR) -I$(RAYLIB_DIR)/external/glfw/include \
                 -DPLATFORM_DESKTOP -DGRAPHICS_API_OPENGL_33 \
                 -Wno-unused-function -Wno-unused-variable -Wno-unused-parameter \
                 -Wno-missing-field-initializers -Wno-implicit-fallthrough
RAYLIB_SRCS   := $(RAYLIB_DIR)/rcore.c $(RAYLIB_DIR)/rshapes.c $(RAYLIB_DIR)/rtextures.c \
                 $(RAYLIB_DIR)/rtext.c $(RAYLIB_DIR)/raudio.c $(RAYLIB_DIR)/utils.c $(RAYLIB_DIR)/rglfw.c
RAYLIB_OBJS   := $(patsubst $(RAYLIB_DIR)/%.c,$(RAYLIB_BUILDDIR)/raylib_%.o,$(RAYLIB_SRCS))

# macOS link flags for raylib (static)
LDFLAGS := -L$(RAYLIB_BUILDDIR) -lraylib -framework OpenGL -framework Cocoa -framework IOKit \
           -framework CoreAudio -framework CoreVideo -framework CoreMIDI -lm -lpthread

# Build individual raylib object files
$(RAYLIB_BUILDDIR)/raylib_%.o: $(RAYLIB_DIR)/%.c $(RAYLIB_DIR)/rlgl.h | $(RAYLIB_BUILDDIR)
	@$(CC) $(RAYLIB_CFLAGS) -c -o $@ $<

# rcore.c includes the platform layer (patched: platforms/rcore_desktop_glfw.c)
$(RAYLIB_BUILDDIR)/raylib_rcore.o: $(RAYLIB_DIR)/platforms/rcore_desktop_glfw.c

# rglfw includes Objective-C (.m) files on macOS
$(RAYLIB_BUILDDIR)/raylib_rglfw.o: $(RAYLIB_DIR)/rglfw.c | $(RAYLIB_BUILDDIR)
	@$(CC) $(RAYLIB_CFLAGS) -x objective-c -c -o $@ $<

# Archive into static library
$(RAYLIB_LIB): $(RAYLIB_OBJS)
	@ar rcs $@ $^
	@echo "Built $(RAYLIB_LIB)"

# Define your targets here
TARGETS := steer crowd flow path soundsystem-daw jukebox-test mechanisms

# Source files for each target (using unity build for path)
steer_SRC      := experiments/steering/demo.c experiments/steering/steering.c
crowd_SRC      := experiments/crowd/demo.c
flow_SRC       := experiments/flow/demo.c
path_SRC       := src/unity.c src/sound/sound_phrase.c src/sound/sound_synth_bridge.c
soundsystem-daw_SRC := soundsystem/demo/daw.c
jukebox-test_SRC := soundsystem/tools/jukebox_test.c src/sound/sound_phrase.c src/sound/sound_synth_bridge.c
mechanisms_SRC := experiments/mechanisms/demo.c
sound_phrase_wav_SRC := tools/sound_phrase_wav.c src/sound/sound_phrase.c

# Test targets - all link against precompiled test_unity.o for shared game logic
TEST_UNITY_OBJ := $(BINDIR)/test_unity.o
test_pathing_SRC    := tests/test_pathfinding.c
test_mover_SRC      := tests/test_mover.c
test_steering_SRC   := tests/test_steering.c experiments/steering/steering.c
test_jobs_SRC       := tests/test_jobs.c
test_water_SRC      := tests/test_water.c
test_groundwear_SRC := tests/test_groundwear.c
test_fire_SRC       := tests/test_fire.c
test_temperature_SRC := tests/test_temperature.c
test_steam_SRC       := tests/test_steam.c
test_materials_SRC   := tests/test_materials.c
test_time_SRC        := tests/test_time.c
test_time_specs_SRC  := tests/test_time_specs.c
test_high_speed_SRC  := tests/test_high_speed.c
test_trees_SRC       := tests/test_trees.c
test_terrain_SRC     := tests/test_terrain.c
test_grid_audit_SRC  := tests/test_grid_audit.c
test_floordirt_SRC   := tests/test_floordirt.c
test_mud_SRC         := tests/test_mud.c
test_seasons_SRC     := tests/test_seasons.c
test_weather_SRC     := tests/test_weather.c
test_wind_SRC        := tests/test_wind.c
test_snow_SRC        := tests/test_snow.c
test_thunderstorm_SRC := tests/test_thunderstorm.c
test_lighting_SRC    := tests/test_lighting.c
test_workshop_linking_SRC := tests/test_workshop_stockpile_linking.c
test_hunger_SRC      := tests/test_hunger.c
test_stacking_SRC    := tests/test_stacking.c
test_containers_SRC  := tests/test_containers.c
test_inventory_SRC   := tests/test_inventory.c
test_commands_SRC    := tests/test_commands.c
test_find_SRC        := tests/test_find.c
test_action_queue_SRC := tests/test_action_queue.c
test_money_SRC := tests/test_money.c
test_places_SRC := tests/test_places.c
test_sleep_SRC       := tests/test_sleep.c
test_furniture_SRC   := tests/test_furniture.c
test_balance_SRC     := tests/test_balance.c
test_cross_z_SRC     := tests/test_cross_z.c
test_workshop_deconstruction_SRC := tests/test_workshop_deconstruction.c
test_tool_quality_SRC := tests/test_tool_quality.c
test_doors_SRC       := tests/test_doors.c
test_pipes_SRC       := tests/test_pipes.c
test_links_SRC       := tests/test_links.c
test_butchering_SRC  := tests/test_butchering.c
test_hunting_SRC     := tests/test_hunting.c
test_spoilage_SRC    := tests/test_spoilage.c
test_fog_SRC         := tests/test_fog.c
test_farming_SRC     := tests/test_farming.c
test_clothing_SRC    := tests/test_clothing.c
test_thirst_SRC      := tests/test_thirst.c
test_mud_cob_SRC     := tests/test_mud_cob.c
test_reeds_SRC       := tests/test_reeds.c
test_loop_closers_SRC := tests/test_loop_closers.c
test_namegen_SRC     := tests/test_namegen.c
test_action_registry_SRC := tests/test_action_registry.c
test_describe_SRC := tests/test_describe.c
test_biome_presets_SRC := tests/test_biome_presets.c
test_trains_SRC      := tests/test_trains.c
test_widetrack_SRC   := tests/test_widetrack.c
test_tide_SRC        := tests/test_tide.c
test_mood_SRC        := tests/test_mood.c
test_rooms_SRC       := tests/test_rooms.c
test_toilet_SRC      := tests/test_toilet.c
test_notice_SRC      := tests/test_notice.c
test_explosion_SRC   := tests/test_explosion.c
test_support_SRC     := tests/test_support.c
test_throwing_SRC    := tests/test_throwing.c
test_town_SRC        := tests/test_town.c

# ---------------------------------------------------------------------------
# Unity build dependency tracking
# ---------------------------------------------------------------------------
# Both unity.c and test_unity.c #include all .c/.h files, but make doesn't
# know about those includes. Without this, changing a header (e.g. adding an
# enum value) won't trigger a rebuild, causing stale-object bugs.
GAME_SOURCES := $(wildcard src/*.h src/*.c src/**/*.h src/**/*.c nav/*.h nav/*.c tests/test_unity.c assets/*.h)

# Precompile test_unity.o once (the expensive part)
$(TEST_UNITY_OBJ): $(GAME_SOURCES) $(RAYLIB_LIB) | $(BINDIR)
	$(CC) $(CFLAGS) -c -o $@ tests/test_unity.c

# Soundsystem tests - standalone, no test_unity.c needed
test_soundsystem_SRC := tests/test_soundsystem.c
test_daw_file_SRC := soundsystem/tests/test_daw_file.c

# Mechanisms test - standalone, no test_unity.c needed
test_mechanisms_SRC := tests/test_mechanisms.c

all: $(RAYLIB_LIB) $(addprefix $(BINDIR)/,$(TARGETS)) $(BINDIR)/path8

$(BINDIR):
	mkdir -p $(BINDIR)

$(RAYLIB_BUILDDIR):
	mkdir -p $(RAYLIB_BUILDDIR)

# Unity build targets need to rebuild when any source file changes
$(BINDIR)/path: $(GAME_SOURCES)
$(BINDIR)/path8: $(GAME_SOURCES)

# Pattern rule: build executable targets from their corresponding _SRC
# (only matches direct children of BINDIR, not subdirectories or .o files)
$(BINDIR)/%: $(RAYLIB_LIB) | $(BINDIR)
	@if [ -n "$($*_SRC)" ]; then $(CC) $(CFLAGS) -o $@ $($*_SRC) $(LDFLAGS); fi

SOUNDSYSTEM_HEADERS := $(wildcard soundsystem/engines/*.h soundsystem/demo/*.h soundsystem/soundsystem.h)

DAW_CFLAGS := -std=c11 -pedantic -O0 -g -I. -Ivendor -Wall -Wextra -Wno-shadow -Wno-unused-function -Wno-unused-variable

$(BINDIR)/soundsystem-daw: $(soundsystem-daw_SRC) $(SOUNDSYSTEM_HEADERS) $(RAYLIB_LIB) | $(BINDIR)
	$(CC) $(DAW_CFLAGS) -o $@ $(soundsystem-daw_SRC) $(LDFLAGS)

$(BINDIR)/jukebox-test: $(jukebox-test_SRC) $(RAYLIB_LIB) | $(BINDIR)
	$(CC) $(CFLAGS) -Wno-unused-function -Wno-unused-variable -o $@ $(jukebox-test_SRC) $(LDFLAGS)


# Pathing test - links raylib for GetTime() etc used in pathfinding.c
test_pathing: $(TEST_UNITY_OBJ)
	@echo "Running pathfinding tests..."
	@$(CC) $(TCFLAGS) -Wno-overlength-strings -o $(BINDIR)/$@ $(test_pathing_SRC) $(TEST_UNITY_OBJ) $(LDFLAGS)
	-@./$(BINDIR)/test_pathing -q || echo test_pathing >> $(TEST_FAILURES)

# Mover test
test_mover: $(TEST_UNITY_OBJ)
	@echo "Running mover tests..."
	@$(CC) $(TCFLAGS) -o $(BINDIR)/$@ $(test_mover_SRC) $(TEST_UNITY_OBJ) $(LDFLAGS)
	-@./$(BINDIR)/test_mover -q || echo test_mover >> $(TEST_FAILURES)

# Steering test (doesn't use test_unity)
# nav library on its own: stub host only, no raylib, no game code (guards the extraction)
# Per-cell layers only through their macros (GRID(x, y, z), ...), never layer[z][y][x]
test_layer_access:
	@./tools/check_layer_access.sh

test_nav_standalone: $(BINDIR)
	@$(CC) $(TCFLAGS) -o $(BINDIR)/$@ tests/test_nav_standalone.c
	-@./$(BINDIR)/test_nav_standalone || echo test_nav_standalone >> $(TEST_FAILURES)

# Randomized adversarial checks of every nav algorithm vs ground truth (optimized: it's heavy)
test_nav_fuzz: $(BINDIR)
	@$(CC) $(subst -O0,-O2,$(TCFLAGS)) -o $(BINDIR)/$@ tests/test_nav_fuzz.c
	-@./$(BINDIR)/test_nav_fuzz || echo test_nav_fuzz >> $(TEST_FAILURES)

test_steering: $(RAYLIB_LIB) | $(BINDIR)
	@echo "Running steering tests..."
	@$(CC) $(TCFLAGS) -o $(BINDIR)/$@ $(test_steering_SRC) $(LDFLAGS)
	-@./$(BINDIR)/test_steering -q || echo test_steering >> $(TEST_FAILURES)

# Jobs test
test_jobs: $(TEST_UNITY_OBJ)
	@echo "Running jobs tests..."
	@$(CC) $(TCFLAGS) -o $(BINDIR)/$@ $(test_jobs_SRC) $(TEST_UNITY_OBJ) $(LDFLAGS)
	-@./$(BINDIR)/test_jobs -q || echo test_jobs >> $(TEST_FAILURES)

# Water test
test_water: $(TEST_UNITY_OBJ)
	@echo "Running water tests..."
	@$(CC) $(TCFLAGS) -o $(BINDIR)/$@ $(test_water_SRC) $(TEST_UNITY_OBJ) $(LDFLAGS)
	-@./$(BINDIR)/test_water -q || echo test_water >> $(TEST_FAILURES)

# Ground wear test
test_groundwear: $(TEST_UNITY_OBJ)
	@echo "Running groundwear tests..."
	@$(CC) $(TCFLAGS) -o $(BINDIR)/$@ $(test_groundwear_SRC) $(TEST_UNITY_OBJ) $(LDFLAGS)
	-@./$(BINDIR)/test_groundwear -q || echo test_groundwear >> $(TEST_FAILURES)

# Fire test
test_fire: $(TEST_UNITY_OBJ)
	@echo "Running fire tests..."
	@$(CC) $(TCFLAGS) -o $(BINDIR)/$@ $(test_fire_SRC) $(TEST_UNITY_OBJ) $(LDFLAGS)
	-@./$(BINDIR)/test_fire -q || echo test_fire >> $(TEST_FAILURES)

# Temperature test
test_temperature: $(TEST_UNITY_OBJ)
	@echo "Running temperature tests..."
	@$(CC) $(TCFLAGS) -o $(BINDIR)/$@ $(test_temperature_SRC) $(TEST_UNITY_OBJ) $(LDFLAGS)
	-@./$(BINDIR)/test_temperature -q || echo test_temperature >> $(TEST_FAILURES)

# Steam test
test_steam: $(TEST_UNITY_OBJ)
	@echo "Running steam tests..."
	@$(CC) $(TCFLAGS) -o $(BINDIR)/$@ $(test_steam_SRC) $(TEST_UNITY_OBJ) $(LDFLAGS)
	-@./$(BINDIR)/test_steam -q || echo test_steam >> $(TEST_FAILURES)

# Materials test
test_materials: $(TEST_UNITY_OBJ)
	@echo "Running materials tests..."
	@$(CC) $(TCFLAGS) -o $(BINDIR)/$@ $(test_materials_SRC) $(TEST_UNITY_OBJ) $(LDFLAGS)
	-@./$(BINDIR)/test_materials -q || echo test_materials >> $(TEST_FAILURES)

# Time test
test_time: $(TEST_UNITY_OBJ)
	@echo "Running time tests..."
	@$(CC) $(TCFLAGS) -o $(BINDIR)/$@ $(test_time_SRC) $(TEST_UNITY_OBJ) $(LDFLAGS)
	-@./$(BINDIR)/test_time -q || echo test_time >> $(TEST_FAILURES)

# Time specification tests
test_time_specs: $(TEST_UNITY_OBJ)
	@echo "Running time specs tests..."
	@$(CC) $(TCFLAGS) -o $(BINDIR)/$@ $(test_time_specs_SRC) $(TEST_UNITY_OBJ) $(LDFLAGS)
	-@./$(BINDIR)/test_time_specs -q || echo test_time_specs >> $(TEST_FAILURES)

# High game speed safety tests
test_high_speed: $(TEST_UNITY_OBJ)
	@echo "Running high speed tests..."
	@$(CC) $(TCFLAGS) -o $(BINDIR)/$@ $(test_high_speed_SRC) $(TEST_UNITY_OBJ) $(LDFLAGS)
	-@./$(BINDIR)/test_high_speed -q || echo test_high_speed >> $(TEST_FAILURES)

# Trees test
test_trees: $(TEST_UNITY_OBJ)
	@echo "Running trees tests..."
	@$(CC) $(TCFLAGS) -o $(BINDIR)/$@ $(test_trees_SRC) $(TEST_UNITY_OBJ) $(LDFLAGS)
	-@./$(BINDIR)/test_trees -q || echo test_trees >> $(TEST_FAILURES)

# Terrain test
test_terrain: $(TEST_UNITY_OBJ)
	@echo "Running terrain tests..."
	@$(CC) $(TCFLAGS) -o $(BINDIR)/$@ $(test_terrain_SRC) $(TEST_UNITY_OBJ) $(LDFLAGS)
	-@./$(BINDIR)/test_terrain -q || echo test_terrain >> $(TEST_FAILURES)

# Grid audit test (grid.md findings)
test_grid_audit: $(TEST_UNITY_OBJ)
	@echo "Running grid audit tests..."
	@$(CC) $(TCFLAGS) -o $(BINDIR)/$@ $(test_grid_audit_SRC) $(TEST_UNITY_OBJ) $(LDFLAGS)
	-@./$(BINDIR)/test_grid_audit -q || echo test_grid_audit >> $(TEST_FAILURES)

# Floor dirt test
test_floordirt: $(TEST_UNITY_OBJ)
	@echo "Running floordirt tests..."
	@$(CC) $(TCFLAGS) -o $(BINDIR)/$@ $(test_floordirt_SRC) $(TEST_UNITY_OBJ) $(LDFLAGS)
	-@./$(BINDIR)/test_floordirt -q || echo test_floordirt >> $(TEST_FAILURES)

# Mud test
test_mud: $(TEST_UNITY_OBJ)
	@echo "Running mud tests..."
	@$(CC) $(TCFLAGS) -o $(BINDIR)/$@ $(test_mud_SRC) $(TEST_UNITY_OBJ) $(LDFLAGS)
	-@./$(BINDIR)/test_mud -q || echo test_mud >> $(TEST_FAILURES)

# Seasons test
test_seasons: $(TEST_UNITY_OBJ)
	@echo "Running season tests..."
	@$(CC) $(TCFLAGS) -o $(BINDIR)/$@ $(test_seasons_SRC) $(TEST_UNITY_OBJ) $(LDFLAGS)
	-@./$(BINDIR)/test_seasons -q || echo test_seasons >> $(TEST_FAILURES)

# Weather test
test_weather: $(TEST_UNITY_OBJ)
	@echo "Running weather tests..."
	@$(CC) $(TCFLAGS) -o $(BINDIR)/$@ $(test_weather_SRC) $(TEST_UNITY_OBJ) $(LDFLAGS)
	-@./$(BINDIR)/test_weather -q || echo test_weather >> $(TEST_FAILURES)

# Wind test
test_wind: $(TEST_UNITY_OBJ)
	@echo "Running wind tests..."
	@$(CC) $(TCFLAGS) -o $(BINDIR)/$@ $(test_wind_SRC) $(TEST_UNITY_OBJ) $(LDFLAGS)
	-@./$(BINDIR)/test_wind -q || echo test_wind >> $(TEST_FAILURES)

# Snow test
test_snow: $(TEST_UNITY_OBJ)
	@echo "Running snow tests..."
	@$(CC) $(TCFLAGS) -o $(BINDIR)/$@ $(test_snow_SRC) $(TEST_UNITY_OBJ) $(LDFLAGS)
	-@./$(BINDIR)/test_snow -q || echo test_snow >> $(TEST_FAILURES)

# Thunderstorm test
test_thunderstorm: $(TEST_UNITY_OBJ)
	@echo "Running thunderstorm tests..."
	@$(CC) $(TCFLAGS) -o $(BINDIR)/$@ $(test_thunderstorm_SRC) $(TEST_UNITY_OBJ) $(LDFLAGS)
	-@./$(BINDIR)/test_thunderstorm -q || echo test_thunderstorm >> $(TEST_FAILURES)

# Lighting test
test_lighting: $(TEST_UNITY_OBJ)
	@echo "Running lighting tests..."
	@$(CC) $(TCFLAGS) -o $(BINDIR)/$@ $(test_lighting_SRC) $(TEST_UNITY_OBJ) $(LDFLAGS)
	-@./$(BINDIR)/test_lighting -q || echo test_lighting >> $(TEST_FAILURES)

test_workshop_linking: $(TEST_UNITY_OBJ)
	@echo "Running workshop-stockpile linking tests..."
	@$(CC) $(TCFLAGS) -o $(BINDIR)/$@ $(test_workshop_linking_SRC) $(TEST_UNITY_OBJ) $(LDFLAGS)
	-@./$(BINDIR)/test_workshop_linking -q || echo test_workshop_linking >> $(TEST_FAILURES)

# Hunger test
test_hunger: $(TEST_UNITY_OBJ)
	@echo "Running hunger tests..."
	@$(CC) $(TCFLAGS) -o $(BINDIR)/$@ $(test_hunger_SRC) $(TEST_UNITY_OBJ) $(LDFLAGS)
	-@./$(BINDIR)/test_hunger -q || echo test_hunger >> $(TEST_FAILURES)

test_stacking: $(TEST_UNITY_OBJ)
	@echo "Running stacking tests..."
	@$(CC) $(TCFLAGS) -o $(BINDIR)/$@ $(test_stacking_SRC) $(TEST_UNITY_OBJ) $(LDFLAGS)
	-@./$(BINDIR)/test_stacking -q || echo test_stacking >> $(TEST_FAILURES)

test_containers: $(TEST_UNITY_OBJ)
	@echo "Running container tests..."
	@$(CC) $(TCFLAGS) -o $(BINDIR)/$@ $(test_containers_SRC) $(TEST_UNITY_OBJ) $(LDFLAGS)
	-@./$(BINDIR)/test_containers -q || echo test_containers >> $(TEST_FAILURES)

test_inventory: $(TEST_UNITY_OBJ)
	@echo "Running inventory tests..."
	@$(CC) $(TCFLAGS) -o $(BINDIR)/$@ $(test_inventory_SRC) $(TEST_UNITY_OBJ) $(LDFLAGS)
	-@./$(BINDIR)/test_inventory -q || echo test_inventory >> $(TEST_FAILURES)

test_commands: $(TEST_UNITY_OBJ)
	@echo "Running command table tests..."
	@$(CC) $(TCFLAGS) -o $(BINDIR)/$@ $(test_commands_SRC) $(TEST_UNITY_OBJ) $(LDFLAGS)
	-@./$(BINDIR)/test_commands -q || echo test_commands >> $(TEST_FAILURES)

test_find: $(TEST_UNITY_OBJ)
	@echo "Running find index tests..."
	@$(CC) $(TCFLAGS) -o $(BINDIR)/$@ $(test_find_SRC) $(TEST_UNITY_OBJ) $(LDFLAGS)
	-@./$(BINDIR)/test_find -q || echo test_find >> $(TEST_FAILURES)

test_action_queue: $(TEST_UNITY_OBJ)
	@echo "Running action queue tests..."
	@$(CC) $(TCFLAGS) -o $(BINDIR)/$@ $(test_action_queue_SRC) $(TEST_UNITY_OBJ) $(LDFLAGS)
	-@./$(BINDIR)/test_action_queue -q || echo test_action_queue >> $(TEST_FAILURES)

test_money: $(TEST_UNITY_OBJ)
	@echo "Running money tests..."
	@$(CC) $(TCFLAGS) -o $(BINDIR)/$@ $(test_money_SRC) $(TEST_UNITY_OBJ) $(LDFLAGS)
	-@./$(BINDIR)/test_money -q || echo test_money >> $(TEST_FAILURES)

test_places: $(TEST_UNITY_OBJ)
	@echo "Running places tests..."
	@$(CC) $(TCFLAGS) -o $(BINDIR)/$@ $(test_places_SRC) $(TEST_UNITY_OBJ) $(LDFLAGS)
	-@./$(BINDIR)/test_places -q || echo test_places >> $(TEST_FAILURES)

test_sleep: $(TEST_UNITY_OBJ)
	@echo "Running sleep tests..."
	@$(CC) $(TCFLAGS) -o $(BINDIR)/$@ $(test_sleep_SRC) $(TEST_UNITY_OBJ) $(LDFLAGS)
	-@./$(BINDIR)/test_sleep -q || echo test_sleep >> $(TEST_FAILURES)

test_furniture: $(TEST_UNITY_OBJ)
	@echo "Running furniture tests..."
	@$(CC) $(TCFLAGS) -o $(BINDIR)/$@ $(test_furniture_SRC) $(TEST_UNITY_OBJ) $(LDFLAGS)
	-@./$(BINDIR)/test_furniture -q || echo test_furniture >> $(TEST_FAILURES)

test_balance: $(TEST_UNITY_OBJ)
	@echo "Running balance tests..."
	@$(CC) $(TCFLAGS) -o $(BINDIR)/$@ $(test_balance_SRC) $(TEST_UNITY_OBJ) $(LDFLAGS)
	-@./$(BINDIR)/test_balance -q || echo test_balance >> $(TEST_FAILURES)

test_cross_z: $(TEST_UNITY_OBJ)
	@echo "Running cross-z-level tests..."
	@$(CC) $(TCFLAGS) -o $(BINDIR)/$@ $(test_cross_z_SRC) $(TEST_UNITY_OBJ) $(LDFLAGS)
	-@./$(BINDIR)/test_cross_z -q || echo test_cross_z >> $(TEST_FAILURES)

test_workshop_deconstruction: $(TEST_UNITY_OBJ)
	@echo "Running workshop deconstruction tests..."
	@$(CC) $(TCFLAGS) -o $(BINDIR)/$@ $(test_workshop_deconstruction_SRC) $(TEST_UNITY_OBJ) $(LDFLAGS)
	-@./$(BINDIR)/test_workshop_deconstruction -q || echo test_workshop_deconstruction >> $(TEST_FAILURES)

test_tool_quality: $(TEST_UNITY_OBJ)
	@echo "Running tool quality tests..."
	@$(CC) $(TCFLAGS) -o $(BINDIR)/$@ $(test_tool_quality_SRC) $(TEST_UNITY_OBJ) $(LDFLAGS)
	-@./$(BINDIR)/test_tool_quality -q || echo test_tool_quality >> $(TEST_FAILURES)

test_doors: $(TEST_UNITY_OBJ)
	@echo "Running door & shelter tests..."
	@$(CC) $(TCFLAGS) -o $(BINDIR)/$@ $(test_doors_SRC) $(TEST_UNITY_OBJ) $(LDFLAGS)
	-@./$(BINDIR)/test_doors -q || echo test_doors >> $(TEST_FAILURES)

test_pipes: $(TEST_UNITY_OBJ)
	@echo "Running pipe (drain spike) tests..."
	@$(CC) $(TCFLAGS) -o $(BINDIR)/$@ $(test_pipes_SRC) $(TEST_UNITY_OBJ) $(LDFLAGS)
	-@./$(BINDIR)/test_pipes -q || echo test_pipes >> $(TEST_FAILURES)

test_links: $(TEST_UNITY_OBJ)
	@echo "Running lever / plate / link tests..."
	@$(CC) $(TCFLAGS) -o $(BINDIR)/$@ $(test_links_SRC) $(TEST_UNITY_OBJ) $(LDFLAGS)
	-@./$(BINDIR)/test_links -q || echo test_links >> $(TEST_FAILURES)

test_butchering: $(TEST_UNITY_OBJ)
	@echo "Running butchering tests..."
	@$(CC) $(TCFLAGS) -o $(BINDIR)/$@ $(test_butchering_SRC) $(TEST_UNITY_OBJ) $(LDFLAGS)
	-@./$(BINDIR)/test_butchering -q || echo test_butchering >> $(TEST_FAILURES)

test_hunting: $(TEST_UNITY_OBJ)
	@echo "Running hunting tests..."
	@$(CC) $(TCFLAGS) -o $(BINDIR)/$@ $(test_hunting_SRC) $(TEST_UNITY_OBJ) $(LDFLAGS)
	-@./$(BINDIR)/test_hunting -q || echo test_hunting >> $(TEST_FAILURES)

test_spoilage: $(TEST_UNITY_OBJ)
	@echo "Running spoilage tests..."
	@$(CC) $(TCFLAGS) -o $(BINDIR)/$@ $(test_spoilage_SRC) $(TEST_UNITY_OBJ) $(LDFLAGS)
	-@./$(BINDIR)/test_spoilage -q || echo test_spoilage >> $(TEST_FAILURES)

test_fog: $(TEST_UNITY_OBJ)
	@echo "Running fog of war tests..."
	@$(CC) $(TCFLAGS) -o $(BINDIR)/$@ $(test_fog_SRC) $(TEST_UNITY_OBJ) $(LDFLAGS)
	-@./$(BINDIR)/test_fog -q || echo test_fog >> $(TEST_FAILURES)

test_farming: $(TEST_UNITY_OBJ)
	@echo "Running farming tests..."
	@$(CC) $(TCFLAGS) -o $(BINDIR)/$@ $(test_farming_SRC) $(TEST_UNITY_OBJ) $(LDFLAGS)
	-@./$(BINDIR)/test_farming -q || echo test_farming >> $(TEST_FAILURES)

test_clothing: $(TEST_UNITY_OBJ)
	@echo "Running clothing tests..."
	@$(CC) $(TCFLAGS) -o $(BINDIR)/$@ $(test_clothing_SRC) $(TEST_UNITY_OBJ) $(LDFLAGS)
	-@./$(BINDIR)/test_clothing -q || echo test_clothing >> $(TEST_FAILURES)

test_thirst: $(TEST_UNITY_OBJ)
	@echo "Running thirst tests..."
	@$(CC) $(TCFLAGS) -o $(BINDIR)/$@ $(test_thirst_SRC) $(TEST_UNITY_OBJ) $(LDFLAGS)
	-@./$(BINDIR)/test_thirst -q || echo test_thirst >> $(TEST_FAILURES)

test_mud_cob: $(TEST_UNITY_OBJ)
	@echo "Running mud/cob tests..."
	@$(CC) $(TCFLAGS) -o $(BINDIR)/$@ $(test_mud_cob_SRC) $(TEST_UNITY_OBJ) $(LDFLAGS)
	-@./$(BINDIR)/test_mud_cob -q || echo test_mud_cob >> $(TEST_FAILURES)

test_reeds: $(TEST_UNITY_OBJ)
	@echo "Running reeds tests..."
	@$(CC) $(TCFLAGS) -o $(BINDIR)/$@ $(test_reeds_SRC) $(TEST_UNITY_OBJ) $(LDFLAGS)
	-@./$(BINDIR)/test_reeds -q || echo test_reeds >> $(TEST_FAILURES)

test_loop_closers: $(TEST_UNITY_OBJ)
	@echo "Running loop closers tests..."
	@$(CC) $(TCFLAGS) -o $(BINDIR)/$@ $(test_loop_closers_SRC) $(TEST_UNITY_OBJ) $(LDFLAGS)
	-@./$(BINDIR)/test_loop_closers -q || echo test_loop_closers >> $(TEST_FAILURES)

test_namegen: $(TEST_UNITY_OBJ)
	@echo "Running namegen tests..."
	@$(CC) $(TCFLAGS) -o $(BINDIR)/$@ $(test_namegen_SRC) $(TEST_UNITY_OBJ) $(LDFLAGS)
	-@./$(BINDIR)/test_namegen -q || echo test_namegen >> $(TEST_FAILURES)

test_action_registry: $(TEST_UNITY_OBJ)
	@echo "Running action registry tests..."
	@$(CC) $(TCFLAGS) -o $(BINDIR)/$@ $(test_action_registry_SRC) $(TEST_UNITY_OBJ) $(LDFLAGS)
	-@./$(BINDIR)/test_action_registry -q || echo test_action_registry >> $(TEST_FAILURES)

test_describe: $(TEST_UNITY_OBJ)
	@echo "Running describe tests..."
	@$(CC) $(TCFLAGS) -o $(BINDIR)/$@ $(test_describe_SRC) $(TEST_UNITY_OBJ) $(LDFLAGS)
	-@./$(BINDIR)/test_describe -q || echo test_describe >> $(TEST_FAILURES)

test_biome_presets: $(TEST_UNITY_OBJ)
	@echo "Running biome preset tests..."
	@$(CC) $(TCFLAGS) -o $(BINDIR)/$@ $(test_biome_presets_SRC) $(TEST_UNITY_OBJ) $(LDFLAGS)
	-@./$(BINDIR)/test_biome_presets -q || echo test_biome_presets >> $(TEST_FAILURES)

test_trains: $(TEST_UNITY_OBJ)
	@echo "Running train station tests..."
	@$(CC) $(TCFLAGS) -o $(BINDIR)/$@ $(test_trains_SRC) $(TEST_UNITY_OBJ) $(LDFLAGS)
	-@./$(BINDIR)/test_trains -q || echo test_trains >> $(TEST_FAILURES)

test_widetrack: $(TEST_UNITY_OBJ)
	@echo "Running 2-wide track tests..."
	@$(CC) $(TCFLAGS) -o $(BINDIR)/$@ $(test_widetrack_SRC) $(TEST_UNITY_OBJ) $(LDFLAGS)
	-@./$(BINDIR)/test_widetrack -q || echo test_widetrack >> $(TEST_FAILURES)

test_explosion: $(TEST_UNITY_OBJ)
	@echo "Running explosion tests..."
	@$(CC) $(TCFLAGS) -o $(BINDIR)/$@ $(test_explosion_SRC) $(TEST_UNITY_OBJ) $(LDFLAGS)
	-@./$(BINDIR)/test_explosion -q || echo test_explosion >> $(TEST_FAILURES)

test_throwing: $(TEST_UNITY_OBJ)
	@echo "Running throwing tests..."
	@$(CC) $(TCFLAGS) -o $(BINDIR)/$@ $(test_throwing_SRC) $(TEST_UNITY_OBJ) $(LDFLAGS)
	-@./$(BINDIR)/test_throwing -q || echo test_throwing >> $(TEST_FAILURES)

test_support: $(TEST_UNITY_OBJ)
	@echo "Running structural support tests..."
	@$(CC) $(TCFLAGS) -o $(BINDIR)/$@ $(test_support_SRC) $(TEST_UNITY_OBJ) $(LDFLAGS)
	-@./$(BINDIR)/test_support -q || echo test_support >> $(TEST_FAILURES)

test_tide: $(TEST_UNITY_OBJ)
	@echo "Running tide tests..."
	@$(CC) $(TCFLAGS) -o $(BINDIR)/$@ $(test_tide_SRC) $(TEST_UNITY_OBJ) $(LDFLAGS)
	-@./$(BINDIR)/test_tide -q || echo test_tide >> $(TEST_FAILURES)

test_mood: $(TEST_UNITY_OBJ)
	@echo "Running mood tests..."
	@$(CC) $(TCFLAGS) -o $(BINDIR)/$@ $(test_mood_SRC) $(TEST_UNITY_OBJ) $(LDFLAGS)
	-@./$(BINDIR)/test_mood -q || echo test_mood >> $(TEST_FAILURES)

test_rooms: $(TEST_UNITY_OBJ)
	@echo "Running room detection tests..."
	@$(CC) $(TCFLAGS) -o $(BINDIR)/$@ $(test_rooms_SRC) $(TEST_UNITY_OBJ) $(LDFLAGS)
	-@./$(BINDIR)/test_rooms -q || echo test_rooms >> $(TEST_FAILURES)

test_toilet: $(TEST_UNITY_OBJ)
	@echo "Running survival toilet tests..."
	@$(CC) $(TCFLAGS) -o $(BINDIR)/$@ $(test_toilet_SRC) $(TEST_UNITY_OBJ) $(LDFLAGS)
	-@./$(BINDIR)/test_toilet -q || echo test_toilet >> $(TEST_FAILURES)

test_notice: $(TEST_UNITY_OBJ)
	@echo "Running survival notice tests..."
	@$(CC) $(TCFLAGS) -o $(BINDIR)/$@ $(test_notice_SRC) $(TEST_UNITY_OBJ) $(LDFLAGS)
	-@./$(BINDIR)/test_notice -q || echo test_notice >> $(TEST_FAILURES)

test_town: $(TEST_UNITY_OBJ)
	@echo "Running town tests..."
	@$(CC) $(TCFLAGS) -o $(BINDIR)/$@ $(test_town_SRC) $(TEST_UNITY_OBJ) $(LDFLAGS)
	-@./$(BINDIR)/test_town -q || echo test_town >> $(TEST_FAILURES)

# Soundsystem tests - standalone audio library tests
test_soundsystem: $(BINDIR)
	@echo "Running soundsystem tests..."
	@$(CC) $(TCFLAGS) -o $(BINDIR)/$@ $(test_soundsystem_SRC) -lm
	-@./$(BINDIR)/test_soundsystem -q || echo test_soundsystem >> $(TEST_FAILURES)

test_daw_file: $(BINDIR)
	@echo "Running DAW file round-trip tests..."
	@$(CC) $(TCFLAGS) -Wno-unused-function -Wno-unused-variable -o $(BINDIR)/$@ $(test_daw_file_SRC) -lm
	-@./$(BINDIR)/test_daw_file || echo test_daw_file >> $(TEST_FAILURES)

# All soundsystem tests in one command
test_sound: test_soundsystem test_daw_file

# Mechanisms tests - standalone automation sandbox tests
test_mechanisms: $(BINDIR)
	@echo "Running mechanisms tests..."
	@$(CC) $(TCFLAGS) -o $(BINDIR)/$@ $(test_mechanisms_SRC) -lm
	-@./$(BINDIR)/test_mechanisms -q || echo test_mechanisms >> $(TEST_FAILURES)

# Run all tests (mover uses 5 stress iterations by default).
# Every suite runs even if an earlier one fails (their recipes use -@); a suite that
# crashes or fails an expect appends its name to $(TEST_FAILURES), and `make test`
# lists those and exits 1 at the end. Run serially (no -j): the reset goes first.
TEST_FAILURES := $(BINDIR)/test_failures.txt

test_reset_failures:
	@mkdir -p $(BINDIR) && rm -f $(TEST_FAILURES)

test: test_reset_failures test_layer_access test_nav_standalone test_nav_fuzz test_pathing test_mover test_steering test_jobs test_water test_groundwear test_fire test_temperature test_steam test_materials test_time test_time_specs test_high_speed test_trees test_terrain test_grid_audit test_floordirt test_mud test_seasons test_weather test_wind test_snow test_thunderstorm test_lighting test_workshop_linking test_hunger test_stacking test_containers test_inventory test_commands test_find test_action_queue test_money test_places test_sleep test_furniture test_balance test_soundsystem test_daw_file test_cross_z test_workshop_deconstruction test_tool_quality test_doors test_pipes test_links test_butchering test_hunting test_spoilage test_fog test_farming test_clothing test_thirst test_mud_cob test_reeds test_loop_closers test_namegen test_action_registry test_describe test_biome_presets test_trains test_widetrack test_tide test_mood test_rooms test_toilet test_notice test_explosion test_throwing test_support test_town
	@if [ -s $(TEST_FAILURES) ]; then echo; echo "FAILED test suites (crash or failed expect):"; sed "s/^/  /" $(TEST_FAILURES); exit 1; fi; echo; echo "All test suites passed."

# Full stress tests - mover tests use 20 iterations
test-full: $(TEST_UNITY_OBJ)
	$(CC) $(TCFLAGS) -DSTRESS_TEST_ITERATIONS=20 -o $(BINDIR)/test_mover $(test_mover_SRC) $(TEST_UNITY_OBJ) $(LDFLAGS)
	./$(BINDIR)/test_mover
	$(MAKE) test_pathing test_steering test_jobs test_water test_groundwear test_fire test_temperature test_steam test_time test_time_specs test_high_speed test_soundsystem

# Quick tests - skips mover tests entirely (~4s)
test-quick: test_pathing test_steering test_jobs test_water test_groundwear test_fire test_temperature test_steam test_materials test_time test_time_specs test_high_speed test_trees test_terrain test_grid_audit test_floordirt test_lighting test_soundsystem

# TAP output - machine-readable test results (no ANSI colors)
# Builds all tests first, then runs with --tap flag
test-tap: test
	@for t in $(BINDIR)/test_*; do \
		$$t --tap 2>/dev/null || true; \
	done

# Benchmark targets - link against precompiled test_unity.o
bench_jobs_SRC := tests/bench_jobs.c
bench_items_SRC := tests/bench_items.c
bench_rehaul_mini_SRC := tests/bench_rehaul_mini.c
bench_pathfinding_SRC := tests/bench_pathfinding.c
bench_astar_heap_SRC := tests/bench_astar_heap.c
bench_nav_terrains_SRC := tests/bench_nav_terrains.c
bench_nav_update_SRC := tests/bench_nav_update.c
bench_places_SRC := tests/bench_places.c

# Job system benchmark
bench_jobs: $(TEST_UNITY_OBJ)
	$(CC) $(CFLAGS) -o $(BINDIR)/$@ $(bench_jobs_SRC) $(TEST_UNITY_OBJ) $(LDFLAGS)
	./$(BINDIR)/bench_jobs

# Item system benchmark (pre-containers baseline)
bench_items: $(TEST_UNITY_OBJ)
	$(CC) $(CFLAGS) -o $(BINDIR)/$@ $(bench_items_SRC) $(TEST_UNITY_OBJ) $(LDFLAGS)
	./$(BINDIR)/bench_items

# Rehaul-only benchmark (fast, for filter change testing)
bench_rehaul_mini: $(TEST_UNITY_OBJ)
	$(CC) $(CFLAGS) -o $(BINDIR)/$@ $(bench_rehaul_mini_SRC) $(TEST_UNITY_OBJ) $(LDFLAGS)
	./$(BINDIR)/bench_rehaul_mini

# Pathfinding benchmark (A* and HPA* variable cost overhead)
bench_pathfinding: $(TEST_UNITY_OBJ)
	$(CC) $(CFLAGS) -o $(BINDIR)/$@ $(bench_pathfinding_SRC) $(TEST_UNITY_OBJ) $(LDFLAGS)
	./$(BINDIR)/bench_pathfinding

# Every scenario headless with --check: stuck movers, movers in walls, arrivals
# below baseline, scenario checks (ladders: single-file). Also proves the GAME
# builds (make test doesn't compile main.c / scenarios.c).
scenarios-check: path
	@./tools/scenarios_check.sh

# Every nav algorithm on every terrain generator, checked against A* (correctness + timings)
bench_nav_terrains: $(TEST_UNITY_OBJ)
	$(CC) $(CFLAGS) -o $(BINDIR)/$@ $(bench_nav_terrains_SRC) $(TEST_UNITY_OBJ) $(LDFLAGS)
	./$(BINDIR)/bench_nav_terrains

# Ownership and access (places.c): query cost by nesting depth, HomeOfGroup, food scan, VisitTick
bench_places: $(TEST_UNITY_OBJ)
	$(CC) $(CFLAGS) -o $(BINDIR)/$@ $(bench_places_SRC) $(TEST_UNITY_OBJ) $(LDFLAGS)
	./$(BINDIR)/bench_places

# Incremental HPA* graph update cost on 512x512x16 (+ incremental == full build check)
bench_nav_update: $(TEST_UNITY_OBJ)
	$(CC) $(CFLAGS) -o $(BINDIR)/$@ $(bench_nav_update_SRC) $(TEST_UNITY_OBJ) $(LDFLAGS)
	./$(BINDIR)/bench_nav_update

# A* linear-scan vs binary-heap A/B (docs/todo/pathfinding/astar-priority-queue-and-extraction.md)
# Regression guard: production RunAStar must match the reference heap A* costs.
bench_astar_heap: $(TEST_UNITY_OBJ)
	$(CC) $(CFLAGS) -o $(BINDIR)/$@ $(bench_astar_heap_SRC) $(TEST_UNITY_OBJ) $(LDFLAGS)
	./$(BINDIR)/bench_astar_heap

# Run all benchmarks
bench: bench_jobs bench_items bench_pathfinding bench_astar_heap bench_nav_terrains

# Aliases for convenience (make path, make steer, make crowd, make soundsystem-prototype)
path: $(BINDIR) $(BINDIR)/path
steer: $(BINDIR) $(BINDIR)/steer
crowd: $(BINDIR) $(BINDIR)/crowd
flow: $(BINDIR) $(BINDIR)/flow
$(BINDIR)/flow: experiments/flow/demo.c experiments/flow/flow_host.h nav/nav.c nav/nav.h
# 3D crowd spike: evacuating a 3-floor building (ladders + ramps)
flow3d: $(RAYLIB_LIB) | $(BINDIR)
	$(CC) $(CFLAGS) -o $(BINDIR)/flow3d experiments/flow/demo3d.c $(LDFLAGS)

# Same demo on a 512x512 map (town scenario by default) for large-world experiments
flow-big: $(RAYLIB_LIB) | $(BINDIR)
	$(CC) $(CFLAGS) -DMAP_W=512 -DMAP_H=512 -o $(BINDIR)/flow_big experiments/flow/demo.c $(LDFLAGS)
soundsystem-daw: $(BINDIR) $(BINDIR)/soundsystem-daw
daw-fast: $(SOUNDSYSTEM_HEADERS) $(RAYLIB_LIB) | $(BINDIR)
	$(CC) -std=c11 -O0 -g -I. -Ivendor -Wno-unused-function -Wno-unused-variable -o $(BINDIR)/soundsystem-daw $(soundsystem-daw_SRC) $(LDFLAGS)
jukebox-test: $(BINDIR) $(BINDIR)/jukebox-test
mechanisms: $(BINDIR) $(BINDIR)/mechanisms
sound-phrase-wav: $(BINDIR)
	$(CC) $(CFLAGS) -o $(BINDIR)/sound_phrase_wav $(sound_phrase_wav_SRC) -lm

# Aseprite CLI
ASEPRITE := /Applications/Aseprite/aseprite

# Export slices from Aseprite to individual PNGs
slices:
	rm -f assets/textures8x8/*.png
	$(ASEPRITE) -b assets/worksheet8x8.ase --save-as "assets/textures8x8/{slice}.png"

# Texture atlas generator
atlas_gen_SRC := tools/atlas_gen.c
atlas: slices $(RAYLIB_LIB) | $(BINDIR)
	$(CC) $(CFLAGS) -DGENERATE_16X16=$(GENERATE_16X16) -o $(BINDIR)/atlas_gen $(atlas_gen_SRC) $(LDFLAGS)
	./$(BINDIR)/atlas_gen

# Font embedder
font_embed_SRC := tools/font_embed.c
embed_font: $(BINDIR)
	$(CC) $(CFLAGS) -o $(BINDIR)/font_embed $(font_embed_SRC)
	./$(BINDIR)/font_embed assets/fonts/comic.fnt assets/fonts/comic_embedded.h EMBEDDED_FONT LoadEmbeddedFont
	./$(BINDIR)/font_embed assets/fonts/times-roman-bold.fnt assets/fonts/times_roman_embedded.h EMBEDDED_TIMES_ROMAN LoadEmbeddedTimesRomanFont

# SCW (Single Cycle Waveform) embedder for soundsystem
scw_embed_SRC := soundsystem/tools/scw_embed.c
scw_embed: $(BINDIR)
	$(CC) $(CFLAGS) -o $(BINDIR)/scw_embed $(scw_embed_SRC)
	./$(BINDIR)/scw_embed soundsystem/cycles > soundsystem/engines/scw_data.h
	@echo "Generated soundsystem/engines/scw_data.h"

# Preset dump (all presets → text file for midi_import.py)
preset-dump: $(BINDIR)
	$(CC) $(CFLAGS) -o $(BINDIR)/preset-dump soundsystem/tools/preset_dump.c -lm

# Headless preset audition tool (render + analyze presets)
preset-audition: $(BINDIR)
	$(CC) $(CFLAGS) -o $(BINDIR)/preset-audition soundsystem/tools/preset_audition.c -lm

# Headless .song renderer (DAW song → WAV)
# Large log buffer so --triggers captures entire songs without overflow
song-render: $(BINDIR)
	$(CC) $(CFLAGS) -DSEQ_SOUND_LOG_MAX=16384 -o $(BINDIR)/song-render soundsystem/tools/song_render.c -lm

# Dump trigger logs for all songs (baseline for regression testing)
song-baselines: song-render
	@soundsystem/tools/songs_baseline.sh

# Compare all songs against saved baselines
song-check: song-render
	@soundsystem/tools/songs_check.sh

# Chop-flip tool (bounce .song pattern → sliced WAVs)
chop-flip: $(BINDIR)
	$(CC) $(CFLAGS) -Wno-unused-function -Wno-unused-variable -o $(BINDIR)/chop-flip soundsystem/tools/chop_flip.c -lm

# Bridge song exporter (C songs → .song format)
bridge-export: $(BINDIR)
	$(CC) $(CFLAGS) -Wno-unused-function -Wno-unused-variable -o $(BINDIR)/bridge-export soundsystem/tools/bridge_export.c -lm

# Bridge song WAV renderer (C songs → WAV, bridge audio path)
bridge-render: $(BINDIR)
	$(CC) $(CFLAGS) -Wno-unused-function -Wno-unused-variable -o $(BINDIR)/bridge-render soundsystem/tools/bridge_render.c -lm

# Headless DAW renderer (full DAW logic, stubbed raylib)
daw-render: $(BINDIR)
	$(CC) $(CFLAGS) -Wno-unused-function -Wno-unused-variable -o $(BINDIR)/daw-render soundsystem/tools/daw_render.c -lm

# Embed all assets (atlas + fonts)
embed: atlas embed_font

# Build with 8x8 tiles
path8 $(BINDIR)/path8: $(RAYLIB_LIB)
	$(CC) $(CFLAGS) -DTILE_SIZE=8 -o $(BINDIR)/path8 $(path_SRC) $(LDFLAGS)

# Big maps: (path1024 is gone: the normal build handles maps up to 2048x2048, see MAX_GRID_WIDTH in grid.h)
# Measure: ./build/bin/path --headless --scenario world --set scenarioSize 2048 --ticks 1200 --profile

# Build with 16x16 tiles
path16 $(BINDIR)/path16: $(RAYLIB_LIB)
	$(CC) $(CFLAGS) -DTILE_SIZE=16 -o $(BINDIR)/path16 $(path_SRC) $(LDFLAGS)

# Build with soundsystem enabled
path-sound: $(RAYLIB_LIB)
	$(CC) $(CFLAGS) -DUSE_SOUNDSYSTEM -o $(BINDIR)/path_sound $(path_SRC) $(LDFLAGS)

# ---------------------------------------------------------------------------
# Windows cross-compile (requires: brew install mingw-w64)
# ---------------------------------------------------------------------------
WIN_CC      := x86_64-w64-mingw32-gcc
WIN_AR      := x86_64-w64-mingw32-ar
WIN_BINDIR  := build/win64
WIN_RAYLIB  := $(WIN_BINDIR)/libraylib.a
WIN_CFLAGS  := -std=c11 -O2 -I. -Ivendor -Wall -Wextra
WIN_RCFLAGS := -std=c11 -O2 -I$(RAYLIB_DIR) -I$(RAYLIB_DIR)/external/glfw/include \
               -DPLATFORM_DESKTOP -DGRAPHICS_API_OPENGL_33 \
               -Wno-unused-function -Wno-unused-variable -Wno-unused-parameter \
               -Wno-missing-field-initializers -Wno-implicit-fallthrough
WIN_LDFLAGS := -L$(WIN_BINDIR) -lraylib -lopengl32 -lgdi32 -lwinmm -lm -lpthread -static -mconsole -Wl,--stack,8388608
WIN_RAYLIB_SRCS := $(RAYLIB_DIR)/rcore.c $(RAYLIB_DIR)/rshapes.c $(RAYLIB_DIR)/rtextures.c \
                   $(RAYLIB_DIR)/rtext.c $(RAYLIB_DIR)/raudio.c $(RAYLIB_DIR)/utils.c $(RAYLIB_DIR)/rglfw.c
WIN_RAYLIB_OBJS := $(patsubst $(RAYLIB_DIR)/%.c,$(WIN_BINDIR)/raylib_%.o,$(WIN_RAYLIB_SRCS))

$(WIN_BINDIR):
	mkdir -p $(WIN_BINDIR)

$(WIN_BINDIR)/raylib_%.o: $(RAYLIB_DIR)/%.c | $(WIN_BINDIR)
	@$(WIN_CC) $(WIN_RCFLAGS) -c -o $@ $<

$(WIN_RAYLIB): $(WIN_RAYLIB_OBJS)
	@$(WIN_AR) rcs $@ $^
	@echo "Built $(WIN_RAYLIB)"

windows: $(WIN_RAYLIB)
	$(WIN_CC) $(WIN_CFLAGS) -o $(WIN_BINDIR)/path.exe $(path_SRC) $(WIN_LDFLAGS)
	@echo "Built $(WIN_BINDIR)/path.exe"

clean:
	rm -rf $(BINDIR) $(WIN_BINDIR)

clean-raylib:
	rm -rf $(RAYLIB_BUILDDIR)

clean-atlas:
	rm -f assets/atlas.h assets/atlas8x8.h assets/atlas8x8.png assets/atlas16x16.h assets/atlas16x16.png

# Fast build - no optimization, no sanitizers (~0.5s)
fast: $(RAYLIB_LIB) | $(BINDIR)
	$(CC) -std=c11 -O0  -fno-omit-frame-pointer  -g -I. -Ivendor -Wall -Wextra -o $(BINDIR)/path_fast $(path_SRC) $(LDFLAGS)
	ln -sfn path_fast $(BINDIR)/path

# tcc build: the game in ~0.3 s instead of ~3 s (./run tcc). For trying things out: tcc warns
# little and its code runs about as fast as -O0, so tests, scenarios-check and timing stay on
# clang (make path). tcc can't read Apple's object files, so it compiles all of the game and
# links against raylib as a shared library made once from libraylib.a. tinycc "mob" (the one
# that does Apple Silicon) is fetched once into build/tinycc at a fixed commit.
TCC_REPO     := https://github.com/TinyCC/tinycc.git
TCC_COMMIT   := b8f680a3b45325592c5c1270056ad6f0fb1f7e29
TCC_DIR      := build/tinycc
TCC          := $(TCC_DIR)/tcc
# Its own dir: in build/raylib, -lraylib would pick the .dylib over libraylib.a for every clang
# build too (they'd then fail to start: no rpath). That happened once (2026-12-04).
RAYLIB_DYLIB_DIR := build/raylib-dylib
RAYLIB_DYLIB := $(RAYLIB_DYLIB_DIR)/libraylib.dylib

$(TCC):
	@echo "Fetching and building tinycc ($(TCC_COMMIT)) into $(TCC_DIR) (once)"
	rm -rf $(TCC_DIR)
	git clone -q $(TCC_REPO) $(TCC_DIR)
	cd $(TCC_DIR) && git checkout -q $(TCC_COMMIT) && ./configure > /dev/null && $(MAKE) > /dev/null

$(RAYLIB_DYLIB): $(RAYLIB_LIB)
	mkdir -p $(RAYLIB_DYLIB_DIR)
	$(CC) -dynamiclib -o $@ -Wl,-all_load $(RAYLIB_LIB) -framework OpenGL -framework Cocoa -framework IOKit \
	      -framework CoreAudio -framework CoreVideo -framework CoreMIDI -install_name @rpath/libraylib.dylib

tcc: $(TCC) $(RAYLIB_DYLIB) | $(BINDIR)
	$(TCC) -B$(TCC_DIR) -I$(TCC_DIR)/include -I. -Ivendor -w -o $(BINDIR)/path_tcc $(path_SRC) \
	       -L$(RAYLIB_DYLIB_DIR) -lraylib -lm -lpthread

# Debug build - no optimization, debug symbols
debug: $(RAYLIB_LIB) | $(BINDIR)
	$(CC) -std=c11 -O0 -g -fno-omit-frame-pointer -I. -Ivendor -Wall -Wextra -o $(BINDIR)/path_debug $(path_SRC) $(LDFLAGS)

# AddressSanitizer build for memory debugging
asan: CFLAGS := -std=c11 -O1 -g -fsanitize=address -fno-omit-frame-pointer -I. -Ivendor -Wall -Wextra
asan: LDFLAGS += -fsanitize=address
asan: $(RAYLIB_LIB) | $(BINDIR)
	$(CC) $(CFLAGS) -o $(BINDIR)/path_asan $(path_SRC) $(LDFLAGS)

# Release build - max optimization, no debug symbols
release: $(RAYLIB_LIB) | $(BINDIR)
	$(CC) -std=c11 -O3 -DNDEBUG -I. -Ivendor -Wall -Wextra -o $(BINDIR)/path_release $(path_SRC) $(LDFLAGS)

# ---------------------------------------------------------------------------
# compile_commands.json for clangd (LSP code intelligence)
# ---------------------------------------------------------------------------
compile_commands.json: $(GAME_SOURCES)
	@python3 -c "\
	import json, glob, os; \
	d = os.getcwd(); \
	flags = '$(CFLAGS)'; \
	files = [f for f in sorted(glob.glob('src/**/*.c', recursive=True)) if 'unity.c' not in f]; \
	files += sorted(glob.glob('tests/test_*.c')); \
	files += sorted(glob.glob('soundsystem/**/*.c', recursive=True)); \
	files += sorted(glob.glob('nav/*.c')); \
	navflag = ' -Isrc/world'; \
	json.dump([{'directory': d, 'command': f'clang {flags}' + (navflag if f.startswith('nav/') else '') + f' -c -o /dev/null {f}', 'file': os.path.join(d, f)} for f in files], open('compile_commands.json','w'), indent=2); \
	print(f'compile_commands.json: {len(files)} entries')"

# ---------------------------------------------------------------------------
# Code navigation databases (ctags + cscope)
# ---------------------------------------------------------------------------
tags:
	ctags -R --languages=C --exclude=build --exclude=vendor src/ tests/

cscope:
	find $(CURDIR)/src/ $(CURDIR)/tests/ $(CURDIR)/soundsystem/ -name '*.c' -o -name '*.h' > build/cscope.files
	cd build && cscope -b -q -i cscope.files

# Rebuild both
nav: tags cscope
	@echo "Updated tags + cscope.out"

.PHONY: all clean tcc clean-raylib clean-atlas nav test test_pipes test_links test_inventory test_commands test_find test_action_queue test_money test_places test_reset_failures test_layer_access test_nav_standalone test_nav_fuzz test-tap test-legacy test-both daw-fast test_pathing test_mover test_steering test_jobs test_water test_groundwear test_fire test_temperature test_steam test_materials test_time test_time_specs test_high_speed test_soundsystem test_floordirt test_lighting test_weather test_wind test_hunger test_balance test_fog test_thirst test_mud_cob test_reeds test_loop_closers test_namegen test_action_registry test_describe test_biome_presets test_trains test_widetrack test_tide test_mood test_rooms test_toilet test_notice test_explosion test_throwing test_support test_town path steer crowd flow flow-big flow3d mechanisms sound-phrase-wav asan debug fast release slices atlas embed_font embed scw_embed chop-flip path8 path16 path-sound bench bench_jobs bench_items bench_pathfinding bench_astar_heap bench_nav_terrains bench_nav_update bench_places scenarios-check windows

# ---------------------------------------------------------------------------
# Web build (emscripten): make web -> build/web/index.html (+ .js, .wasm)
# Serve it: make web-serve, then open http://localhost:8080
# WebGL2 (GLES3): the same shaders as desktop, see src/render/glsl_version.h.
# Maps up to WEB_GRID x WEB_GRID (a browser page gets a few GB at most; the native
# 2048 limit needs far more). Pathfinding runs on one thread (no pthreads on the web
# without special server headers). The frame loop is unchanged: ASYNCIFY lets
# raylib's WindowShouldClose() hand control back to the browser each frame.
# ---------------------------------------------------------------------------
EMCC        ?= emcc
EMAR        ?= emar
WEB_GRID    ?= 512
WEB_DIR     := build/web
WEB_RL_DIR  := $(WEB_DIR)/raylib
WEB_RL_LIB  := $(WEB_RL_DIR)/libraylib.a
WEB_RL_SRCS := $(RAYLIB_DIR)/rcore.c $(RAYLIB_DIR)/rshapes.c $(RAYLIB_DIR)/rtextures.c \
               $(RAYLIB_DIR)/rtext.c $(RAYLIB_DIR)/raudio.c $(RAYLIB_DIR)/utils.c
WEB_RL_OBJS := $(patsubst $(RAYLIB_DIR)/%.c,$(WEB_RL_DIR)/%.o,$(WEB_RL_SRCS))
WEB_RL_CFLAGS := -std=gnu11 -O2 -I$(RAYLIB_DIR) -DPLATFORM_WEB -DGRAPHICS_API_OPENGL_ES3 -w
WEB_CFLAGS  := -std=gnu11 -O2 -I. -Ivendor -DPLATFORM_WEB \
               -DMAX_GRID_WIDTH=$(WEB_GRID) -DMAX_GRID_HEIGHT=$(WEB_GRID) -w
WEB_LDFLAGS := -sUSE_GLFW=3 -sMIN_WEBGL_VERSION=2 -sMAX_WEBGL_VERSION=2 -sFULL_ES3=1 -sASYNCIFY -sALLOW_MEMORY_GROWTH=1 -sINITIAL_MEMORY=536870912 \
               -sMAXIMUM_MEMORY=4294967296 -sSTACK_SIZE=16777216 -sFORCE_FILESYSTEM=1 \
               --shell-file web/shell.html

$(WEB_RL_DIR)/%.o: $(RAYLIB_DIR)/%.c $(RAYLIB_DIR)/platforms/rcore_web.c | $(WEB_RL_DIR)
	$(EMCC) $(WEB_RL_CFLAGS) -c -o $@ $<

$(WEB_RL_DIR):
	@mkdir -p $@

$(WEB_RL_LIB): $(WEB_RL_OBJS)
	$(EMAR) rcs $@ $^

$(WEB_DIR)/index.html: $(WEB_RL_LIB) $(GAME_SOURCES) web/shell.html
	$(EMCC) $(WEB_CFLAGS) -o $@ $(path_SRC) $(WEB_RL_LIB) $(WEB_LDFLAGS)

web: $(WEB_DIR)/index.html
	@ls -la $(WEB_DIR)/index.*

web-serve: web
	cd $(WEB_DIR) && python3 -m http.server 8080

.PHONY: web web-serve
