/* SPDX-License-Identifier: MPL-2.0 */
// Run under AmigaOS 3 on Q35 with the PC ROM. No device is programmed.
// The pending tag delivers a software interrupt on an allocated MSI line.
#include <exec/execbase.h>
#include <dos/dosextens.h>
#define __NOLIBBASE__
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/interrupt.h>

// The v1 SDK uses different layouts for the same structure names.
BOOL allocateLegacy(struct Library* base, ULONG* irq);
BOOL checkLegacyRelease(struct Library* base, ULONG irq, BOOL owned);

static BOOL checkOwners(struct ExecBase* SysBase, struct Library* InterruptBase, ULONG core_irq)
{
    struct Library* apic = OpenLibrary("apic.intc", 1);
    struct Library* alias = OpenLibrary("gic400.library", 1);
    struct InterruptMessage legacy = {0};
    BOOL passed = FALSE;

    if (apic && alias && allocateLegacy(apic, &legacy.im_Number)) {
        // The v2 controller must ignore a number held by the legacy API.
        // Only v2 may release the other number, even before a server joins.
        FreeInterruptMessages(&legacy, 1);
        passed = checkLegacyRelease(alias, legacy.im_Number, TRUE) &&
            checkLegacyRelease(apic, core_irq, FALSE) && checkLegacyRelease(alias, core_irq, FALSE);
    }

    if (alias) {
        CloseLibrary(alias);
    }

    if (apic) {
        CloseLibrary(apic);
    }

    return passed;
}

struct Delivery {
    volatile ULONG* count;
    volatile ULONG position;
    ULONG claim;
};

static ULONG recordInterrupt(struct Delivery* delivery asm("a1"))
{
    delivery->position = ++*delivery->count;
    return delivery->claim;
}

static BOOL enablePending(struct Library* InterruptBase, ULONG irq, ULONG expected)
{
    ULONG servers, enabled, pending;
    struct TagItem get[] = {
        {INTA_Servers, (ULONG)&servers}, {INTA_Enabled, (ULONG)&enabled},
        {INTA_Pending, (ULONG)&pending}, {TAG_DONE, 0}
    };

    return GetInterruptAttrsA(irq, get) == 3 && servers == expected && !enabled && pending &&
        !EnableInterrupt(irq);
}

static BOOL checkMessageTriggers(struct Library* InterruptBase, ULONG irq, struct Interrupt* server)
{
    const ULONG triggers[] = {0, INTF_ACTIVE_LOW, INTF_EDGE | INTF_ACTIVE_LOW};
    ULONG servers, enabled, cpus;
    struct TagItem get[] = {
        {INTA_Servers, (ULONG)&servers}, {INTA_Enabled, (ULONG)&enabled},
        {INTA_CPUs, (ULONG)&cpus}, {TAG_DONE, 0}
    };

    // APIC messages support rising edges only. A rejected first server
    // must leave the line idle for the subsequent valid registration.
    for (ULONG i = 0; i < sizeof(triggers) / sizeof(triggers[0]); ++i) {
        LONG result = AddInterruptServer(irq, triggers[i], server);

        if (result == INTERR_OK) {
            RemInterruptServer(irq, server);
            return FALSE;
        }

        if (result != INTERR_UNSUPPORTED || GetInterruptAttrsA(irq, get) != 3 || servers || enabled || cpus) {
            return FALSE;
        }
    }

    return TRUE;
}

// Exercise the controller's writable attributes without installing a server
// or programming a device. No hardware delivery can be in flight here.
static BOOL releaseIdleMessages(struct Library* InterruptBase, APTR key)
{
    struct InterruptMessage messages[3];
    const ULONG attrs[] = {INTA_CPUs, INTA_Pending, INTA_Active};
    ULONG value;
    struct TagItem get[] = {{INTA_Enabled, (ULONG)&value}, {TAG_DONE, 0}};

    if (AllocInterruptMessages(key, 3, 0, messages)) {
        return FALSE;
    }

    BOOL configured = TRUE;
    for (ULONG i = 0; i < 3; ++i) {
        struct TagItem set[] = {{attrs[i], 1}, {TAG_DONE, 0}};
        ULONG irq = messages[i].im_Number;

        if (SetInterruptAttrsA(irq, set) != 1 || GetInterruptAttrsA(irq, get) != 1 || value) {
            configured = FALSE;
            break;
        }
    }

    if (FreeInterruptMessages(messages, 3) || !configured) {
        return FALSE;
    }

    // APIC attributes exist only while the message has a vector.
    for (ULONG i = 0; i < 3; ++i) {
        if (GetInterruptAttrsA(messages[i].im_Number, get)) {
            return FALSE;
        }
    }

    return TRUE;
}

