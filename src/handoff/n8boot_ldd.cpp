/*
 * n8boot_ldd.cpp — Kernel-side LDD for Nokia N8 Linux handoff
 *
 * This logical device driver runs in supervisor mode inside the Symbian
 * EKA2 kernel. It provides:
 *
 *   1. Physical memory write access (memcpy to arbitrary physical addresses
 *      via the kernel's linear section mapping)
 *   2. The actual boot sequence: copy payloads, flush caches, jump
 *
 * The user-side n8boot.exe loads files, then calls this LDD's DoControl
 * which runs in supervisor mode and never returns.
 *
 * RapuYama linear mapping:
 *   Physical 0x10000000-0x1FFFFFFF → Virtual 0xC0000000-0xCFFFFFFF
 *   (confirmed on E6, expected same on N8 — same SoC)
 *   Offset: virt = phys - 0x10000000 + 0xC0000000 = phys + 0xB0000000
 *
 * Capabilities required: AllFiles, TCB, CommDD, PowerMgmt, MultimediaDD,
 *   ReadDeviceData, WriteDeviceData, DRM, TrustedUI, ProtServ,
 *   DiskAdmin, NetworkControl, AllFiles, SwEvent, NetworkServices,
 *   LocalServices, ReadUserData, WriteUserData, Location, SurroundingsDD,
 *   UserEnvironment
 * (In practice on CFW: all capabilities are granted)
 *
 * BUILD: Part of n8boot.mmp, compiled as n8boot_ldd.ldd
 */

#include <kernel/kern_priv.h>
#include <kernel/cache.h>
#include <platform.h>
#include <e32ver.h>

/* ── Constants ────────────────────────────────────────────────────── */

_LIT(KN8BootLddName, "n8boot_ldd");

/* Physical→Virtual offset for the linear section mapping.
 * On RapuYama: VA = PA + 0xB0000000 (wraps in 32-bit arithmetic).
 * i.e., PA 0x11600000 → VA 0xC1600000 */
static const TUint32 KPhysToVirtOffset = 0xB0000000;

/* Control operations */
enum TN8BootControl
{
    EN8BootLinux = 0,       // Load and boot Linux (never returns)
    EN8BootPetWatchdog = 1, // Pet the SoC + PMIC watchdogs
    EN8BootWritePhys = 2,   // Write data to a physical address
};

/* Boot parameters passed from user side */
struct TN8BootParams
{
    const TUint8* iKernelData;
    TInt          iKernelSize;
    TUint32       iKernelPhys;

    const TUint8* iDtbData;
    TInt          iDtbSize;
    TUint32       iDtbPhys;

    const TUint8* iInitrdData;
    TInt          iInitrdSize;
    TUint32       iInitrdPhys;

    TUint32       iTrampolinePhys;
};

/* ── Trampoline binary (from n8boot_asm.S) ────────────────────────── */
extern "C" void n8boot_trampoline(TUint32 kernel_phys, TUint32 dtb_phys);
extern "C" TUint32 n8boot_trampoline_size;

/* ── Helper: physical address → kernel virtual address ────────────── */
static inline TUint8* PhysToVirt(TUint32 aPhys)
{
    return reinterpret_cast<TUint8*>(aPhys + KPhysToVirtOffset);
}

/* ── Helper: pet SoC watchdog ─────────────────────────────────────── */
static void PetSocWatchdog()
{
    /*
     * SoC WDT at 0x200336C4 area.
     * Pet sequence (from rapuyama_wdt.c):
     *   writel(0xAAAA, base + WSPR)   // start unlock
     *   while (readl(base + WWPS) & 0x10) {}  // wait
     *   writel(0x5555, base + WSPR)   // complete unlock
     *   while (readl(base + WWPS) & 0x10) {}  // wait
     *
     * WSPR offset = 0x48, WWPS offset = 0x34 relative to WDT base.
     * WDT base = 0x200336C4 is actually WSPR directly on RapuYama.
     * Adjust if needed on real hardware.
     */
    volatile TUint32* wspr = reinterpret_cast<volatile TUint32*>(
        PhysToVirt(0x200336C4));
    volatile TUint32* wwps = reinterpret_cast<volatile TUint32*>(
        PhysToVirt(0x200336C4 - 0x48 + 0x34));

    *wspr = 0xAAAA;
    while (*wwps & 0x10) {}
    *wspr = 0x5555;
    while (*wwps & 0x10) {}
}

/* ── Helper: pet PMIC watchdog ────────────────────────────────────── */
static void PetPmicWatchdog()
{
    /*
     * PMIC watchdog via CBUS: dev1 (0x20030700) register 0x17.
     * Writing 0x01 to the register pets it (48s timeout).
     * CBUS access is memory-mapped on RapuYama.
     */
    volatile TUint8* reg = reinterpret_cast<volatile TUint8*>(
        PhysToVirt(0x20030700 + 0x17));
    *reg = 0x01;
}

/* ── LDD factory ──────────────────────────────────────────────────── */

class DN8BootFactory : public DLogicalDevice
{
public:
    DN8BootFactory();
    virtual TInt Install();
    virtual void GetCaps(TDes8& aDes) const;
    virtual TInt Create(DLogicalChannelBase*& aChannel);
};

/* ── LDD channel (the actual device driver instance) ──────────────── */

class DN8BootChannel : public DLogicalChannelBase
{
public:
    DN8BootChannel();
    virtual ~DN8BootChannel();
    virtual TInt DoCreate(TInt aUnit, const TDesC8* anInfo, const TVersion& aVer);
    virtual TInt Request(TInt aReqNo, TAny* a1, TAny* a2);

private:
    void DoBootLinux(const TN8BootParams& aParams);
    void DoWritePhys(TUint32 aPhysAddr, const TUint8* aData, TInt aSize);
};

