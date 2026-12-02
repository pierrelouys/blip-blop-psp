cmake_minimum_required(VERSION 3.16)
project(BlipBlopPSP LANGUAGES C CXX)

# The source uses std::make_unique throughout; require C++14 explicitly.
set(CMAKE_CXX_STANDARD 14)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Blip'n Blop 3. Desktop presentation uses SDL_Renderer. On PSP, presentation
# goes directly through sceGu; SDL remains for CPU-side surfaces/BMP decoding,
# timing/events and the SDL_mixer-based audio compatibility layer. The original
# data/ directory is intentionally not bundled; place assets beside EBOOT.PBP.
file(GLOB GAME_SRC CONFIGURE_DEPENDS "src/*.cpp")
file(GLOB MENU_SRC CONFIGURE_DEPENDS "src/menus/*.cpp")
# Every source is compiled once into an object set. The plain executable and the
# PSPLink PRX (BB_PSPLINK=ON) are two link steps over those same objects.
add_library(blipblop_objs OBJECT ${GAME_SRC} ${MENU_SRC})
target_include_directories(blipblop_objs PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src" "${CMAKE_CURRENT_SOURCE_DIR}/src/menus")
add_executable(blipblop $<TARGET_OBJECTS:blipblop_objs>)

option(BB_PSPLINK "Also link the PSPLink PRX (blipblop_prx) from the same objects" OFF)

find_package(PkgConfig REQUIRED)
pkg_search_module(SDL2 REQUIRED sdl2)
pkg_search_module(SDL2_MIXER REQUIRED SDL2_mixer)
target_include_directories(blipblop_objs PRIVATE ${SDL2_INCLUDE_DIRS} ${SDL2_MIXER_INCLUDE_DIRS})
target_link_directories(blipblop PRIVATE ${SDL2_LIBRARY_DIRS} ${SDL2_MIXER_LIBRARY_DIRS})
target_link_libraries(blipblop PRIVATE ${SDL2_LIBRARIES} ${SDL2_MIXER_LIBRARIES})
target_compile_options(blipblop_objs PRIVATE ${SDL2_CFLAGS_OTHER} ${SDL2_MIXER_CFLAGS_OTHER})

if(PSP)
    target_compile_definitions(blipblop_objs PRIVATE __PSP__ PSP=1)
    # Native PSP controller polling and GU-based display presentation. SDL's
    # window/renderer path is not built or initialized on PSP; SDL surface and
    # SDL_mixer code is retained during this migration step.
    # pspmp3 = sceMp3 (libmp3): music is decoded on the Media Engine. The avcodec/mp3
    # PRX modules themselves are loaded at run time (sceUtilityLoadModule).
    # pspaudio = sceAudio*: decoded music frames go straight to a hardware audio channel.
    # psppower = scePowerSetClockFrequency.
    target_link_libraries(blipblop PRIVATE pspctrl pspgu pspge pspdisplay psputility pspmp3 pspaudio psppower)
    # Keep the PSP import/NID sections intact. PSPSDK's post-link
    # psp-fixup-imports pass needs these sections and fails if linker GC drops
    # their metadata, even when the executable itself links successfully.
    target_compile_options(blipblop_objs PRIVATE -O2 -G0)
    # ICON0.png (144x80) is shown in the XMB.
    create_pbp_file(TARGET blipblop TITLE "Blip and Blop" VERSION 01.00
                    ICON_PATH "${CMAKE_CURRENT_SOURCE_DIR}/ICON0.png")

    # PSPLink only: second link over the same objects, written to <build>/psplink/.
    if(BB_PSPLINK)
        add_executable(blipblop_prx $<TARGET_OBJECTS:blipblop_objs>)
        target_link_directories(blipblop_prx PRIVATE ${SDL2_LIBRARY_DIRS} ${SDL2_MIXER_LIBRARY_DIRS})
        target_link_libraries(blipblop_prx PRIVATE ${SDL2_LIBRARIES} ${SDL2_MIXER_LIBRARIES}
                              pspctrl pspgu pspge pspdisplay psputility pspmp3 pspaudio psppower)
        set_target_properties(blipblop_prx PROPERTIES OUTPUT_NAME blipblop
                              RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/psplink")
        set(BUILD_PRX ON)
        create_pbp_file(TARGET blipblop_prx TITLE "Blip and Blop" VERSION 01.00
                        OUTPUT_DIR "${CMAKE_BINARY_DIR}/psplink")
        set(BUILD_PRX OFF)
    endif()
endif()
