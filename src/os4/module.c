/* SPDX-License-Identifier: MPL-2.0 */
#include "apic_state.h"
#include "module.h"

#include <interfaces/exec.h>

LONG decodePin(ApicOwner* state, APTR key, const ULONG* cells, ULONG count, ULONG* irq, ULONG* flags)
{
    struct InterruptRoute route;
    LONG result = resolveApicInterrupt(state, key, (const UBYTE*)cells, count, &route);

    if (!result) {
        *irq = route.irq;
        *flags = (route.edge ? INTF_EDGE : 0) | (route.active_low ? INTF_ACTIVE_LOW : 0);
    }

    return result;
}

LONG startLine(ApicOwner* state, ULONG irq, ULONG flags, struct Interrupt* target)
{
    struct ApicQueue* queue = state->queue;
    state->exec->Disable();
    UBYTE previous = queue->config[irq];
    queue->config[irq] = (previous & ~IRQ_LOW) | (flags & INTF_ACTIVE_LOW ? IRQ_LOW : 0);

    LONG status = addApicServer(state, irq, queue->pending.priority[irq], !!(flags & INTF_EDGE), target);

    if (status) {
        queue->config[irq] = previous;
    }

    state->exec->Enable();
    return status;
}

void stopLine(ApicOwner* state, ULONG irq)
{
    if (removeApicServer(state, irq, state->queue->handlers[irq])) {
        __builtin_trap();
    }
}

void retargetLine(ApicOwner* state, ULONG irq, struct Interrupt* target)
{
    state->exec->Disable();
    state->queue->handlers[irq] = target;
    state->exec->Enable();
}

BOOL readLine(ApicOwner* state, ULONG irq, ULONG tag, ULONG* value)
{
    struct PendingInterruptState current;
    state->exec->Disable();
    LONG result = getPendingInterruptState(&state->queue->pending, irq, &current);
    state->exec->Enable();

    if (result) {
        return FALSE;
    }

    switch (tag) {
        case INTA_Enabled:
            *value = current.enabled;
            break;
        case INTA_Pending:
            *value = current.pending;
            break;
        case INTA_Active:
            *value = current.active;
            break;
        case INTA_Priority:
            *value = current.priority;
            break;
        case INTA_CPUs:
            *value = current.routed ? 1UL << state->target.cpu : 0;
            break;
        default:
            return FALSE;
    }

    return TRUE;
}

BOOL writeLine(ApicOwner* state, ULONG irq, ULONG tag, ULONG value)
{
    switch (tag) {
        case INTA_Enabled:
            return !changeApicInterrupt(state, irq, INTERRUPT_ENABLED, !!value);
        case INTA_Pending:
            return !changeApicInterrupt(state, irq, INTERRUPT_PENDING, !!value);
        case INTA_Active:
            return !changeApicInterrupt(state, irq, INTERRUPT_ACTIVE, !!value);
        case INTA_Priority:
            return value <= 255 && !changeApicInterrupt(state, irq, INTERRUPT_PRIORITY, value);
        case INTA_CPUs:
            return (!value || value == (1UL << state->target.cpu)) &&
                !changeApicInterrupt(state, irq, INTERRUPT_ROUTED, !!value);
        default:
            return FALSE;
    }
}

struct MessageInterrupts* messageRegistry(ApicOwner* state)
{
    return &state->queue->messages;
}

LONG allocateCoreBlock(ApicOwner* state, ULONG count, struct InterruptMessage* messages)
{
    state->exec->Disable();
    LONG result = allocateApicMessages(state, count, messages);

    if (!result) {
        splitMessageBlock(&state->queue->messages, messages[0].irq, count);
    }

    state->exec->Enable();
    return result;
}

LONG releaseCoreVector(ApicOwner* state, ULONG irq)
{
    struct ApicQueue* queue = state->queue;
    LONG status = GIC400_ERR_NOT_READY;
    state->exec->Disable();

    if (!queue->handlers[irq]) {
        status = freeCoreMessage(&queue->messages, &queue->vectors, &state->local, &queue->pending, irq);
    }

    if (!status) {
        queue->config[irq] = 0;
    }

    state->exec->Enable();
    return status;
}
