/* SPDX-License-Identifier: MPL-2.0 */
#pragma once

#include <exec/libraries.h>

#ifdef __amigaos4__
typedef struct ApicState ApicOwner;
#define APIC_REG(reg)
#else
typedef struct PcInterruptBase ApicOwner;
#define APIC_REG(reg) asm(reg)
#endif

struct InterruptDomains;

BOOL registerControllers(ApicOwner* base, const struct InterruptDomains* domains, APTR local,
    struct Library* core);
