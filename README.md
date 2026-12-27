# apic.intc
[![CMake](https://github.com/amigaports/apic.intc/actions/workflows/cmake.yml/badge.svg)](https://github.com/amigaports/apic.intc/actions/workflows/cmake.yml)

Native PC interrupt-controller support for AmigaOS 3.x running on Emu68.
The controller discovers hardware through `devicetree.resource` and manages
local APIC and I/O APIC interrupts from the 68k side.

It provides interrupt handlers, routing, priorities, masking, trigger/polarity
control and message-interrupt allocation. The current backend supports xAPIC
MMIO; x2APIC is not supported.

## Compatibility

`gic400.library` is a runtime compatibility alias. Both names share controller
state and handlers. Existing GIC API vectors, register conventions, structures
and error codes are preserved; PC extensions follow the original vectors.
New drivers use `interrupt.library` v2 and `<proto/interrupt.h>`. The PC timer
and CIA code open `apic.intc` with `<proto/apic.h>` for the PC extensions.
Both APIs use the same APIC state.

## Building

Requires CMake, Git, `xxd`, and an `m68k-amigaos` cross-toolchain with AmigaOS
headers and `sfdc`. From a configured cross-toolchain environment:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release \
    -DM68K_CPU=custom -DM68K_FPU=custom -DM68K_CRT=custom
cmake --build build --parallel
```

CPM fetches the pinned interrupt core, build helpers and `devicetree.resource` SDK.
Embed `build/interrupt.library.h` and `build/apic.intc.h` together. The core
starts before the controller. On OS4 load `interrupt.library.kmod` before
`apic.intc.kmod` and then `pcie.library.kmod`. Building the OS4 SDK requires
AmigaPorts sfdc 1.15.

## License

[Mozilla Public License 2.0](LICENSE). The public ABI and Resident/lifecycle
layout derive from [rondoval's gic400.library](https://github.com/rondoval/emu68-gic400-library/tree/d2f7f586020cce9de815d3753e6a7b69edecf236),
using its MPL-2.0 license option. The PC controller implementation is independent.
