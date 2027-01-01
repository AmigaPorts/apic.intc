/* SPDX-License-Identifier: MPL-2.0 */
// Link with io_apic.c. Both halves read the same test data window, so the
// high byte of the fixture supplies the destination as well as reserved bits.
#include "io_apic.h"
#include <libraries/gic400.h>

#define CHECK(test) do { if (!(test)) { return __LINE__; } } while (0)

static uint32_t little(uint32_t value)
{
#if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
    return __builtin_bswap32(value);
#else
    return value;
#endif
}

int main(void)
{
    volatile uint32_t registers[5] = {0};
    const struct IoApic apic = { .registers = registers, .input_count = 24 };
    const uint32_t masked = 1u << 16;
    const uint32_t route = (17u << 24) | masked | 35;
    const uint32_t protected[] = {
        route & ~masked,       // enabled
        route | (1u << 12),    // delivery pending
        route | (1u << 14),    // remote IRR
        route | (4u << 8),     // NMI
        route | (1u << 11),    // logical destination
        route ^ (1u << 24),    // another CPU
        route ^ 1u             // another vector
    };

    for (unsigned i = 0; i < sizeof(protected) / sizeof(*protected); ++i) {
        registers[4] = little(protected[i]);
        CHECK(clearIoApicRoute(&apic, 1, 35, 17) != 0);
        CHECK(registers[4] == little(protected[i]));
    }

    registers[4] = little(route);
    CHECK(clearIoApicRoute(&apic, 24, 35, 17) == GIC400_ERR_INVALID_IRQ);
    CHECK(clearIoApicRoute(&apic, 1, 0, 17) == GIC400_ERR_INVALID_ARGUMENT);
    CHECK(clearIoApicRoute(&apic, 1, 35, 255) == GIC400_ERR_INVALID_ARGUMENT);
    CHECK(registers[4] == little(route));

    for (unsigned mode = 0; mode < 4; ++mode) {
        uint32_t value = route | ((mode & 1u) << 13) | ((mode & 2u) << 14);
        registers[4] = little(value);
        CHECK(clearIoApicRoute(&apic, 1, 35, 17) == 0);
        CHECK(registers[4] == little(value & ~255u));
        CHECK(maskIoApic(&apic, 1, false) == GIC400_ERR_NOT_ROUTABLE);
    }

    return 0;
}
