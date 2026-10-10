cmake_minimum_required(VERSION 3.16)
project(BlipBlopPSP LANGUAGES C CXX)

# The source uses std::make_unique throughout; require C++14 explicitly.
set(CMAKE_CXX_STANDARD 14)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# The matching PSP asset set is pre-scaled to fit the 480x272 display.
# Keep the decoded source art small in RAM, but map image sizes/hotspots and
# bitmap-font metrics back to the game's original logical coordinate system.
option(BB_PRESCALED_ASSETS "Use assets produced by scale_blipblop_assets.py" ON)
set(BB_PRESCALED_ASSET_SCALE "0.5625" CACHE STRING "Scale used when pre-scaling the game assets")

# This is the SDL2-based Blip'n Blop 3 game port. The original data/ directory
# is intentionally not bundled; place the user's game assets beside EBOOT.PBP.
file(GLOB GAME_SRC CONFIGURE_DEPENDS "*.cpp")
file(GLOB MENU_SRC CONFIGURE_DEPENDS "menus/*.cpp")
add_executable(blipblop ${GAME_SRC} ${MENU_SRC})
target_include_directories(blipblop PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_SOURCE_DIR}/menus")
if(BB_PRESCALED_ASSETS)
    target_compile_definitions(blipblop PRIVATE
        BB_PRESCALED_ASSETS=1
        BB_PRESCALED_ASSET_SCALE=${BB_PRESCALED_ASSET_SCALE})
else()
    target_compile_definitions(blipblop PRIVATE BB_PRESCALED_ASSETS=0)
endif()

find_package(PkgConfig REQUIRED)
pkg_search_module(SDL2 REQUIRED sdl2)
pkg_search_module(SDL2_MIXER REQUIRED SDL2_mixer)
target_include_directories(blipblop PRIVATE ${SDL2_INCLUDE_DIRS} ${SDL2_MIXER_INCLUDE_DIRS})
target_link_directories(blipblop PRIVATE ${SDL2_LIBRARY_DIRS} ${SDL2_MIXER_LIBRARY_DIRS})
target_link_libraries(blipblop PRIVATE ${SDL2_LIBRARIES} ${SDL2_MIXER_LIBRARIES})
target_compile_options(blipblop PRIVATE ${SDL2_CFLAGS_OTHER} ${SDL2_MIXER_CFLAGS_OTHER})

if(PSP)
    target_compile_definitions(blipblop PRIVATE __PSP__ PSP=1)
    # Input::update polls the PSP controller directly for reliable physical
    # button state even when SDL2 doesn't synthesize keyboard events.
    target_link_libraries(blipblop PRIVATE pspctrl)
    # Keep the PSP import/NID sections intact. PSPSDK's post-link
    # psp-fixup-imports pass needs these sections and fails if linker GC drops
    # their metadata, even when the executable itself links successfully.
    target_compile_options(blipblop PRIVATE -O2 -G0)
    # No icon assets are generated or required for this port.
    create_pbp_file(TARGET blipblop TITLE "Blip and Blop" VERSION 01.00)
endif()
