cmake_minimum_required(VERSION 3.24)
project(ZinoEngine CXX C)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()
find_program(CCACHE ccache)
if(CCACHE)
  set(CMAKE_CXX_COMPILER_LAUNCHER ${CCACHE})
  set(CMAKE_C_COMPILER_LAUNCHER ${CCACHE})
endif()

if(EMSCRIPTEN)
  add_compile_options(-msimd128 -fexceptions)
  add_link_options(-fexceptions)
endif()

include(cmake/deps.cmake)

# ---- embedded shaders and font ----
file(GLOB ZINO_SHADERS CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/engine/shaders/*.glsl)
set(ZINO_BINARIES ${CMAKE_SOURCE_DIR}/engine/assets/Rubik.ttf)
set(EMBED_CPP ${CMAKE_BINARY_DIR}/embedded.cpp)
add_custom_command(OUTPUT ${EMBED_CPP}
  COMMAND ${CMAKE_COMMAND} "-DOUT=${EMBED_CPP}" "-DSHADERS=${ZINO_SHADERS}" "-DBINARIES=${ZINO_BINARIES}" -P ${CMAKE_SOURCE_DIR}/cmake/embed.cmake
  DEPENDS ${ZINO_SHADERS} ${ZINO_BINARIES} ${CMAKE_SOURCE_DIR}/cmake/embed.cmake VERBATIM)

# ---- the engine ----
file(GLOB ZINO_SRC CONFIGURE_DEPENDS
  engine/core/*.cpp engine/gfx/*.cpp engine/render/*.cpp engine/physics/*.cpp
  engine/script/*.cpp engine/scene/*.cpp engine/runtime/*.cpp engine/audio/*.cpp)
set(MESHOPT_SRC simplifier vcacheoptimizer allocator vfetchoptimizer vertexcodec indexcodec vertexfilter)
list(TRANSFORM MESHOPT_SRC REPLACE "(.+)" "${meshopt_SOURCE_DIR}/src/\\1.cpp")
add_library(zino STATIC ${ZINO_SRC} ${EMBED_CPP} ${MESHOPT_SRC})
target_include_directories(zino PUBLIC engine)
target_include_directories(zino PRIVATE ${stb_SOURCE_DIR} ${cgltf_SOURCE_DIR} ${meshopt_SOURCE_DIR}/src)
if(NOT EMSCRIPTEN)
  target_include_directories(zino PUBLIC ${glfw_SOURCE_DIR}/deps)  # GLFW ships the GL loader header
endif()
target_link_libraries(zino PUBLIC Jolt)
if(NOT MSVC)
  target_compile_options(zino PRIVATE -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers)
endif()

if(EMSCRIPTEN)
  # ---- WebAssembly module used by the Studio and by exported web games ----
  add_executable(zino_web engine/platform/web_main.cpp)
  target_link_libraries(zino_web PRIVATE zino)
  set_target_properties(zino_web PROPERTIES OUTPUT_NAME zino SUFFIX .js
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_SOURCE_DIR}/studio/public/engine)
  target_link_options(zino_web PRIVATE
    -sMODULARIZE=1 -sEXPORT_NAME=createZino -sENVIRONMENT=web -sALLOW_MEMORY_GROWTH=1
    -sINITIAL_MEMORY=134217728 -sSTACK_SIZE=2097152
    -sMIN_WEBGL_VERSION=2 -sMAX_WEBGL_VERSION=2 -sFILESYSTEM=0
    -sEXPORTED_RUNTIME_METHODS=HEAPU8,HEAPF32,UTF8ToString,stringToNewUTF8
    -sEXPORTED_FUNCTIONS=_malloc,_free)
else()
  # ---- desktop player ----
  add_executable(zino_player engine/platform/native_main.cpp)
  target_include_directories(zino_player PRIVATE ${miniaudio_SOURCE_DIR} ${stb_SOURCE_DIR})
  target_link_libraries(zino_player PRIVATE zino glfw)
  if(WIN32)  # the shell of exported .exe files: no console, no extra DLLs, an icon and a name the Studio fills in
    set(ico ${CMAKE_BINARY_DIR}/shell.ico)
    execute_process(COMMAND python3 ${CMAKE_SOURCE_DIR}/tools/shell_icon.py ${ico} COMMAND_ERROR_IS_FATAL ANY)
    configure_file(engine/platform/windows.rc.in ${CMAKE_BINARY_DIR}/windows.rc @ONLY)
    target_sources(zino_player PRIVATE ${CMAKE_BINARY_DIR}/windows.rc)
    target_link_libraries(zino_player PRIVATE winhttp)
    target_link_options(zino_player PRIVATE -mwindows -static -s)
  endif()

  # ---- Zino Studio for PC: the engine, the editor's pages and a window in one program ----
  # tools/studio_pack.mjs puts the pages behind it; while developing, run it with --pages studio/dist
  if(WIN32 OR CMAKE_SYSTEM_NAME STREQUAL "Linux")
    add_executable(zino_studio engine/studio/main.cpp engine/studio/server.cpp engine/studio/engine.cpp engine/studio/files.cpp engine/studio/player.cpp
      engine/studio/$<IF:$<BOOL:${WIN32}>,window_windows.cpp,window_linux.cpp>)
    target_include_directories(zino_studio PRIVATE ${miniaudio_SOURCE_DIR} ${stb_SOURCE_DIR})
    target_link_libraries(zino_studio PRIVATE zino glfw)
    if(WIN32)
      FetchContent_MakeAvailable(webview2)
      execute_process(COMMAND python3 ${CMAKE_SOURCE_DIR}/tools/studio_icon.py ${CMAKE_SOURCE_DIR}/studio/public/icon-512.png ${CMAKE_BINARY_DIR}/studio.ico COMMAND_ERROR_IS_FATAL ANY)
      configure_file(engine/studio/studio.rc.in ${CMAKE_BINARY_DIR}/studio.rc @ONLY)
      target_sources(zino_studio PRIVATE ${CMAKE_BINARY_DIR}/studio.rc)
      target_include_directories(zino_studio PRIVATE engine/studio/compat ${webview2_SOURCE_DIR}/build/native/include)
      target_link_libraries(zino_studio PRIVATE winhttp ws2_32 dwmapi comdlg32 ole32 uuid)
      target_link_options(zino_studio PRIVATE -mwindows -static -s)
      configure_file(${webview2_SOURCE_DIR}/runtimes/win-x64/native/WebView2Loader.dll ${CMAKE_BINARY_DIR}/WebView2Loader.dll COPYONLY)
    endif()
  endif()

  # ---- scripts compiled to machine code ----
  # zino_native(target project.zino) turns a project's scripts into C++ and builds a player around them.
  function(zino_native target project)
    set(gen ${CMAKE_BINARY_DIR}/${target}_gen)
    file(MAKE_DIRECTORY ${gen})
    add_custom_command(OUTPUT ${gen}/zino.h COMMAND zino_player --header > ${gen}/zino.h DEPENDS zino_player)
    add_custom_command(OUTPUT ${gen}/scripts.cpp COMMAND zino_player --native ${project} > ${gen}/scripts.cpp DEPENDS zino_player ${project})
    add_executable(${target} engine/platform/native_main.cpp ${gen}/scripts.cpp ${gen}/zino.h)
    target_include_directories(${target} PRIVATE ${gen} ${miniaudio_SOURCE_DIR} ${stb_SOURCE_DIR})
    target_link_libraries(${target} PRIVATE zino glfw)
  endfunction()
  set(ZINO_GAME "" CACHE FILEPATH "A .zino project whose scripts should be compiled natively into zino_game")
  if(ZINO_GAME)
    zino_native(zino_game ${ZINO_GAME})
  endif()

  # ---- tests ----
  enable_testing()
  add_executable(zino_tests tests/engine_tests.cpp)
  target_link_libraries(zino_tests PRIVATE zino)
  foreach(t math json shapes messages scripts physics player car world animation rays audio samples roads rush rush_keys feel recording challenge touch screens)
    add_test(NAME ${t} COMMAND zino_tests --only ${t} WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
  endforeach()
  # the same script, interpreted and compiled by this C++ compiler, has to print the same text
  set(gen ${CMAKE_BINARY_DIR}/language_gen)
  file(MAKE_DIRECTORY ${gen})
  set(lang ${CMAKE_SOURCE_DIR}/tests/scripts/language.cpp)
  add_custom_command(OUTPUT ${gen}/zino.h COMMAND zino_tests --emit-header > ${gen}/zino.h DEPENDS zino_tests)
  add_custom_command(OUTPUT ${gen}/scripts.cpp COMMAND zino_tests --emit-native ${lang} > ${gen}/scripts.cpp DEPENDS zino_tests ${lang})
  add_executable(zino_tests_native tests/engine_tests.cpp ${gen}/scripts.cpp ${gen}/zino.h)
  target_include_directories(zino_tests_native PRIVATE ${gen})
  target_link_libraries(zino_tests_native PRIVATE zino)
  # every sample game's scripts are real C++ too
  file(GLOB ZINO_GAMES CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/games/*.zino)
  foreach(game ${ZINO_GAMES})
    get_filename_component(n ${game} NAME_WE)
    add_custom_command(OUTPUT ${gen}/game_${n}.cpp COMMAND zino_player --native ${game} > ${gen}/game_${n}.cpp DEPENDS zino_player ${game} ${gen}/zino.h)
    list(APPEND GAME_CPP ${gen}/game_${n}.cpp)
  endforeach()
  add_library(zino_games_native OBJECT ${GAME_CPP})
  target_include_directories(zino_games_native PRIVATE ${gen})
  target_link_libraries(zino_games_native PRIVATE zino)
  add_test(NAME native_scripts_match COMMAND ${CMAKE_COMMAND} -DVM=$<TARGET_FILE:zino_tests> -DNATIVE=$<TARGET_FILE:zino_tests_native> -DSCRIPT=${lang} -P ${CMAKE_SOURCE_DIR}/tests/same_output.cmake)
endif()
