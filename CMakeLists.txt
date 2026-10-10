cmake_minimum_required(VERSION 3.16)
project(BlipBlopPSP LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS ON)

option(PSP "Build a PSP EBOOT.PBP using PSPSDK" OFF)
option(BLIPBLOP_WITH_AUDIO "Enable SDL_mixer-backed legacy FMOD compatibility layer" ON)

# The supplied source tree is a SDL2 rewrite of the original DirectDraw game.
# Keep its original translation units together: several globals cross-reference
# one another and the old project did not maintain a reliable source manifest.
file(GLOB GAME_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/menus/*.cpp"
)
add_executable(BlipBlop ${GAME_SOURCES})
target_include_directories(BlipBlop PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")

find_package(PkgConfig REQUIRED)
pkg_check_modules(SDL2 REQUIRED sdl2)
target_include_directories(BlipBlop PRIVATE ${SDL2_INCLUDE_DIRS})
target_compile_options(BlipBlop PRIVATE ${SDL2_CFLAGS_OTHER})
target_link_directories(BlipBlop PRIVATE ${SDL2_LIBRARY_DIRS})
target_link_libraries(BlipBlop PRIVATE ${SDL2_LIBRARIES})

if(BLIPBLOP_WITH_AUDIO)
    pkg_check_modules(SDL2_MIXER REQUIRED SDL2_mixer)
    target_include_directories(BlipBlop PRIVATE ${SDL2_MIXER_INCLUDE_DIRS})
    target_compile_options(BlipBlop PRIVATE ${SDL2_MIXER_CFLAGS_OTHER})
    target_link_directories(BlipBlop PRIVATE ${SDL2_MIXER_LIBRARY_DIRS})
    target_link_libraries(BlipBlop PRIVATE ${SDL2_MIXER_LIBRARIES})
    target_compile_definitions(BlipBlop PRIVATE BLIPBLOP_HAVE_SDL_MIXER=1)
endif()

if(PSP)
    # PSPSDK's CMake toolchain provides create_pbp_file().
    if(NOT COMMAND create_pbp_file)
        message(FATAL_ERROR "PSP build requested but PSPSDK CMake helpers are not loaded. Configure with the PSPSDK toolchain.")
    endif()
    target_compile_definitions(BlipBlop PRIVATE BLIPBLOP_PSP=1)
    target_compile_options(BlipBlop PRIVATE -O2 -G0 -Wall)
    create_pbp_file(
        TARGET BlipBlop
        TITLE "Blip'n Blop"
        VERSION 01.00
    )
endif()

install(TARGETS BlipBlop RUNTIME DESTINATION .)
