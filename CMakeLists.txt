cmake_minimum_required(VERSION 3.16)
project(BlipBlopPSP LANGUAGES C CXX)

# The source uses std::make_unique throughout; require C++14 explicitly.
set(CMAKE_CXX_STANDARD 14)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Blip'n Blop 3. Desktop uses SDL for its software-surface pipeline and
# presentation. PSP presentation uses the accepted native GU backend; controller
# polling and game timing use sceCtrl/sceKernel. SDL surfaces/image decoding and
# SDL_mixer remain temporarily for compatibility with the established renderer
# and its full MP3/tracker-module codec set. The original data/ directory is
# intentionally not bundled; place assets beside EBOOT.PBP.
file(GLOB GAME_SRC CONFIGURE_DEPENDS "*.cpp")
file(GLOB MENU_SRC CONFIGURE_DEPENDS "menus/*.cpp")
add_executable(blipblop ${GAME_SRC} ${MENU_SRC})
target_include_directories(blipblop PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_SOURCE_DIR}/menus")

find_package(PkgConfig REQUIRED)
pkg_search_module(SDL2 REQUIRED sdl2)
pkg_search_module(SDL2_MIXER REQUIRED SDL2_mixer)
target_include_directories(blipblop PRIVATE ${SDL2_INCLUDE_DIRS} ${SDL2_MIXER_INCLUDE_DIRS})
target_link_directories(blipblop PRIVATE ${SDL2_LIBRARY_DIRS} ${SDL2_MIXER_LIBRARY_DIRS})
target_link_libraries(blipblop PRIVATE ${SDL2_LIBRARIES} ${SDL2_MIXER_LIBRARIES})
target_compile_options(blipblop PRIVATE ${SDL2_CFLAGS_OTHER} ${SDL2_MIXER_CFLAGS_OTHER})

if(PSP)
    target_compile_definitions(blipblop PRIVATE __PSP__ PSP=1)
    # Native PSP controller polling, kernel timing and GU display presentation.
    # SDL's window/renderer, timer and event subsystems are not used on PSP; the
    # existing SDL software-surface and SDL_mixer decoding paths remain intact.
    target_link_libraries(blipblop PRIVATE pspctrl pspgu pspge pspdisplay)
    # Keep the PSP import/NID sections intact. PSPSDK's post-link
    # psp-fixup-imports pass needs these sections and fails if linker GC drops
    # their metadata, even when the executable itself links successfully.
    target_compile_options(blipblop PRIVATE -O2 -G0)
    # No icon assets are generated or required for this port.
    create_pbp_file(TARGET blipblop TITLE "Blip and Blop" VERSION 01.00)
endif()
