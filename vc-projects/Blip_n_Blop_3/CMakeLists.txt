cmake_minimum_required(VERSION 3.13)

project(blipblop LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 14)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS ON)

aux_source_directory(. SRC)
aux_source_directory(Engine ENGINE_SRC)
aux_source_directory(menus MENUS_SRC)

# Native PSP homebrew build. Configure with PSPDEV's toolchain, e.g.
#   psp-cmake -S . -B build-psp -DCMAKE_BUILD_TYPE=Release
# SDL2/SDL2_mixer are provided by the PSPDEV package repository.
if(PSP)
    # Follow Steel Blossom's working SDL2 PSP CMake pattern: discover the
    # SDL packages with pkg_search_module and link only the SDL libraries here.
    # The PSP toolchain/package metadata provides its native dependencies;
    # avoid appending a hand-maintained PSP SDK library list with a bad stub order.
    include(FindPkgConfig)
    pkg_search_module(SDL2 REQUIRED sdl2)
    pkg_search_module(SDL2_MIXER REQUIRED SDL2_mixer)

    add_executable(blipblop ${SRC} ${ENGINE_SRC} ${MENUS_SRC})
    target_compile_definitions(blipblop PRIVATE BLIP_PSP=1)
    target_compile_options(blipblop PRIVATE
        -O2 -G0
        -fno-strict-aliasing
    )
    target_include_directories(blipblop PRIVATE
        ${SDL2_INCLUDE_DIRS}
        ${SDL2_MIXER_INCLUDE_DIRS}
    )
    target_link_libraries(blipblop PRIVATE
        ${SDL2_LIBRARIES}
        ${SDL2_MIXER_LIBRARIES}
    )

    # MEMSIZE=1 is deliberate: keep the EBOOT compatible with the PSP-1000's
    # 32 MiB main memory instead of assuming a later model's extra RAM.
    create_pbp_file(
        TARGET blipblop
        TITLE "BlipBlop"
        VERSION 01.00
        ICON_PATH NULL
        ANIM_PATH NULL
        PREVIEW_PATH NULL
        BACKGROUND_PATH NULL
        MUSIC_PATH NULL
        PSAR_PATH NULL
        MEMSIZE 1
    )
    return()
endif()

find_package(SDL2 REQUIRED)
find_library(SDL2_LIBRARIES SDL2)
find_library(SDL2MIXER_LIBRARIES SDL2_mixer)
find_path(SDL2_INCLUDE_DIRS SDL2/SDL.h)

if(WIN32)
    add_executable(blipblop ${SRC} ${ENGINE_SRC} ${MENUS_SRC})
    target_link_libraries(blipblop PUBLIC ${SDL2_LIBRARIES})

    target_link_libraries(blipblop PUBLIC ${SDL2MIXER_LIBRARIES})

    target_include_directories(blipblop SYSTEM PUBLIC ${SDL2_INCLUDE_DIRS})

    set(CMAKE_INSTALL_UCRT_LIBRARIES true)
    include(InstallRequiredSystemLibraries)
    install(DIRECTORY
        "${CMAKE_CURRENT_BINARY_DIR}/\${CMAKE_INSTALL_CONFIG_NAME}/"
        DESTINATION .
        FILES_MATCHING PATTERN "*.dll")
else()
    add_executable(blipblop WIN32 ${SRC} ${ENGINE_SRC} ${MENUS_SRC})
    target_link_libraries(blipblop SDL2)
    target_link_libraries(blipblop SDL2_mixer)
endif()

install(DIRECTORY ./data DESTINATION .)
install(TARGETS blipblop RUNTIME DESTINATION .)

set(CPACK_PACKAGE_NAME "BlipnBlop")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Blip & Blop revamped")
set(CPACK_PACKAGE_VENDOR "Loaded Studios")
set(CPACK_DEBIAN_PACKAGE_NAME "blipnblop")
set(CPACK_DEBIAN_PACKAGE_DEPENDS "libSDL2, libSD2-mixer")
set(CPACK_DEBIAN_PACKAGE_DESCRIPTION "Blip & Blop revamped")
set(CPACK_PACKAGE_EXECUTABLES "blipblop" "BlipnBlop")

if(WIN32)
    set(CPACK_NSIS_DISPLAY_NAME "Blip & Blop")
    set(CPACK_NSIS_EXECUTABLES_DIRECTORY ".")
endif()

include(CPack)