static LONG check(struct ExecBase* SysBase, struct DosLibrary* DOSBase, struct Library* InterruptBase)
{
    struct InterruptController* wired = NULL;
    struct InterruptController* local = NULL;
    struct InterruptController* controller = NULL;

    while ((controller = NextInterruptController(controller))) {
        if (controller->ic_Ops->ico_AllocMessages) {
            local = controller;
        } else {
            wired = controller;
        }
    }

    struct InterruptRoute route;
    const ULONG pin[] = {0, 1};

    if (!wired || !local || ResolveInterrupt(wired->ic_Key, pin, 2, &route) ||
        route.ir_Number != wired->ic_FirstNumber || route.ir_Flags != INTF_ACTIVE_LOW ||
        ResolveInterrupt(wired->ic_Key, pin, 1, &route) != INTERR_DEVTREE) {
        return 1;
    }

    struct InterruptMessage messages[4];
    LONG result = AllocInterruptMessages(local->ic_Key, 4, INTMF_BLOCK, messages);

    if (result) {
        return 2;
    }

    LONG stage = 3;
    ULONG irq = messages[0].im_Number;
    volatile ULONG count = 0;
    struct Delivery observer = { .count = &count };
    struct Delivery claimant = { .count = &count, .claim = 1 };
    struct Interrupt first = { .is_Data = &observer, .is_Code = (APTR)recordInterrupt };
    struct Interrupt second = {
        .is_Node.ln_Pri = 10, .is_Data = &claimant, .is_Code = (APTR)recordInterrupt
    };
    struct TagItem set[] = {{INTA_Pending, TRUE}, {TAG_DONE, 0}};

    for (ULONG i = 0; i < 4; ++i) {
        if ((messages[0].im_Data & 3) || messages[i].im_Data != messages[0].im_Data + i ||
            messages[i].im_AddressLow != messages[0].im_AddressLow || messages[i].im_AddressHigh ||
            messages[i].im_Flags != INTF_EDGE) {
            goto release;
        }
    }

    if (!checkOwners(SysBase, InterruptBase, irq)) {
        goto release;
    }

    stage = 4;
    if (!checkMessageTriggers(InterruptBase, irq, &first) || AddInterruptServer(irq, INTF_EDGE, &first)) {
        goto release;
    }

    stage = 5;
    if (FreeInterruptMessages(messages, 4) != INTERR_BUSY ||
        AddInterruptServer(irq, INTF_EDGE | INTF_ACTIVE_LOW, &first) != INTERR_TRIGGER ||
        DisableInterrupt(irq) || SetInterruptAttrsA(irq, set) != 1 ||
        AddInterruptServer(irq, INTF_EDGE, &second)) {
        goto remove_first;
    }

    // The masked request must reach the new chain in priority order.
    // A claim by the higher-priority server must not skip the other one.
    stage = 6;
    if (!count && enablePending(InterruptBase, irq, 2)) {
        Delay(5);
        if (count == 2 && claimant.position == 1 && observer.position == 2) {
            stage = 7;
        }
    }

    // Queue another request before switching back to direct delivery.
    BOOL queued = stage == 7 && !DisableInterrupt(irq) && SetInterruptAttrsA(irq, set) == 1;
    RemInterruptServer(irq, &second);

    if (queued && count == 2 && enablePending(InterruptBase, irq, 1)) {
        Delay(5);
        if (count == 3 && claimant.position == 1 && observer.position == 3) {
            stage = 0;
        }
    }

remove_first:
    RemInterruptServer(irq, &first);
release:
    if (FreeInterruptMessages(messages + 1, 3) || FreeInterruptMessages(messages, 1)) {
        return 8;
    }

    if (stage) {
        return stage;
    }

    if (!releaseIdleMessages(InterruptBase, local->ic_Key)) {
        return 9;
    }

    return 0;
}

LONG __attribute__((used, section(".text.entry"))) entry(void)
{
    struct ExecBase* SysBase;
    __asm__ volatile ("move.l 4.w,%0" : "=a"(SysBase));
    struct DosLibrary* DOSBase = (APTR)OpenLibrary("dos.library", 37);

    if (!DOSBase) {
        return 20;
    }

    struct Library* InterruptBase = OpenLibrary(INTERRUPTNAME, INTERRUPT_VERSION);
    LONG result = 0;

    if (InterruptBase) {
        result = check(SysBase, DOSBase, InterruptBase);
        CloseLibrary(InterruptBase);
    }

    BPTR file = Open("SYS:APICResult", MODE_NEWFILE);
    char failure[] = "FAIL 0\n";

    if (file) {
        if (!InterruptBase || result) {
            failure[5] += result;
            Write(file, failure, 7);
        } else {
            Write(file, (APTR)"PASS\n", 5);
        }

        Close(file);
    }

    CloseLibrary((struct Library*)DOSBase);
    return file && InterruptBase && !result ? 0 : 20;
}
