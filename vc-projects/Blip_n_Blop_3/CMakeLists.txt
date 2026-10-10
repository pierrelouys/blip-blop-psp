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
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(SDL2 REQUIRED IMPORTED_TARGET sdl2)
    pkg_check_modules(SDL2_MIXER REQUIRED IMPORTED_TARGET SDL2_mixer)

    add_executable(blipblop ${SRC} ${ENGINE_SRC} ${MENUS_SRC})
    target_compile_definitions(blipblop PRIVATE BLIP_PSP=1 BLIP_PSP_IO_BATTERY=1)
    target_compile_options(blipblop PRIVATE
        -O2 -G0
        -fno-strict-aliasing
    )
    # This source relies on SDL2main for PSP module metadata, entry point,
    # main-thread attributes, and exit callback. Keep it before SDL libraries.
    target_link_libraries(blipblop PRIVATE
        SDL2main
        PkgConfig::SDL2_MIXER
        PkgConfig::SDL2
        m
        # Keep the PSPSDK import libraries after SDL and libm. psp-fixup-imports
        # expects the SDK import stubs grouped at the end of the link line.
        pspdebug pspdisplay pspge pspctrl pspsdk
        pspaudiolib pspaudio pspgu pspvfpu pspuser
    )

    # Build the PBP using PSPSDK's known-good makefile order. Import fixup must
    # happen while the linked ELF still has its symbol table; only then make a
    # stripped copy for packaging. The PSPDEV CreatePBP.cmake helper used in
    # some releases strips the target before calling psp-fixup-imports, which
    # is the reverse of PSPSDK's build.mak sequence and can leave bad imports.
    set(PSPDEV_BIN "$ENV{PSPDEV}/bin")
    if(NOT EXISTS "${PSPDEV_BIN}/psp-fixup-imports")
        message(FATAL_ERROR "PSPDEV tools not found at ${PSPDEV_BIN}")
    endif()
    set(PSP_STRIPPED_ELF "${CMAKE_CURRENT_BINARY_DIR}/blipblop_stripped.elf")
    set(PSP_PARAM_SFO "${CMAKE_CURRENT_BINARY_DIR}/PARAM.SFO")
    set(PSP_EBOOT_PBP "${CMAKE_CURRENT_BINARY_DIR}/EBOOT.PBP")
    add_custom_command(TARGET blipblop POST_BUILD
        COMMAND "${PSPDEV_BIN}/psp-fixup-imports" "$<TARGET_FILE:blipblop>"
        COMMAND "${PSPDEV_BIN}/psp-strip" "$<TARGET_FILE:blipblop>" -o "${PSP_STRIPPED_ELF}"
        COMMAND "${PSPDEV_BIN}/mksfoex" -d MEMSIZE=1 -s APP_VER=01.00 "BlipBlop" "${PSP_PARAM_SFO}"
        COMMAND "${PSPDEV_BIN}/pack-pbp" "${PSP_EBOOT_PBP}" "${PSP_PARAM_SFO}" NULL NULL NULL NULL NULL "${PSP_STRIPPED_ELF}" NULL
        COMMAND "${CMAKE_COMMAND}" -E rm -f "${PSP_PARAM_SFO}" "${PSP_STRIPPED_ELF}"
        COMMENT "Fixing PSP imports before stripping, then packaging EBOOT.PBP"
        VERBATIM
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

