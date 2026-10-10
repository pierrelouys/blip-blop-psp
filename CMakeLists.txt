cmake_minimum_required(VERSION 3.16)

project(BlipBlopPSP LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Support both the PSP port's repository root and the original source-folder
# entry point (Blip_n_Blop_3/CMakeLists.txt), which some CI scripts expect.
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/blip_n_blop_3.cpp")
    set(GAME_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
elseif(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../blip_n_blop_3.cpp")
    get_filename_component(GAME_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/.." ABSOLUTE)
else()
    message(FATAL_ERROR "Could not locate blip_n_blop_3.cpp relative to ${CMAKE_CURRENT_SOURCE_DIR}")
endif()

# The original game is software-rendered into a 640x480 SDL_Surface. The PSP
# display path scales that surface to a PSP-sized RGB565 presentation surface.
file(GLOB GAME_SOURCES CONFIGURE_DEPENDS
    "${GAME_SOURCE_DIR}/*.cpp"
    "${GAME_SOURCE_DIR}/menus/*.cpp"
)

find_package(PkgConfig REQUIRED)
pkg_search_module(SDL2 REQUIRED sdl2)
pkg_search_module(SDL2_MIXER REQUIRED SDL2_mixer)

add_executable(blipblop ${GAME_SOURCES})
target_include_directories(blipblop PRIVATE
    "${GAME_SOURCE_DIR}"
    "${GAME_SOURCE_DIR}/menus"
    ${SDL2_INCLUDE_DIRS}
    ${SDL2_MIXER_INCLUDE_DIRS}
)
target_link_libraries(blipblop PRIVATE
    ${SDL2_LIBRARIES}
    ${SDL2_MIXER_LIBRARIES}
)
target_compile_options(blipblop PRIVATE
    $<$<CONFIG:Release>:-O2>
)

if(PSP)
    # PSPDEV's toolchain imports CreatePBP.cmake and defines create_pbp_file.
    set(PSP_PACKAGE_DIR "${CMAKE_BINARY_DIR}/PSP/GAME/BLIPBLOP")
    file(MAKE_DIRECTORY "${PSP_PACKAGE_DIR}")

    create_pbp_file(
        TARGET blipblop
        TITLE "Blip'n Blop PSP"
        VERSION 01.00
        ICON_PATH "${GAME_SOURCE_DIR}/assets/ICON0.png"
        OUTPUT_DIR "${PSP_PACKAGE_DIR}"
    )

    if(NOT EXISTS "${GAME_SOURCE_DIR}/data/uk.dat" AND
       NOT EXISTS "${GAME_SOURCE_DIR}/data/fr.dat")
        message(WARNING "Original Blip'n Blop data assets are missing. The EBOOT will build, but the game will not start until the original data/ files are copied in.")
    endif()

    # Keep game data beside EBOOT.PBP. Copy the user's data files when present;
    # the repository intentionally does not redistribute the original assets.
    add_custom_command(TARGET blipblop POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${PSP_PACKAGE_DIR}/data"
        COMMAND "${CMAKE_COMMAND}" -E copy_directory
                "${GAME_SOURCE_DIR}/data" "${PSP_PACKAGE_DIR}/data"
        COMMENT "Copying Blip'n Blop data files into the PSP package"
        VERBATIM
    )
endif()
