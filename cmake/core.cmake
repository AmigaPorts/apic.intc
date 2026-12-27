# SPDX-License-Identifier: MPL-2.0
file(RELATIVE_PATH core "${CMAKE_CURRENT_SOURCE_DIR}" "${PC_INTERRUPT_SOURCE}")

# The board diagnostic at 120 publishes lower priorities. Start before apic.intc (102).
string(TIMESTAMP date "(%d.%m.%Y)")
add_executable(interrupt.library
    ${core}/library/main.c
    ${core}/library/controllers.c
    ${core}/library/servers.c
    ${core}/library/attrs.c
    ${core}/library/resolve.c
    ${core}/library/messages.c
    ${core}/library/chain.c
)
target_compile_definitions(interrupt.library PRIVATE
    LIBRARY_NAME="interrupt.library"
    LIBRARY_IDSTRING="$VER: interrupt.library 2.1 ${date}"
    LIBRARY_VERSION=2 LIBRARY_REVISION=1 LIBRARY_PRIORITY=103)
target_compile_options(interrupt.library PRIVATE -Os -m68040 -fomit-frame-pointer -ffreestanding -Wall -Wextra)
target_include_directories(interrupt.library PRIVATE "${emu68-common_SOURCE_DIR}/include")
target_link_libraries(interrupt.library PRIVATE interrupt devicetree)
set(layout "${emu68-common_SOURCE_DIR}/ldscripts/module.lds")
target_link_options(interrupt.library PRIVATE -nostdlib -nostartfiles -s "-Wl,-T${layout}")
set_property(TARGET interrupt.library APPEND PROPERTY LINK_DEPENDS "${layout}")
check_rom(interrupt.library interrupt.library)
bin_to_header(interrupt.library)
install(DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/sdk/include/ DESTINATION Developer/include)
install(FILES "${PC_INTERRUPT_SOURCE}/sfd/interrupt.sfd" DESTINATION Developer/sfd)
install(FILES "${PC_INTERRUPT_SOURCE}/include/libraries/interrupt.h" DESTINATION Developer/include/libraries)
install(PROGRAMS ${CMAKE_CURRENT_BINARY_DIR}/interrupt.library DESTINATION Libs)
