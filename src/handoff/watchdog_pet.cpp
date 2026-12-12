/*
 * watchdog_pet.cpp — Standalone watchdog petting utility for Nokia N8
 *
 * Companion to n8boot: keeps the phone alive during long operations
 * (file transfers, debugging) by periodically petting all 3 watchdogs.
 *
 * Usage from Symbian: watchdog_pet.exe [interval_ms]
 *   Default interval: 5000ms (safe for SoC 13s timeout)
 *
 * Uses the n8boot_ldd to access watchdog registers.
 * Alternative: runs as a Symbian active object with periodic timer.
 *
 * The three watchdogs (from E4 analysis):
 *   1. SoC WDT at 0x200336C4 — 13s timeout
 *   2. PMIC via CBUS dev1 reg 0x17 — 48s timeout
 *   3. PA_SWD via ISASW — 240s timeout (address TBD, needs HW)
 *
 * This utility handles #1 and #2. PA_SWD requires the modem ISI
 * interface which needs a separate solution (see n8.dts pa_swd node).
 */

#include <e32base.h>
#include <e32std.h>
#include <e32debug.h>
#include <e32cons.h>

_LIT(KLddName, "n8boot_ldd");

/* Control op for watchdog pet in our LDD */
const TInt KPetWatchdog = 1;

/* ── Active Object for periodic watchdog pet ──────────────────────── */

class CWatchdogPetter : public CActive
{
public:
    static CWatchdogPetter* NewL(RBusLogicalChannel& aLdd, TInt aIntervalUs);
    ~CWatchdogPetter();
    void Start();

protected:
    void RunL();
    void DoCancel();

private:
    CWatchdogPetter(RBusLogicalChannel& aLdd, TInt aIntervalUs);
    void ConstructL();

    RBusLogicalChannel& iLdd;
    RTimer              iTimer;
    TInt                iIntervalUs;
    TUint32             iPetCount;
};

CWatchdogPetter* CWatchdogPetter::NewL(RBusLogicalChannel& aLdd,
                                         TInt aIntervalUs)
{
    CWatchdogPetter* self = new(ELeave) CWatchdogPetter(aLdd, aIntervalUs);
    CleanupStack::PushL(self);
    self->ConstructL();
    CleanupStack::Pop(self);
    return self;
}

CWatchdogPetter::CWatchdogPetter(RBusLogicalChannel& aLdd, TInt aIntervalUs)
    : CActive(EPriorityHigh)
    , iLdd(aLdd)
    , iIntervalUs(aIntervalUs)
    , iPetCount(0)
{
}

void CWatchdogPetter::ConstructL()
{
    User::LeaveIfError(iTimer.CreateLocal());
    CActiveScheduler::Add(this);
}

CWatchdogPetter::~CWatchdogPetter()
{
    Cancel();
    iTimer.Close();
}

void CWatchdogPetter::Start()
{
    /* Pet immediately on start */
    iLdd.DoControl(KPetWatchdog, NULL, NULL);
    iPetCount++;
    RDebug::Printf("[wdt_pet] Started (interval %d ms, pet #%d)",
                   iIntervalUs / 1000, iPetCount);

    /* Schedule next pet */
    iTimer.After(iStatus, iIntervalUs);
    SetActive();
}

void CWatchdogPetter::RunL()
{
    if (iStatus.Int() == KErrNone)
    {
        iLdd.DoControl(KPetWatchdog, NULL, NULL);
        iPetCount++;

        if ((iPetCount % 100) == 0)
            RDebug::Printf("[wdt_pet] Pet #%d (alive %d s)",
                           iPetCount, (iPetCount * iIntervalUs) / 1000000);

        /* Schedule next */
        iTimer.After(iStatus, iIntervalUs);
        SetActive();
    }
}

void CWatchdogPetter::DoCancel()
{
    iTimer.Cancel();
}

/* ── Main ─────────────────────────────────────────────────────────── */

static void DoMainL(TInt aIntervalMs)
{
    RDebug::Printf("[wdt_pet] ══════════════════════════════════");
    RDebug::Printf("[wdt_pet] Nokia N8 Watchdog Pet Utility");
    RDebug::Printf("[wdt_pet] Interval: %d ms", aIntervalMs);
    RDebug::Printf("[wdt_pet] ══════════════════════════════════");

    /* Load the LDD */
    TInt err = User::LoadLogicalDevice(KLddName);
    if (err != KErrNone && err != KErrAlreadyExists)
    {
        RDebug::Printf("[wdt_pet] Failed to load LDD: %d", err);
        User::Leave(err);
    }

    /* Open channel */
    RBusLogicalChannel ldd;
    _LIT(KDevName, "n8boot_ldd");
    err = ldd.DoCreate(KDevName, TVersion(1, 0, 0), KNullUnit,
                        NULL, NULL, EOwnerThread);
    if (err != KErrNone)
    {
        RDebug::Printf("[wdt_pet] Failed to open LDD: %d", err);
        User::Leave(err);
    }
    CleanupClosePushL(ldd);

    /* Start periodic petting */
    CActiveScheduler* sched = new(ELeave) CActiveScheduler;
    CleanupStack::PushL(sched);
    CActiveScheduler::Install(sched);

    CWatchdogPetter* petter = CWatchdogPetter::NewL(ldd,
        aIntervalMs * 1000);  // ms → us
    CleanupStack::PushL(petter);

    petter->Start();
    CActiveScheduler::Start();  // runs forever

    CleanupStack::PopAndDestroy(3); // petter, sched, ldd
}

GLDEF_C TInt E32Main()
{
    __UHEAP_MARK;

    CTrapCleanup* cleanup = CTrapCleanup::New();
    if (!cleanup)
        return KErrNoMemory;

    /* Parse interval from command line (default 5000ms) */
    TInt intervalMs = 5000;

    TBuf<256> cmdLine;
    User::CommandLine(cmdLine);
    if (cmdLine.Length() > 0)
    {
        TLex lex(cmdLine);
        lex.SkipSpace();
        TInt val = 0;
        if (lex.Val(val) == KErrNone && val >= 100 && val <= 60000)
            intervalMs = val;
    }

    TRAPD(err, DoMainL(intervalMs));
    if (err != KErrNone)
        RDebug::Printf("[wdt_pet] FATAL error: %d", err);

    delete cleanup;
    __UHEAP_MARKEND;
    return err;
}
