/* SPDX-License-Identifier: MPL-2.0 */
// Independent implementation of the documented CIA resource API on native PC
// interrupts. No CIA register or timer hardware is reproduced.
#include <stddef.h>
#include <exec/execbase.h>
#include <exec/interrupts.h>
#include <exec/libraries.h>
#include <exec/resident.h>
#include <hardware/intbits.h>
#define __NOLIBBASE__
#define EXEC_BASE_NAME (*(struct ExecBase**)4UL)
#include <proto/exec.h>
#define INTERRUPT_BASE_NAME (base->interrupt_library)
#include <proto/interrupt.h>

struct CiaVector {
    struct Interrupt* owner;
    APTR data;
    VOID (*code)();
};

struct PcCiaBase {
    struct Library resource;
    struct Node init_node;
    struct Library* interrupt_library;
    struct Interrupt server, notification;
    ULONG irq;
    struct CiaVector vectors[5];
    UBYTE enabled, pending, active, source;
};

LONG __attribute__((used, section(".text.entry"))) doNotExecute(void)
{
    return -1;
}

extern const UBYTE rom_end;

static APTR resourceInit(ULONG seglist asm("a0"), struct ExecBase* exec_base asm("a6"));

static const char init_name[] = "PC cia.resource initialization";
static const char module_name[] = LIBRARY_NAME;
static const char ciaa_name[] = "ciaa.resource";
static const char ciab_name[] = "ciab.resource";
static const char resource_id[] = VERSION_STRING;

const struct Resident ciaResident
    __attribute__((used)) = {RTC_MATCHWORD, (struct Resident*)&ciaResident, (APTR)&rom_end, RTF_COLDSTART,
        LIBRARY_VERSION, NT_RESOURCE, 80, (APTR)module_name, (APTR)resource_id, (APTR)resourceInit};

// The interrupt library owns local pending state and native delivery. All
// hardware discovery, acknowledgement and wakeup stay behind its public API.
static void notify(struct PcCiaBase* base)
{
    if (base->pending & base->enabled) {
        SetIntPending(base->irq);
    } else {
        ClearIntPending(base->irq);
    }
}

static struct Interrupt* addVector(
    WORD bit asm("d0"), struct Interrupt* interrupt asm("a1"), struct PcCiaBase* base asm("a6"))
{
    if ((UWORD)bit >= 5 || !interrupt || !interrupt->is_Code) {
        return (APTR)-1;
    }

    Disable();
    struct CiaVector* vector = &base->vectors[bit];
    struct Interrupt* owner = vector->owner;

    if (!owner) {
        vector->owner = interrupt;
        vector->data = interrupt->is_Data;
        vector->code = interrupt->is_Code;
        base->enabled |= 1u << bit;
        notify(base);
    }

    Enable();

    return owner;
}

static void remVector(WORD bit asm("d0"), struct Interrupt* interrupt asm("a1"), struct PcCiaBase* base asm("a6"))
{
    if ((UWORD)bit >= 5) {
        return;
    }

    Disable();
    struct CiaVector* vector = &base->vectors[bit];

    if (vector->owner == interrupt) {
        base->enabled &= ~(1u << bit);
        vector->owner = NULL;
        vector->data = NULL;
        vector->code = NULL;
        notify(base);
    }

    Enable();
}

static WORD ableICR(WORD mask asm("d0"), struct PcCiaBase* base asm("a6"))
{
    Disable();
    UBYTE old = base->enabled;

    if (mask & 0x80) {
        base->enabled |= mask & 0x1f;
    } else {
        base->enabled &= ~(mask & 0x1f);
    }

    notify(base);
    Enable();

    return old;
}

static WORD setICR(WORD mask asm("d0"), struct PcCiaBase* base asm("a6"))
{
    Disable();
    UBYTE old = base->pending | base->active;

    if (mask & 0x80) {
        base->pending |= mask & 0x1f;
    } else {
        base->pending &= ~(mask & 0x1f);
        base->active &= ~(mask & 0x1f);
    }

    notify(base);
    Enable();

    return old;
}

static void callVector(struct CiaVector* vector)
{
    register APTR data asm("a1") = vector->data;
    register VOID (*code)() asm("a5") = vector->code;

    __asm__ volatile("jsr (a5)" : "+r"(data), "+r"(code) : : "d0", "d1", "a0", "cc", "memory");
}

static ULONG dispatch(struct PcCiaBase* base asm("a1"))
{
    do {
        Disable();
        UBYTE selected = base->pending & base->enabled;
        base->pending &= ~selected;
        base->active = selected;
        notify(base);
        Enable();

        if (!selected) {
            break;
        }

        // Snapshot the selected bits, retaining them in SetICR's status until
        // after their callbacks. A callback's new requests use pending instead.
        for (unsigned bit = 0; bit < 5; ++bit) {
            if ((selected & (1u << bit)) && base->vectors[bit].owner) {
                callVector(&base->vectors[bit]);
            }
        }

        Disable();
        base->active = 0;
        notify(base);
        Enable();

        // CIA-A drains arrivals in its server. CIA-B returns from its
        // pass, allowing a newly asserted request another native level-6 entry.
    } while (base->source == INTB_PORTS);

    return 0; // Other servers on the Exec chain still run.
}

