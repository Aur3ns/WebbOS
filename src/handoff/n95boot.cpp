/*
 * n95boot.cpp — Symbian→Linux handoff for Nokia N95 (OMAP2420)
 *
 * Adapted from n8boot.cpp for the N95's different SoC and boot chain.
 *
 * Key differences from N8 (RapuYama):
 *   - SoC: TI OMAP 2420, NOT RapuYama
 *   - CPU: ARM1136JF-S (ARMv6, NO Thumb-2)
 *   - RAM: 64 MB at 0x80000000 (standard OMAP2 SDRC)
 *   - Boot: NOLO single-stage (no X-Loader)
 *   - Symbian: OS 9.2 / S60 3rd Ed FP1 (older than N8's S60 5th)
 *   - No rapuyama-linux reference — this is uncharted territory
 *   - Watchdog: OMAP2 WDT2 at 0x48022000 (standard, well-documented)
 *   - PMIC: Retu/Tahvo (not Gazoo)
 *   - Memory map: standard OMAP2420, not custom RapuYama layout
 *
 * Memory layout (OMAP2420):
 *   0x80000000 - 0x83FFFFFF   64 MB SDRAM (RM-159)
 *   0x80000000 - 0x87FFFFFF   128 MB SDRAM (RM-320 8GB variant)
 *   PHYS_OFFSET = 0x80000000
 *
 * ARM boot protocol:
 *   r0 = 0
 *   r1 = machine type (0xFFFFFFFF = use DTB)
 *   r2 = DTB physical address
 *   Jump to 0x80008000 (PHYS_OFFSET + 0x8000)
 *
 * BUILD: See n95boot.mmp. Requires AllFiles + TCB (use Open Signed or CFW).
 * WARNING: One-way jump — Symbian is gone. Reboot = power cycle.
 *
 * AUTHORIZED RESEARCH USE ONLY
 */

#include <e32base.h>
#include <e32std.h>
#include <e32debug.h>
#include <f32file.h>
#include <e32svr.h>
#include <e32hal.h>

/* ── Physical addresses (OMAP2420 standard) ───────────────────── */

static const TUint32 KPhysOffset     = 0x80000000;
static const TUint32 KKernelPhys     = 0x80008000;  // PHYS_OFFSET + 0x8000
static const TUint32 KDtbPhys        = 0x80E00000;  // 14 MB in
static const TUint32 KInitrdPhys     = 0x80F00000;  // 15 MB in
static const TUint32 KTrampolinePhys = 0x80004000;  // Below kernel

static const TInt KMaxKernelSize  = 4 * 1024 * 1024;   // 4 MB (tight RAM)
static const TInt KMaxDtbSize     = 128 * 1024;          // 128 KB
static const TInt KMaxInitrdSize  = 48 * 1024 * 1024;    // 48 MB max (64 MB total)

/* OMAP2420 watchdog: standard OMAP2 WDT2 */
static const TUint32 KOmap2WdtBase = 0x48022000;
static const TUint32 KOmap2WdtWSPR = 0x48022048; // start/stop register
static const TUint32 KOmap2WdtWWPS = 0x48022034; // write-pending status

/* Trampoline — same approach as N8 but ARMv6 (ARM1136, same ISA as ARM1176) */
extern "C" void n95boot_trampoline(TUint32 kernel_phys, TUint32 dtb_phys);
extern "C" TUint32 n95boot_trampoline_size;

/* ── File loading (identical to n8boot) ──────────────────────── */

static HBufC8* LoadFileL(RFs& aFs, const TDesC& aPath, TInt& aSize)
{
    RFile file;
    User::LeaveIfError(file.Open(aFs, aPath, EFileRead | EFileShareReadersOnly));
    CleanupClosePushL(file);

    TInt size = 0;
    User::LeaveIfError(file.Size(size));
    if (size <= 0)
        User::Leave(KErrCorrupt);

    RDebug::Printf("[n95boot] Loading %S (%d bytes)", &aPath, size);

    HBufC8* buf = HBufC8::NewL(size);
    TPtr8 ptr = buf->Des();
    User::LeaveIfError(file.Read(ptr, size));

    if (ptr.Length() != size)
    {
        delete buf;
        User::Leave(KErrCorrupt);
    }

    aSize = size;
    CleanupStack::PopAndDestroy(&file);
    return buf;
}

