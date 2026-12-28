/* SPDX-License-Identifier: MPL-2.0 */
// interrupt.library uses controller-relative line numbers. Keep the existing
// PC numbering for both public IRQs and the APIC delivery queue.
#include <exec/execbase.h>
#include <exec/memory.h>
#define __NOLIBBASE__
#define EXEC_BASE_NAME (*(struct ExecBase**)4UL)
#ifdef __amigaos4__
#include <interfaces/exec.h>
#include "apic_state.h"
#else
#include <proto/exec.h>
#endif
#include "module.h"
#include "domain.h"
#include "message.h"
#include "irq.h"
#include "io_apic.h"

static LONG decode(struct InterruptController* controller APIC_REG("a0"), const ULONG* cells APIC_REG("a1"),
    ULONG count APIC_REG("d0"), struct CoreRoute* route APIC_REG("a2"))
{
    ULONG irq, flags;
    LONG result = decodePin(controller->ic_Data, controller->ic_Key, cells, count, &irq, &flags);

    if (result || irq - controller->ic_FirstNumber >= controller->ic_Lines) {
        return INTERR_DEVTREE;
    }

    route->ir_Number = irq - controller->ic_FirstNumber;
    route->ir_Flags = flags;
    return INTERR_OK;
}

static LONG startup(struct InterruptController* controller APIC_REG("a0"), ULONG line APIC_REG("d0"),
    ULONG flags APIC_REG("d1"), struct Interrupt* target APIC_REG("a1"))
{
    ULONG irq = controller->ic_FirstNumber + line;
    LONG status = startLine(controller->ic_Data, irq, flags, target);

    // The legacy API reports an unsupported MSI trigger as a routing error.
    // Keep that result for wired pins and translate only message failures.
    if (status == GIC400_ERR_NOT_ROUTABLE && isMessageInterrupt(messageRegistry(controller->ic_Data), irq)) {
        return INTERR_UNSUPPORTED;
    }

    return status;
}

static void shutdown(struct InterruptController* controller APIC_REG("a0"), ULONG line APIC_REG("d0"))
{
    stopLine(controller->ic_Data, controller->ic_FirstNumber + line);
}

static void retarget(struct InterruptController* controller APIC_REG("a0"), ULONG line APIC_REG("d0"),
    ULONG flags APIC_REG("d1"), struct Interrupt* target APIC_REG("a1"))
{
    (void)flags;
    retargetLine(controller->ic_Data, controller->ic_FirstNumber + line, target);
}

static BOOL getAttr(struct InterruptController* controller APIC_REG("a0"), ULONG line APIC_REG("d0"),
    ULONG tag APIC_REG("d1"), ULONG* value APIC_REG("a1"))
{
    return readLine(controller->ic_Data, controller->ic_FirstNumber + line, tag, value);
}

static BOOL setAttr(struct InterruptController* controller APIC_REG("a0"), ULONG line APIC_REG("d0"),
    ULONG tag APIC_REG("d1"), ULONG value APIC_REG("d2"))
{
    return writeLine(controller->ic_Data, controller->ic_FirstNumber + line, tag, value);
}

// FreeMessage is per line, including when a PCI MSI block was allocated.
// Keep a vector quarantined if its last delivery has not yet left the LAPIC.
static void retireMessage(ApicOwner* base, ULONG irq)
{
    struct MessageInterrupts* state = messageRegistry(base);
    ULONG bank = irq / 32;
    uint32_t bit = UINT32_C(1) << (irq & 31);

    if (state->allocation[irq] != MESSAGE_CORE) {
        return;
    }

    if (releaseCoreVector(base, irq)) {
        state->retiring[bank] |= bit;
    } else {
        state->retiring[bank] &= ~bit;
    }
}

static LONG takeMessages(ApicOwner* base, ULONG count, ULONG flags, struct CoreMessage* messages)
{
    struct MessageInterrupts* state = messageRegistry(base);
    struct InterruptMessage block[32];
    ULONG width = flags & INTMF_BLOCK ? count : 1;

    for (ULONG bank = 0; bank < INTERRUPT_WORDS; ++bank) {
        uint32_t waiting = state->retiring[bank];

        for (ULONG bit = 0; waiting; ++bit, waiting >>= 1) {
            if (waiting & 1) {
                retireMessage(base, 32 * bank + bit);
            }
        }
    }

    for (ULONG first = 0; first < count; first += width) {
        if (allocateCoreBlock(base, width, block)) {
            while (first) {
                retireMessage(base, messages[--first].im_Number);
            }

            return INTERR_NO_MESSAGES;
        }

        // The aligned vectors stay consecutive. Only the release granularity
        // changes, and only for messages owned by interrupt.library.
        for (ULONG i = 0; i < width; ++i) {
            ULONG irq = block[i].irq;
            messages[first + i] = (struct CoreMessage) {
                irq, INTF_EDGE, block[i].address_high, block[i].address_low, block[i].data
            };
        }
    }

    return INTERR_OK;
}

