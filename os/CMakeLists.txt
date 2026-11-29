cmake_minimum_required(VERSION 3.16)
project(inkos C)

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_EXTENSIONS ON) # POSIX file APIs and inline asm for the font packs
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

# Font packs to link in, as "<scale>_<bits>". The shell picks one at run time
# from the panel's dpi, so a multi-device image carries several.
set(INK_FONT_PACKS "75_1;100_1;150_1;150_2;200_2" CACHE STRING "Font packs to embed")
option(INK_BUILD_SIM "Build the desktop simulator" ON)
option(INK_BUILD_LINUX "Build the Linux device port" ON)
option(INK_BUILD_TESTS "Build the tests" ON)

add_compile_options(-Wall -Wextra -Wshadow -Wno-unused-parameter)

file(GLOB INK_CORE_SOURCES core/src/*.c)
add_library(inkcore STATIC ${INK_CORE_SOURCES})
target_include_directories(inkcore PUBLIC core/include)
target_compile_definitions(inkcore PRIVATE INK_FONT_DIR="${CMAKE_CURRENT_SOURCE_DIR}/core/fonts")
foreach(pack ${INK_FONT_PACKS})
  target_compile_definitions(inkcore PRIVATE INK_PACK_${pack})
  string(REPLACE "_" "-" file ${pack})
  set_property(SOURCE core/src/font_packs.c APPEND PROPERTY OBJECT_DEPENDS
               ${CMAKE_CURRENT_SOURCE_DIR}/core/fonts/folio-${file}.inkfont)
endforeach()

file(GLOB INK_EPD_SOURCES drivers/epd/*.c)
add_library(inkepd STATIC ${INK_EPD_SOURCES})
target_include_directories(inkepd PUBLIC drivers/epd)
target_link_libraries(inkepd PUBLIC inkcore)

if(INK_BUILD_SIM)
  add_executable(inkos-sim ports/sim/sim.c ports/sim/png.c)
  target_link_libraries(inkos-sim inkcore)
  find_package(SDL2 QUIET)
  if(SDL2_FOUND)
    target_compile_definitions(inkos-sim PRIVATE INK_SIM_SDL)
    target_include_directories(inkos-sim PRIVATE ${SDL2_INCLUDE_DIRS})
    target_link_libraries(inkos-sim ${SDL2_LIBRARIES})
  endif()
endif()

if(INK_BUILD_LINUX AND CMAKE_SYSTEM_NAME STREQUAL "Linux")
  file(GLOB INK_LINUX_SOURCES ports/linux/*.c)
  add_executable(inkos ${INK_LINUX_SOURCES})
  target_link_libraries(inkos inkcore inkepd)
  install(TARGETS inkos RUNTIME DESTINATION bin)
endif()

if(INK_BUILD_TESTS)
  enable_testing()
  add_executable(inkos-tests tests/tests.c ports/sim/png.c)
  target_include_directories(inkos-tests PRIVATE ports/sim)
  target_link_libraries(inkos-tests inkcore inkepd)
  add_test(NAME core COMMAND inkos-tests ${CMAKE_CURRENT_SOURCE_DIR}/tests)
endif()
