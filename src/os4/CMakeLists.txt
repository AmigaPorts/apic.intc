# SPDX-License-Identifier: MPL-2.0

add_executable(apic.intc.kmod resident.c memory.c)
target_link_libraries(apic.intc.kmod PRIVATE interrupt_controller gcc)
target_include_directories(apic.intc.kmod PRIVATE ${PROJECT_SOURCE_DIR}/include/private ${PROJECT_SOURCE_DIR}/include/os4)
target_compile_definitions(apic.intc.kmod PRIVATE
    VERSION_STRING="${VERSTRING}" COMPATIBILITY_VERSTRING="${COMPATIBILITY_VERSTRING}"
    LIBRARY_VERSION=${PROJECT_VERSION_MAJOR} LIBRARY_REVISION=${PROJECT_VERSION_MINOR}
    LIBRARY_NAME="${PROJECT_NAME}")
target_compile_options(apic.intc.kmod PRIVATE -O2 -ffreestanding -fno-common -fno-pic -msdata=none
    -fno-unwind-tables -fno-asynchronous-unwind-tables -Wall -Wextra -Werror)
target_link_options(apic.intc.kmod PRIVATE -nostdlib -nostartfiles -Wl,--emit-relocs,-e,0
    -Wl,-T${CMAKE_CURRENT_SOURCE_DIR}/module.lds)
set_target_properties(apic.intc.kmod PROPERTIES LINK_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/module.lds)

install(TARGETS apic.intc.kmod RUNTIME DESTINATION Kickstart)

# Keep the generated v2 and legacy v1 SDKs in separate translation units.
add_library(apic_module OBJECT ../module.c module.c)
target_include_directories(apic_module PRIVATE ${PROJECT_SOURCE_DIR}/include/private ${PROJECT_SOURCE_DIR}/include)
target_link_libraries(apic_module PRIVATE interrupt devicetree)
target_compile_options(apic_module PRIVATE -O2 -ffreestanding -fno-common -fno-pic -msdata=none
    -fno-unwind-tables -fno-asynchronous-unwind-tables -Wall -Wextra -Werror)
target_sources(apic.intc.kmod PRIVATE $<TARGET_OBJECTS:apic_module>)
