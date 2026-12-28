/* SPDX-License-Identifier: MPL-2.0 */
#pragma once
#include "pending.h"
#include "vector.h"
#include <libraries/gic400.h>

// A legacy block starts with its size (1..32). A v2 vector is individually
// releasable, but it does not belong to a legacy block of size one.
enum { MESSAGE_CORE = 254, MESSAGE_CONTINUATION = 255 };

struct MessageInterrupts {
    unsigned first_irq, blocks;
    uint8_t allocation[INTERRUPT_IRQ_LIMIT];
    uint32_t retiring[INTERRUPT_WORDS];
};

// Initialize above all firmware-described wired IRQs. The owner retains this
// registry alongside its vector map and pending queue, and excludes native
// arrivals and all other users while allocating/releasing. No device access.
int32_t initMessageInterrupts(unsigned first_irq, struct MessageInterrupts* messages);
static inline bool isMessageInterrupt(const struct MessageInterrupts* messages, unsigned irq)
{
    return messages && irq >= messages->first_irq && irq < INTERRUPT_IRQ_LIMIT && messages->allocation[irq];
}

// Exact power-of-two block (1..32), consecutive and naturally aligned native
// vectors. Use only idle, unbound vectors in the owner's DT-derived bitmap.
// The destination is an explicit xAPIC physical ID, never inferred from IRQs.
// Failure preserves maps, queue, registry and output. Success publishes disabled,
// unrouted IRQs and fixed/edge message values; no device or APIC register writes.
int32_t allocateMessageInterrupts(struct MessageInterrupts* messages, struct InterruptVectors* vectors,
    const struct LocalApic* apic, struct PendingInterrupts* pending, unsigned destination,
    unsigned count, struct InterruptMessage* result);

// Exact original block only. The caller has removed handlers and quiesced the
// device, so no message can still be in flight. Reject pending, active/running,
// enabled or routed IRQs and APIC delivery without partially freeing the block.
int32_t freeMessageInterrupts(struct MessageInterrupts* messages, struct InterruptVectors* vectors,
    const struct LocalApic* apic, struct PendingInterrupts* pending, unsigned first_irq, unsigned count);

// Only the v2 controller may return a split vector, after its last server leaves.
int32_t freeCoreMessage(struct MessageInterrupts* messages, struct InterruptVectors* vectors,
    const struct LocalApic* apic, struct PendingInterrupts* pending, unsigned irq);

// interrupt.library may release individual lines from an aligned MSI block.
// The caller holds the same exclusion used to allocate the block.
static inline void splitMessageBlock(struct MessageInterrupts* registry, unsigned first, unsigned count)
{
    registry->blocks += count - 1;

    for (unsigned i = 0; i < count; ++i) {
        registry->allocation[first + i] = MESSAGE_CORE;
    }
}

// The v2 core has removed the last server, but diagnostic attributes can
// still be set even on a line that never had one. Discard only software
// state under the controller lock. A running callback owns its completion.
static inline void clearIdleMessage(struct PendingInterrupts* pending, unsigned irq)
{
    unsigned bank = irq / 32;
    uint32_t bit = UINT32_C(1) << (irq & 31);

    if ((pending->running[bank] | pending->enabled[bank]) & bit) {
        return;
    }

    pending->routed[bank] &= ~bit;
    pending->pending[bank] &= ~bit;
    pending->active[bank] &= ~bit;
}
