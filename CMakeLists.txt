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
add_library(zino STATIC ${ZINO_SRC} ${EMBED_CPP})
target_include_directories(zino PUBLIC engine)
target_include_directories(zino PRIVATE ${stb_SOURCE_DIR} ${cgltf_SOURCE_DIR})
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

  enable_testing()
  add_executable(zino_tests tests/engine_tests.cpp)
  target_link_libraries(zino_tests PRIVATE zino)
  add_test(NAME engine COMMAND zino_tests WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
endif()