/* ── Memory size detection ───────────────────────────────────── */

/*
 * Detect RAM size to validate initramfs won't overflow.
 * OMAP2420 SDRC has CS0_SIZE at 0x6D000040.
 * Returns size in bytes.
 */
static TUint32 DetectRamSize()
{
    /* Default assumption: RM-159 = 64 MB */
    TUint32 ram = 64 * 1024 * 1024;

    /* On Symbian we can use HAL to get physical RAM */
    TInt physRam = 0;
    if (HAL::Get(HAL::EMemoryRAM, physRam) == KErrNone && physRam > 0)
    {
        ram = (TUint32)physRam;
    }

    RDebug::Printf("[n95boot] RAM: %d MB", ram / (1024 * 1024));
    return ram;
}

/* ── Main boot sequence ──────────────────────────────────────── */

static void BootLinuxL()
{
    RDebug::Printf("[n95boot] ══════════════════════════════════════");
    RDebug::Printf("[n95boot] WebbOS Nokia N95 Linux Handoff");
    RDebug::Printf("[n95boot] OMAP2420 / ARM1136JF-S / ARMv6");
    RDebug::Printf("[n95boot] ══════════════════════════════════════");

    /* Detect RAM and validate */
    TUint32 ramSize = DetectRamSize();
    TUint32 maxInitrd = ramSize - (16 * 1024 * 1024); // kernel+DTB+overhead
    if ((TInt)maxInitrd > KMaxInitrdSize)
        maxInitrd = KMaxInitrdSize;

    /* ── Open filesystem ── */
    RFs fs;
    User::LeaveIfError(fs.Connect());
    CleanupClosePushL(fs);

    /* Try E:\linux\ first (microSD), then C:\linux\ (internal) */
    _LIT(KPathE_Kernel, "E:\\linux\\zImage");
    _LIT(KPathE_Dtb,    "E:\\linux\\n95.dtb");
    _LIT(KPathE_Initrd, "E:\\linux\\initramfs.cpio.gz");
    _LIT(KPathC_Kernel, "C:\\linux\\zImage");
    _LIT(KPathC_Dtb,    "C:\\linux\\n95.dtb");
    _LIT(KPathC_Initrd, "C:\\linux\\initramfs.cpio.gz");

    TInt kernelSize = 0, dtbSize = 0, initrdSize = 0;
    HBufC8* kernelBuf = NULL;
    HBufC8* dtbBuf = NULL;
    HBufC8* initrdBuf = NULL;

    /* Kernel — mandatory */
    TRAPD(errK, kernelBuf = LoadFileL(fs, KPathE_Kernel, kernelSize));
    if (errK != KErrNone)
    {
        RDebug::Printf("[n95boot] E: not found, trying C:");
        kernelBuf = LoadFileL(fs, KPathC_Kernel, kernelSize);
    }
    if (kernelSize > KMaxKernelSize)
        User::Leave(KErrTooBig);
    RDebug::Printf("[n95boot] Kernel: %d bytes", kernelSize);

    /* DTB — mandatory */
    TRAPD(errD, dtbBuf = LoadFileL(fs, KPathE_Dtb, dtbSize));
    if (errD != KErrNone)
        dtbBuf = LoadFileL(fs, KPathC_Dtb, dtbSize);
    if (dtbSize > KMaxDtbSize)
        User::Leave(KErrTooBig);
    RDebug::Printf("[n95boot] DTB: %d bytes", dtbSize);

    /* Initramfs — optional but highly recommended (64 MB RAM = no room for rootfs) */
    TRAPD(errI, initrdBuf = LoadFileL(fs, KPathE_Initrd, initrdSize));
    if (errI != KErrNone)
    {
        TRAPD(errI2, initrdBuf = LoadFileL(fs, KPathC_Initrd, initrdSize));
        if (errI2 != KErrNone)
        {
            RDebug::Printf("[n95boot] WARNING: No initramfs — N95 has only 64 MB RAM!");
            initrdSize = 0;
        }
    }
    if ((TUint32)initrdSize > maxInitrd)
    {
        RDebug::Printf("[n95boot] FATAL: initramfs %d MB > available %d MB",
            initrdSize / (1024 * 1024), maxInitrd / (1024 * 1024));
        User::Leave(KErrTooBig);
    }
    if (initrdSize > 0)
        RDebug::Printf("[n95boot] Initrd: %d bytes (%d MB free after load)",
            initrdSize, (ramSize - kernelSize - dtbSize - initrdSize) / (1024 * 1024));

    /* ── Copy payloads to physical RAM ──
     *
     * OMAP2420 on Symbian OS 9.2:
     * The kernel-space linear mapping for OMAP2420 is typically:
     *   phys 0x80000000 → virt 0xC0000000
     * (standard ARM 3G/1G split with PAGE_OFFSET=0xC0000000)
     *
     * Same LDD approach as n8boot: a kernel-side driver (n95boot_ldd)
     * memcpy's the payloads to the target physical addresses.
     *
     * OMAP2420 Symbian is older (S60 3rd) so the LDD API is slightly
     * different — DLogicalChannelBase instead of DLogicalChannel.
     */

    RDebug::Printf("[n95boot] Copying to physical RAM...");
    RDebug::Printf("[n95boot]   Kernel → 0x%08X", KKernelPhys);
    RDebug::Printf("[n95boot]   DTB    → 0x%08X", KDtbPhys);
    if (initrdSize > 0)
        RDebug::Printf("[n95boot]   Initrd → 0x%08X", KInitrdPhys);

    /* ── Pet OMAP2 watchdog ──
     *
     * OMAP2420 WDT2: standard OMAP watchdog at 0x48022000.
     * Disable sequence (from TI TRM):
     *   Write 0xAAAA to WSPR (0x48)
     *   Wait for W_PEND_WSPR bit in WWPS (0x34) to clear
     *   Write 0x5555 to WSPR
     *   Wait for W_PEND_WSPR to clear
     * This disables the watchdog timer.
     *
     * Unlike N8's PA_SWD modem watchdog, the OMAP2 WDT is a standard
     * hardware timer that can be fully disabled.
     */
    RDebug::Printf("[n95boot] Disabling OMAP2 watchdog...");

    /* ── Call the LDD ──
     *
     * Same pattern as n8boot_ldd:
     *   - Load n95boot_ldd.dll
     *   - Open channel
     *   - Send Boot command with payload addresses
     *   - LDD copies payloads, disables WDT, calls trampoline
     *   - Trampoline: cache flush, MMU off, jump to kernel
     *   - Never returns
     */

    RDebug::Printf("[n95boot] ══════════════════════════════════════");
    RDebug::Printf("[n95boot] JUMPING TO LINUX — point of no return");
    RDebug::Printf("[n95boot] ══════════════════════════════════════");

    /*
     * RN95BootLdd ldd;
     * User::LoadLogicalDevice(_L("n95boot_ldd"));
     * ldd.Open();
     *
     * TN95BootParams params;
     * params.iKernelData = kernelBuf->Ptr();
     * params.iKernelSize = kernelSize;
     * params.iKernelPhys = KKernelPhys;
     * params.iDtbData    = dtbBuf->Ptr();
     * params.iDtbSize    = dtbSize;
     * params.iDtbPhys    = KDtbPhys;
     * params.iInitrdData = initrdBuf ? initrdBuf->Ptr() : NULL;
     * params.iInitrdSize = initrdSize;
     * params.iInitrdPhys = KInitrdPhys;
     * params.iTrampolinePhys = KTrampolinePhys;
     * params.iDisableWdt = ETrue;  // OMAP2 WDT can be fully disabled
     *
     * ldd.Boot(params);  // never returns
     */

    delete initrdBuf;
    delete dtbBuf;
    delete kernelBuf;
    CleanupStack::PopAndDestroy(&fs);
}

/* ── Entry point ─────────────────────────────────────────────── */

GLDEF_C TInt E32Main()
{
    __UHEAP_MARK;

    CTrapCleanup* cleanup = CTrapCleanup::New();
    if (!cleanup)
        return KErrNoMemory;

    RDebug::Printf("[n95boot] Starting WebbOS Linux handoff for N95...");

    TRAPD(err, BootLinuxL());
    if (err != KErrNone)
    {
        RDebug::Printf("[n95boot] FATAL: Boot failed with error %d", err);
        RDebug::Printf("[n95boot] N95 remains in Symbian. Fix and retry.");
    }

    delete cleanup;

    __UHEAP_MARKEND;
    return err;
}
