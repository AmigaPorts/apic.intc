/* SPDX-License-Identifier: MPL-2.0 */
#pragma once

#include <exec/interrupts.h>
#include "registration.h"

// The v1 SDK uses the same struct tags with different layouts. Keep its ABI
// intact and give the core types distinct tags within this module.
#define InterruptMessage CoreMessage
#define InterruptRoute CoreRoute
#ifdef __amigaos4__
#include <interfaces/interrupt.h>
#else
#include <proto/interrupt.h>
#endif
#undef InterruptRoute
#undef InterruptMessage


LONG decodePin(ApicOwner* base, APTR key, const ULONG* cells, ULONG count, ULONG* irq, ULONG* flags);
LONG startLine(ApicOwner* base, ULONG irq, ULONG flags, struct Interrupt* target);
void stopLine(ApicOwner* base, ULONG irq);
void retargetLine(ApicOwner* base, ULONG irq, struct Interrupt* target);
BOOL readLine(ApicOwner* base, ULONG irq, ULONG tag, ULONG* value);
BOOL writeLine(ApicOwner* base, ULONG irq, ULONG tag, ULONG value);
struct InterruptMessage;
struct MessageInterrupts* messageRegistry(ApicOwner* base);
LONG allocateCoreBlock(ApicOwner* base, ULONG count, struct InterruptMessage* messages);
LONG releaseCoreVector(ApicOwner* base, ULONG irq);
