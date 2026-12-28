/* SPDX-License-Identifier: MPL-2.0 */
#define __NOLIBBASE__
#include <proto/apic.h>

BOOL allocateLegacy(struct Library* InterruptBase, ULONG* irq)
{
    struct InterruptMessage message;

    if (AllocMessageInterrupts(1, &message)) {
        return FALSE;
    }

    *irq = message.irq;
    return TRUE;
}

BOOL checkLegacyRelease(struct Library* InterruptBase, ULONG irq, BOOL owned)
{
    return FreeMessageInterrupts(irq, 1) == (owned ? 0 : GIC400_ERR_INVALID_ARGUMENT);
}
