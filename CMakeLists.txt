# SPDX-License-Identifier: MPL-2.0
cmake_minimum_required(VERSION 3.14.0)
project(apic.intc LANGUAGES C VERSION 1.14)

set(CMAKE_MODULE_PATH "${PROJECT_SOURCE_DIR}/cmake")

include(CPM-init)

get_verstring(VERSTRING)
string(REPLACE "${PROJECT_NAME}" "gic400.library" COMPATIBILITY_VERSTRING "${VERSTRING}")

if(NOT TARGET devicetree)
    CPMGetPackage(devicetree.resource)
endif()

# Set default install prefix to ./install subdirectory
if(CMAKE_INSTALL_PREFIX_INITIALIZED_TO_DEFAULT)
    set(CMAKE_INSTALL_PREFIX "${CMAKE_SOURCE_DIR}/install" CACHE PATH "Install path" FORCE)
endif()

# Native controller implementation belongs to this library. Keep discovery
# and register access testable without a private emulator service.
add_library(interrupt_controller STATIC
	src/devicetree_address.c
	src/devicetree_interrupt.c
    src/controller.c
    src/interrupt.c
    src/domain.c
    src/domain_tree.c
    src/resolve.c
    src/sources.c
    src/pending.c
    src/arrival.c
    src/dispatch.c
    src/vector.c
    src/message.c
    src/local_apic.c
    src/io_apic.c
)

target_link_libraries(interrupt_controller PUBLIC devicetree)
target_include_directories(interrupt_controller PUBLIC include include/private)
if(NOT PC_INTERRUPT_SOURCE)
    CPMGetPackage(interrupt.library)
    set(PC_INTERRUPT_SOURCE "${interrupt.library_SOURCE_DIR}")
endif()
CPMGetPackage(emu68-common)
set(INTERRUPT_SDK_ONLY ON)
add_subdirectory("${PC_INTERRUPT_SOURCE}" sdk)
unset(INTERRUPT_SDK_ONLY)

sfdc(sfd/apic.sfd)
if(AMIGAOS4)
    add_subdirectory("${PC_INTERRUPT_SOURCE}/os4" core)
    target_include_directories(interrupt_controller PRIVATE include/os4)
    target_sources(interrupt_controller PRIVATE src/os4/apic_state.c src/os4/delivery.c src/os4/interface.c)
    add_subdirectory(src/os4)
    target_link_libraries(apic INTERFACE interrupt_mmio)
    target_link_libraries(interrupt_controller PUBLIC interrupt_mmio)
    target_include_directories(apic INTERFACE
        "${CMAKE_CURRENT_SOURCE_DIR}/include/os4"
        "${CMAKE_CURRENT_SOURCE_DIR}/include")
    install(DIRECTORY include/os4/ "${CMAKE_CURRENT_BINARY_DIR}/include/" DESTINATION Developer/apic/include)
    install(FILES include/libraries/gic400.h DESTINATION Developer/include/libraries)
    install(FILES sfd/interrupt.sfd sfd/apic.sfd DESTINATION Developer/apic/sfd)

    target_compile_options(interrupt_controller PRIVATE
        -O2 -ffreestanding -fno-common -msdata=none -Wall -Wextra -Werror)
    return()
endif()

include(cmake/core.cmake)
target_include_directories(apic INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(interrupt_controller PUBLIC apic)
target_compile_options(interrupt_controller PRIVATE -O2 -m68040 -fomit-frame-pointer
    -ffreestanding -fno-builtin -fno-common -Wall -Wextra -Werror)

add_executable(apic.intc
    src/main.c
    src/module.c
    src/end.c
)

target_compile_definitions(apic.intc PRIVATE
    VERSION_STRING="${VERSTRING}"
    COMPATIBILITY_VERSION_STRING="${COMPATIBILITY_VERSTRING}"
    LIBRARY_VERSION=${PROJECT_VERSION_MAJOR}
    LIBRARY_REVISION=${PROJECT_VERSION_MINOR}
    LIBRARY_NAME="${PROJECT_NAME}"
)
set_property(TARGET apic.intc APPEND PROPERTY LINK_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/ldscript.lds")
add_dependencies(apic.intc devicetree interrupt)
target_link_libraries(apic.intc apic interrupt devicetree interrupt_controller)
target_link_options(apic.intc PRIVATE -nostdlib -nostartfiles -Wall -Wextra -s
    "-Wl,-T${CMAKE_CURRENT_SOURCE_DIR}/ldscript.lds"
    "-Wl,-Map,${CMAKE_CURRENT_BINARY_DIR}/apic.intc.map")
target_compile_options(apic.intc PRIVATE -Os -m68040 -fomit-frame-pointer
    -ffreestanding -fno-builtin -fno-common -Wall -Wextra -Werror)

check_rom(apic.intc apic.intc)
bin_to_header(apic.intc)

# Set up information for Aminet
add_project_info(
    "apic.intc for AmigaOS 3.x"
    "marlon@amigadev.com (Marlon Beijer)"
    "driver/other"
    "m68k-amigaos"
)

add_aminet_readme_generator(apic.intc "apic.intc.readme")

install(FILES ${CMAKE_CURRENT_SOURCE_DIR}/sfd/apic.sfd DESTINATION Developer/sfd)
install(DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/include/libraries DESTINATION Developer/include)
install(DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/include/ DESTINATION Developer/include)
install(FILES LICENSE DESTINATION Developer)
install(PROGRAMS ${CMAKE_CURRENT_BINARY_DIR}/apic.intc DESTINATION Libs)
