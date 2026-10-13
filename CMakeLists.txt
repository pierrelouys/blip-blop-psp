cmake_minimum_required(VERSION 3.16)
project(BlipBlopPSP LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 14)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Game sources are shared, but platform backends are mutually exclusive:
# desktop builds retain SDL2; PSP builds use GU, sceCtrl/sceKernel, the local
# software-surface implementation, and native sceAudio/sceMp3 sound output.
file(GLOB GAME_SRC CONFIGURE_DEPENDS "*.cpp")
file(GLOB MENU_SRC CONFIGURE_DEPENDS "menus/*.cpp")
if(PSP)
    list(REMOVE_ITEM GAME_SRC
        "${CMAKE_CURRENT_SOURCE_DIR}/fake_fmod.cpp")
    list(REMOVE_ITEM GAME_SRC
        "${CMAKE_CURRENT_SOURCE_DIR}/psp_sdl_compat.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/psp_fmod.cpp")
    list(APPEND GAME_SRC
        "${CMAKE_CURRENT_SOURCE_DIR}/psp_sdl_compat.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/psp_fmod.cpp")
else()
    list(REMOVE_ITEM GAME_SRC
        "${CMAKE_CURRENT_SOURCE_DIR}/psp_sdl_compat.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/psp_fmod.cpp")
endif()

add_executable(blipblop ${GAME_SRC} ${MENU_SRC})
target_include_directories(blipblop PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_SOURCE_DIR}/menus")

if(PSP)
    target_compile_definitions(blipblop PRIVATE __PSP__ PSP=1)
    target_link_libraries(blipblop PRIVATE
        pspctrl pspgu pspge pspdisplay pspaudio pspmp3 pspaudiocodec psputility)
    # Keep PSP import/NID sections intact for psp-fixup-imports.
    target_compile_options(blipblop PRIVATE -O2 -G0)
    create_pbp_file(TARGET blipblop TITLE "Blip and Blop" VERSION 01.00)
else()
    find_package(PkgConfig REQUIRED)
    pkg_search_module(SDL2 REQUIRED sdl2)
    pkg_search_module(SDL2_MIXER REQUIRED SDL2_mixer)
    target_include_directories(blipblop PRIVATE ${SDL2_INCLUDE_DIRS} ${SDL2_MIXER_INCLUDE_DIRS})
    target_link_directories(blipblop PRIVATE ${SDL2_LIBRARY_DIRS} ${SDL2_MIXER_LIBRARY_DIRS})
    target_link_libraries(blipblop PRIVATE ${SDL2_LIBRARIES} ${SDL2_MIXER_LIBRARIES})
    target_compile_options(blipblop PRIVATE ${SDL2_CFLAGS_OTHER} ${SDL2_MIXER_CFLAGS_OTHER})
endif()