static LONG allocate(struct InterruptController* controller APIC_REG("a0"), ULONG count APIC_REG("d0"),
    ULONG flags APIC_REG("d1"), struct CoreMessage* messages APIC_REG("a1"))
{
    if (count > controller->ic_Lines) {
        return INTERR_NO_MESSAGES;
    }

    LONG result = takeMessages(controller->ic_Data, count, flags, messages);

    if (!result) {
        for (ULONG i = 0; i < count; ++i) {
            messages[i].im_Number -= controller->ic_FirstNumber;
        }
    }

    return result;
}

static void release(struct InterruptController* controller APIC_REG("a0"), ULONG line APIC_REG("d0"))
{
    retireMessage(controller->ic_Data, controller->ic_FirstNumber + line);
}

static const struct InterruptControllerOps wired = {
    decode, startup, shutdown, retarget, getAttr, setAttr, NULL, NULL
};

static const struct InterruptControllerOps localApic = {
    decode, startup, shutdown, retarget, getAttr, setAttr, allocate, release
};

// The board ROM starts this module once. The registrations retain the PC
// base and the core for their entire lifetime, including across LibClose.
BOOL registerControllers(ApicOwner* base, const struct InterruptDomains* domains, APTR local,
    struct Library* core)
{
#ifdef __amigaos4__
    struct ExecIFace* exec = base->exec;
    struct InterruptIFace* api = (APTR)exec->GetInterface(core, INTERRUPT_INTERFACE, INTERRUPT_VERSION, NULL);

    if (!api) {
        return FALSE;
    }

    const struct TagItem tags[] = {
        { AVT_Type, MEMF_SHARED }, { AVT_ClearWithValue, 0 }, { TAG_DONE, 0 }
    };
#else
    struct Library* InterruptBase = core;
#endif
    ULONG count = domains->count + (domains->max_irqs < INTERRUPT_IRQ_LIMIT);
    ULONG size = count * sizeof(struct InterruptController);
#ifdef __amigaos4__
    struct InterruptController* entries = exec->AllocVecTagList(size, tags);
#else
    struct InterruptController* entries = AllocMem(size, MEMF_PUBLIC | MEMF_CLEAR);
#endif

    if (!entries) {
#ifdef __amigaos4__
        exec->DropInterface((struct Interface*)api);
#endif
        return FALSE;
    }

    for (ULONG i = 0; i < count; ++i) {
        struct InterruptController* controller = &entries[i];
        controller->ic_Data = base;

        if (i < domains->count) {
            const struct IoApicDomain* domain = &domains->domains[i];
            controller->ic_Node.ln_Name = (char*)"I/O APIC";
            controller->ic_Key = domain->key;
            controller->ic_FirstNumber = INTERRUPT_SHARED_FIRST + domain->gsi_base;
            controller->ic_Lines = domain->apic.input_count;
            controller->ic_Ops = &wired;
        } else {
            controller->ic_Node.ln_Name = (char*)"Local APIC";
            controller->ic_Key = local;
            controller->ic_FirstNumber = domains->max_irqs;
            controller->ic_Lines = INTERRUPT_IRQ_LIMIT - domains->max_irqs;
            controller->ic_Ops = &localApic;
        }

#ifdef __amigaos4__
        LONG result = api->AddInterruptController(controller);
#else
        LONG result = AddInterruptController(controller);
#endif
        if (result != INTERR_OK) {
            while (i) {
                --i;
#ifdef __amigaos4__
                api->RemInterruptController(&entries[i]);
#else
                RemInterruptController(&entries[i]);
#endif
            }

#ifdef __amigaos4__
            exec->FreeVec(entries);
            exec->DropInterface((struct Interface*)api);
#else
            FreeMem(entries, size);
#endif
            return FALSE;
        }
    }

    return TRUE;
}