/* ── Factory implementation ───────────────────────────────────────── */

DN8BootFactory::DN8BootFactory()
{
    iVersion = TVersion(1, 0, 0);
    iParseMask = 0;
    iUnitsMask = 0;
}

TInt DN8BootFactory::Install()
{
    return SetName(&KN8BootLddName);
}

void DN8BootFactory::GetCaps(TDes8& /*aDes*/) const
{
}

TInt DN8BootFactory::Create(DLogicalChannelBase*& aChannel)
{
    aChannel = new DN8BootChannel;
    return aChannel ? KErrNone : KErrNoMemory;
}

/* ── Channel implementation ───────────────────────────────────────── */

DN8BootChannel::DN8BootChannel()
{
}

DN8BootChannel::~DN8BootChannel()
{
}

TInt DN8BootChannel::DoCreate(TInt /*aUnit*/, const TDesC8* /*anInfo*/,
                               const TVersion& /*aVer*/)
{
    return KErrNone;
}

TInt DN8BootChannel::Request(TInt aReqNo, TAny* a1, TAny* /*a2*/)
{
    switch (aReqNo)
    {
    case EN8BootLinux:
    {
        /* a1 points to TN8BootParams in user address space.
         * We're in supervisor mode here — we can read it directly
         * since the calling thread's address space is still active. */
        TN8BootParams params;
        kumemget(&params, a1, sizeof(params));
        DoBootLinux(params);
        return KErrNone; // unreachable
    }
    case EN8BootPetWatchdog:
    {
        PetSocWatchdog();
        PetPmicWatchdog();
        return KErrNone;
    }
    case EN8BootWritePhys:
    {
        /* a1 = phys addr, a2 = { data, size } — simplified */
        return KErrNotSupported; // use EN8BootLinux for the full sequence
    }
    default:
        return KErrNotSupported;
    }
}

void DN8BootChannel::DoWritePhys(TUint32 aPhysAddr, const TUint8* aData,
                                  TInt aSize)
{
    TUint8* dest = PhysToVirt(aPhysAddr);
    kumemget(dest, aData, aSize);
}

void DN8BootChannel::DoBootLinux(const TN8BootParams& aParams)
{
    Kern::Printf("[n8boot_ldd] ══════════════════════════════════");
    Kern::Printf("[n8boot_ldd] BOOT SEQUENCE START");
    Kern::Printf("[n8boot_ldd] ══════════════════════════════════");

    /* ── 1. Disable all Symbian interrupts ── */
    NKern::DisableAllInterrupts();

    /* ── 2. Pet watchdogs (buy maximum time for Linux boot) ── */
    PetSocWatchdog();
    PetPmicWatchdog();
    Kern::Printf("[n8boot_ldd] Watchdogs petted");

    /* ── 3. Copy kernel to physical RAM ── */
    Kern::Printf("[n8boot_ldd] Copying kernel (%d bytes) → 0x%08X",
                 aParams.iKernelSize, aParams.iKernelPhys);
    TUint8* kernDest = PhysToVirt(aParams.iKernelPhys);
    kumemget(kernDest, aParams.iKernelData, aParams.iKernelSize);

    /* ── 4. Copy DTB to physical RAM ── */
    Kern::Printf("[n8boot_ldd] Copying DTB (%d bytes) → 0x%08X",
                 aParams.iDtbSize, aParams.iDtbPhys);
    TUint8* dtbDest = PhysToVirt(aParams.iDtbPhys);
    kumemget(dtbDest, aParams.iDtbData, aParams.iDtbSize);

    /* ── 5. Copy initramfs to physical RAM (if present) ── */
    if (aParams.iInitrdSize > 0)
    {
        Kern::Printf("[n8boot_ldd] Copying initramfs (%d bytes) → 0x%08X",
                     aParams.iInitrdSize, aParams.iInitrdPhys);
        TUint8* initrdDest = PhysToVirt(aParams.iInitrdPhys);
        kumemget(initrdDest, aParams.iInitrdData, aParams.iInitrdSize);
    }

    /* ── 6. Copy trampoline to its physical address ── */
    Kern::Printf("[n8boot_ldd] Copying trampoline (%d bytes) → 0x%08X",
                 n8boot_trampoline_size, aParams.iTrampolinePhys);
    TUint8* trampDest = PhysToVirt(aParams.iTrampolinePhys);
    memcpy(trampDest, (const void*)&n8boot_trampoline,
           n8boot_trampoline_size);

    /* ── 7. Final watchdog pet ── */
    PetSocWatchdog();
    PetPmicWatchdog();

    /* ── 8. Jump to trampoline ──
     * The trampoline is now at iTrampolinePhys in physical RAM.
     * We're still in supervisor mode with MMU on.
     * The trampoline virtual address = PhysToVirt(iTrampolinePhys).
     * It will disable the MMU and jump to the kernel. */
    Kern::Printf("[n8boot_ldd] JUMPING TO TRAMPOLINE — GOODBYE SYMBIAN");

    typedef void (*TrampolineFunc)(TUint32 kernelPhys, TUint32 dtbPhys);
    TrampolineFunc trampoline = reinterpret_cast<TrampolineFunc>(
        PhysToVirt(aParams.iTrampolinePhys));

    /* POINT OF NO RETURN */
    trampoline(aParams.iKernelPhys, aParams.iDtbPhys);

    /* Unreachable */
    for (;;) {}
}

/* ── LDD entry point ──────────────────────────────────────────────── */

DECLARE_STANDARD_LDD()
{
    return new DN8BootFactory;
}