static ULONG notifyResource(struct PcCiaBase* base asm("a1"))
{
    if (base->source == INTB_EXTER) {
        return dispatch(base);
    }

    // Preserve Exec's PORTS server list, including other registered servers.
    // A0 is the original interrupt ABI value only; no custom registers are read.
    struct IntVector* vector = &EXEC_BASE_NAME->IntVects[INTB_PORTS];
    register APTR data asm("a1") = vector->iv_Data;
    register VOID (*code)() asm("a5") = vector->iv_Code;
    register struct ExecBase* exec_base asm("a6") = EXEC_BASE_NAME;
    register ULONG bits asm("d1") = INTF_PORTS;
    register APTR custom asm("a0") = (APTR)0xdff000;

    __asm__ volatile("jsr (a5)"
        : "+r"(data), "+r"(code), "+r"(exec_base), "+r"(bits), "+r"(custom)
        :
        : "d0", "cc", "memory");

    // A preceding PORTS server may claim the chain before CIA-A runs. Keep
    // its request asserted until the resource masks or consumes the bits.
    Disable();
    notify(base);
    Enable();

    return 0;
}

static BOOL registerNotification(struct PcCiaBase* base)
{
    // These are the public API's local private IDs, not hardware vectors or
    // physical addresses. Registration arbitrates ownership with other clients.
    for (ULONG irq = 16; irq < 32; ++irq) {
        LONG result = AddIntServerEx(irq, 32, TRUE, &base->notification);

        if (result == GIC400_ERR_ALREADY_REGISTERED) {
            continue;
        }

        if (result) {
            return FALSE;
        }

        base->irq = irq;
        ClearIntPending(irq);
        ClearIntActive(irq);

        return TRUE;
    }

    return FALSE;
}

static void unregisterNotification(struct PcCiaBase* base)
{
    if (base && base->irq) {
        RemIntServerEx(base->irq, &base->notification);
        ClearIntPending(base->irq);
        base->irq = 0;
    }
}

static const APTR function_table[] = {(APTR)addVector, (APTR)remVector, (APTR)ableICR, (APTR)setICR, (APTR)-1};

static struct PcCiaBase* createResource(const char* name, unsigned source, struct Library* library)
{
    struct PcCiaBase* base = (void*)MakeLibrary((APTR)function_table, NULL, NULL, sizeof(*base), 0);

    if (base) {
        base->resource.lib_Node.ln_Type = NT_RESOURCE;
        base->resource.lib_Node.ln_Name = (char*)name;
        base->resource.lib_Flags = LIBF_SUMUSED | LIBF_CHANGED;
        base->resource.lib_Version = LIBRARY_VERSION;
        base->resource.lib_Revision = LIBRARY_REVISION;
        base->resource.lib_IdString = (STRPTR)resource_id;

        base->interrupt_library = library;
        base->source = source;

        base->server.is_Node.ln_Type = NT_INTERRUPT;
        base->server.is_Node.ln_Pri = 120;
        base->server.is_Node.ln_Name = (char*)name;
        base->server.is_Data = base;
        base->server.is_Code = (APTR)dispatch;

        base->notification.is_Node.ln_Type = NT_INTERRUPT;
        base->notification.is_Node.ln_Name = (char*)name;
        base->notification.is_Data = base;
        base->notification.is_Code = (APTR)notifyResource;
    }

    return base;
}

static void freeResource(struct PcCiaBase* base)
{
    if (base) {
        ULONG negative = base->resource.lib_NegSize;
        FreeMem((UBYTE*)base - negative, negative + base->resource.lib_PosSize);
    }
}

static APTR resourceInit(ULONG seglist asm("a0"), struct ExecBase* exec_base asm("a6"))
{
    (void)seglist;
    (void)exec_base;

    Forbid();
    APTR result = NULL;
    struct Node* initialized = OpenResource(init_name);

    if (initialized) {
        result = (UBYTE*)initialized - offsetof(struct PcCiaBase, init_node);
        goto done;
    }

    if (OpenResource(ciaa_name) || OpenResource(ciab_name)) {
        goto done;
    }

    struct Library* library = OpenLibrary("interrupt.library", 1);

    if (!library) {
        goto done;
    }

    struct PcCiaBase* ciaa = createResource(ciaa_name, INTB_PORTS, library);
    struct PcCiaBase* ciab = createResource(ciab_name, INTB_EXTER, library);

    if (!ciaa || !ciab) {
        goto failed;
    }

    Disable();

    if (!registerNotification(ciaa) || !registerNotification(ciab)) {
        unregisterNotification(ciab);
        unregisterNotification(ciaa);
        Enable();
        goto failed;
    }

    AddIntServer(INTB_PORTS, &ciaa->server);
    AddResource(ciaa);
    AddResource(ciab);

    ciaa->init_node.ln_Type = NT_RESOURCE;
    ciaa->init_node.ln_Name = (char*)init_name;
    AddResource(&ciaa->init_node);

    Enable();
    result = ciaa;
    // Resources live for the system lifetime. Keep their shared dependency open.
    goto done;

failed:
    freeResource(ciab);
    freeResource(ciaa);
    CloseLibrary(library);

done:
    Permit();

    return result;
}
