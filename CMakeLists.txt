# SPDX-License-Identifier: MPL-2.0
cmake_minimum_required(VERSION 3.14.0)
project(cia.resource LANGUAGES C VERSION 45.1)

set(CMAKE_MODULE_PATH "${PROJECT_SOURCE_DIR}/cmake")

include(CPM-init)
get_verstring(VERSTRING)

if(NOT TARGET interrupt)
    CPMGetPackage(interrupt.library)
endif()

if(CMAKE_INSTALL_PREFIX_INITIALIZED_TO_DEFAULT)
    set(CMAKE_INSTALL_PREFIX "${CMAKE_SOURCE_DIR}/install" CACHE PATH "Install path" FORCE)
endif()

add_executable(cia.resource src/main.c)

target_compile_definitions(cia.resource PRIVATE
    VERSION_STRING="${VERSTRING}"
    LIBRARY_VERSION=${PROJECT_VERSION_MAJOR}
    LIBRARY_REVISION=${PROJECT_VERSION_MINOR}
    LIBRARY_NAME="${PROJECT_NAME}"
)
target_compile_options(cia.resource PRIVATE -Os -m68040 -fomit-frame-pointer
    -ffreestanding -fno-builtin -fno-common -Wall -Wextra -Werror)
set_property(TARGET cia.resource APPEND PROPERTY LINK_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/ldscript.lds")
target_link_options(cia.resource PRIVATE -nostdlib -nostartfiles -s
    "-Wl,-T${CMAKE_CURRENT_SOURCE_DIR}/ldscript.lds"
    "-Wl,-Map,${CMAKE_CURRENT_BINARY_DIR}/cia.resource.map")

target_link_libraries(cia.resource PRIVATE interrupt)

check_rom(cia.resource cia.resource)
bin_to_header(cia.resource)

add_project_info(
    "CIA interrupt resources for AmigaOS 3.x"
    "marlon@amigadev.com (Marlon Beijer)"
    "driver/other"
    "m68k-amigaos"
)
add_aminet_readme_generator(cia.resource "cia.resource.readme")

install(PROGRAMS ${CMAKE_CURRENT_BINARY_DIR}/cia.resource DESTINATION Devs)
install(FILES LICENSE DESTINATION Developer)
