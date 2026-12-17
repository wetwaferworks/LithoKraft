# game: the game's generator files (assets/worldgen/*.json) are embedded as built-in fallbacks
# (generated header, rebuilt when a generator file changes).
set(LITHOKRAFT_WORLDGEN_DIR ${LithoKraft_SOURCE_DIR}/assets/worldgen)
file(GLOB LITHOLATTICE_WORLDGEN_FILES CONFIGURE_DEPENDS ${LITHOKRAFT_WORLDGEN_DIR}/*.json)
set(LITHOKRAFT_BUILTIN_WORLDGEN ${CMAKE_CURRENT_BINARY_DIR}/generated/builtin_worldgen.h)
add_custom_command(OUTPUT ${LITHOKRAFT_BUILTIN_WORLDGEN}
  COMMAND ${CMAKE_COMMAND} -DDIR=${LITHOKRAFT_WORLDGEN_DIR} "-DPATTERNS=*.json" -DOUT=${LITHOKRAFT_BUILTIN_WORLDGEN}
          -DSTRUCT=BuiltinWorldgenFile -DARRAY=kBuiltinWorldgenFiles -P ${LithoLattice_SOURCE_DIR}/cmake/embed_text_files.cmake
  DEPENDS ${LITHOLATTICE_WORLDGEN_FILES} ${LithoLattice_SOURCE_DIR}/cmake/embed_text_files.cmake
  COMMENT "Embedding built-in world generators")
# 2026-11-16 (S5 web): the web configure also writes this header up front, with the same script and
# arguments, so configure-only tooling (the compile_commands census) sees it. The build rule above still
# regenerates it. Native configure: unchanged.
if(LK_WEB)
  execute_process(COMMAND ${CMAKE_COMMAND} -DDIR=${LITHOKRAFT_WORLDGEN_DIR} "-DPATTERNS=*.json" -DOUT=${LITHOKRAFT_BUILTIN_WORLDGEN}
                          -DSTRUCT=BuiltinWorldgenFile -DARRAY=kBuiltinWorldgenFiles -P ${LithoLattice_SOURCE_DIR}/cmake/embed_text_files.cmake
                  RESULT_VARIABLE _lk_gen_rc)
  if(NOT _lk_gen_rc EQUAL 0)
    message(FATAL_ERROR "web configure: embedding built-in world generators failed (${_lk_gen_rc})")
  endif()
endif()

# 2026-10-16 (JD): release info for the F3 overlay / title bar (commit, version); "nogit" outside a repo.
execute_process(COMMAND git rev-parse --short HEAD WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
                OUTPUT_VARIABLE LK_GIT_COMMIT OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
if(NOT LK_GIT_COMMIT)
  set(LK_GIT_COMMIT "nogit")
endif()
add_library(lithokraft_game STATIC build_version.cpp game.cpp world_save.cpp item_drops.cpp chunk_streamer.cpp bench_stream.cpp FrameDumpHub.cpp FrameVideoEncoder.cpp FrameHashRecorder.cpp frame_hash_recorder_selftest.cpp L0NeighbourHold.cpp StreamFillTracker.cpp actions.cpp input_selftest.cpp dimensions.cpp wafer_biomes.cpp wafer_pulse.cpp structures.cpp controls_panel.cpp player.cpp resource_manager.cpp sound_director.cpp
            game_ui.cpp cWorldCatalog.cpp component_test_selftest.cpp cWorldPicker.cpp cBootScreen.cpp game_ui_selftest.cpp script_editor.cpp ui_input_bridge.cpp ui_script_bindings.cpp settings.cpp extensible_facet.cpp
            ui_facade.cpp ui_widgets.cpp ui_textedit.cpp ui_mod.cpp ui_theme.cpp
            settings_cvars.cpp game_commands.cpp world_query.cpp silica_biome.cpp
            etching.cpp lithography.cpp signing.cpp wiring_selftest.cpp
            screenshot.cpp fragment_gallery.cpp screenshot_selftest.cpp
            fragment_state.cpp fragment_selftest.cpp
            fragment_markdown.cpp fragment_markdown_selftest.cpp
            scout.cpp map_render.cpp scout_selftest.cpp
            mcp_player_control.cpp mcp_world_reader.cpp mcp_senses_adapter.cpp camera_controller.cpp
            NemoViewObjects.cpp NemoViewWindow.cpp
            ${LITHOKRAFT_BUILTIN_WORLDGEN})
target_include_directories(lithokraft_game PUBLIC include PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/generated)
target_link_libraries(lithokraft_game PUBLIC lithokraft_content litholattice_ai litholattice_sim litholattice_world litholattice_render litholattice_platform litholattice_script litholattice_audio litholattice_input litholattice_ui litholattice_console litholattice_core litholattice_entity litholattice_mcp litholattice_camera litholattice_projectile)
litholattice_module_options(lithokraft_game)

# IPlayer integration (player_adapter.{h,cpp}): engine player-system wiring
# (adapter, vitals/oxygen tick, stat persistence, MCP snapshot source).
target_sources(lithokraft_game PRIVATE player_adapter.cpp)
target_link_libraries(lithokraft_game PUBLIC litholattice_player)
target_link_libraries(lithokraft_game PUBLIC litholattice_crypto)  # FrameHashRecorder SHA-256

# 2026-10-31 (JD): Save World (tick-boundary snapshot + pool write) and in-process Load World.
target_sources(lithokraft_game PRIVATE cWorldSnapshot.cpp cAsyncSaver.cpp cWorldConfigBuilder.cpp cFolderPicker.cpp cWorldLoadSoak.cpp cWorldFileCheck.cpp cTickStabilityMeter.cpp)
if(WIN32)
  target_link_libraries(lithokraft_game PRIVATE ole32 shell32 uuid psapi)  # cFolderPicker: IFileOpenDialog
endif()

# Locomotion integration (player_locomotion.{h,cpp}): the local player's
# Entity body + engine LocomotionController, stepped per sim tick by Game.
# locomotion_selftest.cpp joins the app selftest.
target_sources(lithokraft_game PRIVATE player_locomotion.cpp locomotion_selftest.cpp)

# Sprite system integration (sprite_host.{h,cpp}): registry/system host,
# starter defs from every source kind (Litho Formula 2D images, Systerian
# glyph, pack icon, SVG text, animated strip), `sprite` console commands,
# per-frame quad conversion for the render sprite pass and the software
# (MCP vision) path. sprite_host_selftest.cpp joins the app selftest.
target_sources(lithokraft_game PRIVATE sprite_host.cpp sprite_host_selftest.cpp)
target_link_libraries(lithokraft_game PUBLIC litholattice_sprite litholattice_systerian litholattice_procgen)

# AiWorld production host (ai_host.{h,cpp}): Game-side ownership of the
# engine AiWorld (brief B6, 2026-10-13) â€” bind to the live dimension,
# ai.enabled gate, advance() driven from elapsed sim world ticks.
# ai_host_selftest.cpp joins the app selftest. litholattice_ai is already
# linked PUBLIC above.
target_sources(lithokraft_game PRIVATE ai_host.cpp ai_host_selftest.cpp)

# Deceitor mob (deceitor.{h,cpp}): game-owned behaviour for the first
# AiWorld mob content â€” barter / betrayal / failed-click / pack
# retaliation brains, liked-items + barter tables, director registry.
# deceitor_selftest.cpp joins the app selftest.
target_sources(lithokraft_game PRIVATE deceitor.cpp deceitor_selftest.cpp)

# Interchanges (interchange.{h,cpp}): basic Wafer settlements -- site
# lattice, pad/plaza/building stamping, population manifest data.
# interchange_selftest.cpp joins the app selftest.
target_sources(lithokraft_game PRIVATE interchange.cpp interchange_selftest.cpp)
target_compile_definitions(lithokraft_game PRIVATE LITHOKRAFT_COMMIT="${LK_GIT_COMMIT}")  # 2026-10-16 (JD) F3 release info
# 2026-12-17 (JD, web demo ruling): the public demo keeps its world selection screen, but the
# screen lists only the AC Flat world plus the player's own saved worlds; the other catalog
# worlds are debug worlds and come off the demo list. AC Flat is also the demo's default launch
# world (the LK_DEMO_WORLDS guard in src/app/main.cpp; the define reaches the app target through
# src/app/CMakeLists.txt). OFF by default, so native and bench builds keep the full catalog and
# the Default world; the web publish configures -DLITHOKRAFT_DEMO_WORLDS=ON.
option(LITHOKRAFT_DEMO_WORLDS "Demo worlds: the world picker lists only AC Flat plus saved worlds, and AC Flat is the default launch world" OFF)
if(LITHOKRAFT_DEMO_WORLDS)
  target_compile_definitions(lithokraft_game PRIVATE LK_DEMO_WORLDS=1)
endif()
target_include_directories(lithokraft_game PRIVATE ${LK_BUILD_COUNTER_HEADER_DIR})
add_dependencies(lithokraft_game lk_build_counter)  # bump before every game/exe build
