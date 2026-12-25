# Builds the shared Zilloscope logic: every component source except the ESPHome bindings (*_esphome.*), natively
# for the tests (tools/run_tests.py) and to WebAssembly for the simulator and the card mirrors (tools/build_wasm.py).
cmake_minimum_required(VERSION 3.20)
project(zilloscope CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# WebAssembly sized for the flash: the mirror module is embedded in the firmware (zilloscope_web mirror: true). Measured
# against -O3: 92 KB gzip down to 67 (Zillominee), 85 to 64 (Megazillo); a step 0.057 ms to 0.090 (Zillominee's aurora),
# a pause's catch-up spread over frames anyway (Mirror.render). After the build type's -O3, so it wins; for every
# target (the libraries are compiled once): the simulated device and the mirror stay built alike.
if(EMSCRIPTEN)
  add_compile_options(-Oz -flto)
  add_link_options(-Oz -flto)
endif()

# Warnings as errors in the Docker image and in CI (tools/run_tests.py turns it on there), where the compiler is the
# one pinned; on a machine of its own, a newer compiler's new warning stays a warning.
option(ZS_WERROR "Warnings of the repository's code as errors" OFF)
if(ZS_WERROR)
  set(ZS_WERROR_FLAG -Werror)
else()
  set(ZS_WERROR_FLAG "")
endif()

# AddressSanitizer and UndefinedBehaviorSanitizer on the native tests (tools/run_tests.py --sanitize, its own build
# folder): an overflow or an undefined shift fails the test that meets it. vptr needs RTTI, which the code is built
# without.
option(ZS_SANITIZE "Native tests with -fsanitize=address,undefined" OFF)
if(ZS_SANITIZE AND NOT EMSCRIPTEN)
  add_compile_options(-fsanitize=address,undefined -fno-sanitize=vptr -fno-sanitize-recover=undefined
                      -fno-omit-frame-pointer)
  add_link_options(-fsanitize=address,undefined)
endif()

file(GLOB ZS_LOGIC_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/components/*/*.cpp)
list(FILTER ZS_LOGIC_SOURCES EXCLUDE REGEX ".*_esphome\\.cpp$")

add_library(zs_logic STATIC ${ZS_LOGIC_SOURCES})
# No fused multiply-add: the device, the simulator and the mirrors must compute the same floats.
target_compile_options(zs_logic PRIVATE -Wall -Wextra -Wno-unused-parameter ${ZS_WERROR_FLAG} -fno-exceptions -fno-rtti
                                         -ffp-contract=off)

# Components of the projects (projects/*/esphome/components/) and of the test project (tests/esphome/components/),
# built against the core. ESPHome puts every component
# side by side, so they include the core as "../zilloscope/..."; the include directory below resolves the same paths
# in the repository.
file(GLOB ZS_PROJECT_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/projects/*/esphome/components/*/*.cpp
     ${CMAKE_CURRENT_SOURCE_DIR}/tests/esphome/components/*/*.cpp)
list(FILTER ZS_PROJECT_SOURCES EXCLUDE REGEX ".*_esphome\\.cpp$")
if(ZS_PROJECT_SOURCES)
  add_library(zs_projects STATIC ${ZS_PROJECT_SOURCES})
  target_include_directories(zs_projects PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/components/zilloscope)
  target_link_libraries(zs_projects PUBLIC zs_logic)
  target_compile_options(zs_projects PRIVATE -Wall -Wextra -Wno-unused-parameter ${ZS_WERROR_FLAG} -fno-exceptions -fno-rtti
                                             -ffp-contract=off)
endif()

if(NOT EMSCRIPTEN)
  # Native tests of the shared code (tools/run_tests.py).
  foreach(test e131 controller stream_mode zillominee_effects live_effects web_protocol home_feature live_feature setup_feature
               motion_setup mic_setup light_setup rtc_setup speaker_setup sd_setup
               storage_feature file_image_store settings_store paint paint_mode gfx brick_game rock_game life plumber_level shooter_raid train_ride bombers_round screensavers marble_run fireworks_show racer_stage gold_runner lightbikes_round speedster_run blocks_game demons_game tiny_racers muncher_level warp_ludicrous artillery_battle crossing_round dungeon_plan storm vu_meter demo_chapters rescue_cave koi_pond orrery getaway_job fretboard war_room ducks beach llamas contracts tiles media flights image_decoder)
    add_executable(zs_${test}_test tests/${test}_test.cpp)
    target_link_libraries(zs_${test}_test PRIVATE zs_projects zs_logic)
    target_include_directories(zs_${test}_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/tests)
    # Without RTTI, as the libraries: a test may then derive from a core class whose type information they do not emit
    target_compile_options(zs_${test}_test PRIVATE -Wall -Wextra -Wno-unused-parameter ${ZS_WERROR_FLAG} -ffp-contract=off
                           -fno-rtti)
  endforeach()
  # Each with its arguments: the list tools/run_tests.py runs (it reads it with ctest --show-only=json-v1).
  enable_testing()
  set(ZS_TESTS ${CMAKE_CURRENT_SOURCE_DIR}/tests)
  set(ZS_CHANNEL ${ZS_TESTS}/web-channel/vectors.txt)  # the web channel's shared messages
  add_test(NAME e131 COMMAND zs_e131_test ${ZS_TESTS}/e131-arbitration ${ZS_TESTS}/e131-packets/packets.txt)
  add_test(NAME controller COMMAND zs_controller_test)
  add_test(NAME stream_mode COMMAND zs_stream_mode_test)
  add_test(NAME zillominee_effects COMMAND zs_zillominee_effects_test)
  add_test(NAME live_effects COMMAND zs_live_effects_test)
  add_test(NAME web_protocol COMMAND zs_web_protocol_test ${ZS_CHANNEL})
  add_test(NAME home_feature COMMAND zs_home_feature_test ${ZS_CHANNEL})
  add_test(NAME live_feature COMMAND zs_live_feature_test ${ZS_CHANNEL})
  add_test(NAME setup_feature COMMAND zs_setup_feature_test ${ZS_CHANNEL})
  add_test(NAME storage_feature COMMAND zs_storage_feature_test ${ZS_CHANNEL})
  add_test(NAME file_image_store COMMAND zs_file_image_store_test)
  add_test(NAME settings_store COMMAND zs_settings_store_test)
  add_test(NAME motion_setup COMMAND zs_motion_setup_test)
  add_test(NAME mic_setup COMMAND zs_mic_setup_test)
  add_test(NAME light_setup COMMAND zs_light_setup_test)
  add_test(NAME rtc_setup COMMAND zs_rtc_setup_test)
  add_test(NAME speaker_setup COMMAND zs_speaker_setup_test)
  add_test(NAME sd_setup COMMAND zs_sd_setup_test)
  add_test(NAME paint COMMAND zs_paint_test ${ZS_TESTS}/paint/vectors.txt)
  add_test(NAME paint_mode COMMAND zs_paint_mode_test ${ZS_CHANNEL})
  add_test(NAME gfx COMMAND zs_gfx_test)
  add_test(NAME brick_game COMMAND zs_brick_game_test)
  add_test(NAME rock_game COMMAND zs_rock_game_test)
  add_test(NAME life COMMAND zs_life_test)
  add_test(NAME plumber_level COMMAND zs_plumber_level_test)
  add_test(NAME shooter_raid COMMAND zs_shooter_raid_test)
  add_test(NAME train_ride COMMAND zs_train_ride_test)
  add_test(NAME bombers_round COMMAND zs_bombers_round_test)
  add_test(NAME screensavers COMMAND zs_screensavers_test)
  add_test(NAME marble_run COMMAND zs_marble_run_test)
  add_test(NAME fireworks_show COMMAND zs_fireworks_show_test)
  add_test(NAME racer_stage COMMAND zs_racer_stage_test)
  add_test(NAME gold_runner COMMAND zs_gold_runner_test)
  add_test(NAME lightbikes_round COMMAND zs_lightbikes_round_test)
  add_test(NAME speedster_run COMMAND zs_speedster_run_test)
  add_test(NAME blocks_game COMMAND zs_blocks_game_test)
  add_test(NAME demons_game COMMAND zs_demons_game_test)
  add_test(NAME tiny_racers COMMAND zs_tiny_racers_test)
  add_test(NAME muncher_level COMMAND zs_muncher_level_test)
  add_test(NAME warp_ludicrous COMMAND zs_warp_ludicrous_test)
  add_test(NAME artillery_battle COMMAND zs_artillery_battle_test)
  add_test(NAME crossing_round COMMAND zs_crossing_round_test)
  add_test(NAME dungeon_plan COMMAND zs_dungeon_plan_test)
  add_test(NAME storm COMMAND zs_storm_test)
  add_test(NAME vu_meter COMMAND zs_vu_meter_test)
  add_test(NAME demo_chapters COMMAND zs_demo_chapters_test)
  add_test(NAME rescue_cave COMMAND zs_rescue_cave_test)
  add_test(NAME koi_pond COMMAND zs_koi_pond_test)
  add_test(NAME orrery COMMAND zs_orrery_test)
  add_test(NAME getaway_job COMMAND zs_getaway_job_test)
  add_test(NAME fretboard COMMAND zs_fretboard_test)
  add_test(NAME war_room COMMAND zs_war_room_test)
  add_test(NAME ducks COMMAND zs_ducks_test)
  add_test(NAME beach COMMAND zs_beach_test)
  add_test(NAME llamas COMMAND zs_llamas_test)
  add_test(NAME tiles COMMAND zs_tiles_test)
  add_test(NAME media COMMAND zs_media_test)
  add_test(NAME flights COMMAND zs_flights_test)
  add_test(NAME image_decoder COMMAND zs_image_decoder_test ${ZS_TESTS})
  add_test(NAME contracts COMMAND zs_contracts_test ${ZS_TESTS})  # the core's shared vectors
  # The pixel witnesses (tests/witness_test.cpp), one per configuration that tools/run_tests.py generates into
  # build/witness/<name>/<project>/: zs_<name>_witness_test, and zs_<name>_join_test.
  file(GLOB ZS_WITNESS_CONFIGS CONFIGURE_DEPENDS ${CMAKE_CURRENT_BINARY_DIR}/../witness/*/*/zilloscope_config.h)
  foreach(config ${ZS_WITNESS_CONFIGS})
    get_filename_component(config_dir ${config} DIRECTORY)
    get_filename_component(name_dir ${config_dir} DIRECTORY)
    get_filename_component(name ${name_dir} NAME)
    add_executable(zs_${name}_witness_test tests/witness_test.cpp)
    target_link_libraries(zs_${name}_witness_test PRIVATE zs_projects zs_logic)
    target_include_directories(zs_${name}_witness_test PRIVATE ${config_dir} ${CMAKE_CURRENT_SOURCE_DIR}/components
                                                               ${CMAKE_CURRENT_SOURCE_DIR}/tests)
    target_compile_options(zs_${name}_witness_test PRIVATE -Wall -Wextra -Wno-unused-parameter ${ZS_WERROR_FLAG} -ffp-contract=off)
    # A mirror joining each effect of the configuration long after its start (tests/join_test.cpp).
    add_executable(zs_${name}_join_test tests/join_test.cpp)
    target_link_libraries(zs_${name}_join_test PRIVATE zs_projects zs_logic)
    target_include_directories(zs_${name}_join_test PRIVATE ${config_dir} ${CMAKE_CURRENT_SOURCE_DIR}/components)
    target_compile_options(zs_${name}_join_test PRIVATE -Wall -Wextra -Wno-unused-parameter ${ZS_WERROR_FLAG} -ffp-contract=off)
  endforeach()
endif()

if(EMSCRIPTEN)
  # The core's contracts in WebAssembly (tests/contracts_test.cpp), run by Node with the host's files
  # (tools/run_tests.py): Emscripten's compiler must give what the device's does.
  add_executable(zs_contracts_test tests/contracts_test.cpp)
  target_link_libraries(zs_contracts_test PRIVATE zs_logic)
  target_compile_options(zs_contracts_test PRIVATE -Wall -ffp-contract=off)
  target_link_options(zs_contracts_test PRIVATE -sENVIRONMENT=node -sNODERAWFS=1 -sEXIT_RUNTIME=1)

  # For every project whose configuration was generated (tools/gen_config.py, run by tools/build_wasm.py): its
  # simulated device for the Node server (<project>_sim.mjs) and its mirror for browsers (<project>_web.mjs).
  file(GLOB ZS_API_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/sim/api/*.cpp)
  file(GLOB ZS_GENERATED CONFIGURE_DEPENDS ${CMAKE_CURRENT_BINARY_DIR}/../generated/*/zilloscope_config.h)
  foreach(config ${ZS_GENERATED})
    get_filename_component(generated_dir ${config} DIRECTORY)
    get_filename_component(project ${generated_dir} NAME)

    add_executable(${project}_sim sim/port/sim.cpp sim/port/crypto.cpp ${ZS_API_SOURCES})
    add_executable(${project}_web sim/mirror/mirror.cpp)
    foreach(target ${project}_sim ${project}_web)
      target_include_directories(${target} PRIVATE ${generated_dir} ${CMAKE_CURRENT_SOURCE_DIR}/components)
      target_link_libraries(${target} PRIVATE zs_projects zs_logic)
      target_compile_options(${target} PRIVATE -Wall -fno-exceptions -fno-rtti -ffp-contract=off)
      set_target_properties(${target} PROPERTIES SUFFIX ".mjs")
    endforeach()
    # Fixed memory, no growth: an overflow must show up here, not on the device.
    target_link_options(${project}_sim PRIVATE
      --no-entry
      -sMODULARIZE=1
      -sEXPORT_ES6=1
      -sENVIRONMENT=node
      -sNODERAWFS=1  # the host's files: the images kept on the display (zilloscope_web/file_image_store.h)
      -sALLOW_MEMORY_GROWTH=0
      -sINITIAL_MEMORY=8388608
      -sSTACK_SIZE=65536
      -sSTACK_OVERFLOW_CHECK=1
      "-sEXPORTED_FUNCTIONS=['_malloc','_free']"
      "-sEXPORTED_RUNTIME_METHODS=['ccall','UTF8ToString','HEAPU8']"
    )
    # Browser mirror: one self-contained ES module (WebAssembly inlined), loaded by the page and the HA card. 2 MB,
    # one instance per card: measured after every mode and effect, Zillominee uses 108 KB, Megazillo 273 KB.
    target_link_options(${project}_web PRIVATE
      --no-entry
      -sMODULARIZE=1
      -sEXPORT_ES6=1
      -sENVIRONMENT=web
      -sSINGLE_FILE=1
      -sFILESYSTEM=0
      -sALLOW_MEMORY_GROWTH=0
      -sINITIAL_MEMORY=2097152
      -sSTACK_SIZE=65536
      "-sEXPORTED_FUNCTIONS=['_malloc','_free']"
      "-sEXPORTED_RUNTIME_METHODS=['ccall','HEAPU8']"
    )
  endforeach()
endif()
