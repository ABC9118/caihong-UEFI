/*
 * caihongtouch.sys — Native Windows 11 ARM64 WDM HID Multi-Touch Minidriver
 * for OnePlus Pad Pro (caihong / OPD2513 / SM8650).
 * Ported from Lenovo TB710FU tb710touch.c (same SoC, same NT36532 wiring);
 * diffs: resolution 3000x2120, firmware from caihong /odm/firmware/tp/23926/
 * FW_NT36532_HUAXING.img (FwUp 0x50-byte header stripped), ids/names.
 *
 * Hardware:
 *   - Novatek NT36532 TDDI touch IC (3000x2120 super-resolution 10x -> 30000x21200)
 *   - TLMM GPIO 48..51 driven as plain GPIO = bit-bang SPI (MISO/MOSI/CLK/CS),
 *     replacing the GENI QUPv3 Wrap1 SE4 engine @ 0x00A90000. The SE4 route needs
 *     GCC clock votes which are XPU-locked on caihong (OnePlus SM8650): UEFI got a
 *     Synchronous External Abort, Windows attempts dumped the SoC into 900E (DLOAD).
 *     Same escape as Lenovo Y900 mojito_touch (SM8750): never touch GCC/SE/SMMU.
 *   - TLMM GPIO 161 = RESX (0x0F1A1000), GPIO 162 = INT (0x0F1A2000)
 *   - Firmware embedded from FW_NT36532_HUAXING.img +0x50 (HW-CRC cascade download)
 *   - v1.1.0.0 = T0: bit-bang pin config + chip-id read only (no firmware download)
 *   - v1.2.0.0 = T0': FIX TLMM pin-page base 0x0F030000 -> 0x0F130000. The pin
 *     register file is the 0x0F100000 tile (0x0F000000 is the controller global
 *     tile); the old base made every GPIO48-51 write hit TLMM global registers
 *     and fault the SoC - the T0 log died between the g161/g162 map line and
 *     the pin readback, i.e. at the first BbWr in TouchBbPrepare. Plus per-write
 *     staged markers bb t1..t10 (flushed) so one boot localizes any residual
 *     trap to a single register.
 *   - v1.3.0.0 = T1 enablement infrastructure (2026-12-25 pre-work): bring-up
 *     thread launch (TOUCH_T1_LAUNCH, default 0 = probe-only behavior unchanged),
 *     SeReinit() honors sclkDiv (real slow-SCLK fallback via doubled bit delay),
 *     SpiErrors counter actually incremented, GENI-route dead constants/fields
 *     removed. Thread start stays compile-gated until T0' transport is
 *     device-proven (decision tree: docs/gpu-multisystem-plan.md §4.1).
 *   - v1.3.0.0 R3 batch (2026-12-25, per TOUCH-SURVEY-R3): Lenovo TB710FU patch-9
 *     charge-noise port (ACDC power-source tracking + EVENT_MAP_HOST_CMD 0x53/0x51,
 *     gated TOUCH_T1_NOISE), WDT/ESD recovery aligned to consecutive-frame
 *     thresholds (0x77 x3; 0xFD/0xFE x10; ACI 0x1FB605<-0xA5 before 0xFE recovery),
 *     adaptive idle polling (4ms -> 50ms after 1s idle), ~60s health line,
 *     frame-skip counter, display+ACDC power callbacks actually registered (PW-9),
 *     0x69 bootloader-reset LCD-blackout caution noted (UniXNU NT36672A RFC).
 *   - v1.3.0.0 R3 batch-3 (2026-12-25, double-review hardening): boot charge send
 *     also arms E->OnAc=TRUE (state parity - the power-setting callback delivers
 *     no initial state; keeps the fw-reload resend self-consistent until the
 *     first real ACDC event); health line gains an ac= field; build.bat gains
 *     SYS_MISSING_T1_* negative self-checks (gate=0 machine proof).
 *   - v1.4.0.0 = touch-enrich batch (2026-12-25 pre-work; task book =
 *     NT36532E-WIN-REF-REVIEW-AND-PORT-PLAN, arbitration =
 *     NT36532E-PROTOCOL-CROSSCHECK same day). T1-correctness fixes (ungated,
 *     dormant under TOUCH_T1_LAUNCH=0): frame-level DATA_PROTOCOL id=30
 *     skip (a full status frame no longer mass-releases held fingers - the
 *     Lenovo patch-9 gap this port inherited), id=31/0xFF reclassified as
 *     the normal release channel, charge host command 2-byte form
 *     {0x53/0x51, 0x00} + fw-clear readback poll (patch-9 item 1), eng
 *     reset 2->10ms / bootloader reset 6->5ms (sheng/Linux/reference
 *     consensus), download-failure forensics (BLD-CRC flags + golden/result
 *     CRCs + SRAM 3-window readback, read-only), fwinfo pid extraction.
 *     Enrichment behind new gates, ALL default 0 (flip = post-T0'/T1
 *     device-window decision): TOUCH_RICH_REPORT (keypad id=4 + stylus id=5
 *     HID collections, variable-length report queue), TOUCH_T1_PEN (passive
 *     pen block parser at pt[66..79], erhai/reference dual-source shape,
 *     hypothesis until T1 capture), TOUCH_T1_DOZE (0xBF custom-cmd download
 *     tail + 3s fingerless light-doze resend), TOUCH_T1_SLEEP (display-off
 *     deep sleep 0x11 + display-on reflash wake chain). Default build =
 *     v1.3.0.0 behavior byte-for-byte (descriptor append is inside #if).
 *   - v1.4.0.3 = lifecycle hardening after real-device 0xCE
 *     (DRIVER_UNLOADED_WITHOUT_CANCELLING_PENDING_OPERATIONS): remove the
 *     invalid no-op DriverUnload for this PnP minidriver, track every pending
 *     HID read through final completion, serialize cancel ownership with the
 *     I/O cancel lock, reject new reads while stopped/removed, and reset
 *     StopFlag/Removing on START so STOP -> START is restartable.
 *   - v1.4.0.4 = WinPE 0x1E diagnostics: the live harness supplies an ESP
 *     LogPath registry value so each PASSIVE-level stage is flushed directly
 *     to persistent storage (RAM-disk logs vanish with the bugcheck). Log
 *     append/snapshot paths are serialized, and T1 firmware bring-up flushes
 *     explicit markers before/after thread launch, reset, chip-id, parser,
 *     CRC-bank programming, each partition, auto-copy and reset/fwinfo.
 *   - v1.4.0.5 = thread lifecycle fix after live log showed
 *     ObReferenceObjectByHandle returned STATUS_OBJECT_TYPE_MISMATCH
 *     (0xC0000024). PsThreadType is POBJECT_TYPE *, so the object type is
 *     *PsThreadType; pass it correctly and keep a ThreadDone event so both
 *     normal teardown and the post-create reference-failure path wait for the
 *     worker before unmapping MMIO.
 *   - v1.4.0.6 = post-download 0x1E localization. v1.4.0.5 reached firmware
 *     download OK plus the NT36532 identity log, then bugchecked before any
 *     loop marker. This build adds one-shot persistent markers around timer
 *     setup, first delay, first SPI frame read, checksum and HID report push,
 *     plus periodic iteration checkpoints and a lock-free snapshot of
 *     HIDCLASS's latest internal IOCTL (entered/finished counts, code, output
 *     length, maximum pending reads).
 *   - v1.4.0.7 = first-iteration boundary localization. v1.4.0.6 persisted
 *     T1 loop enter but no first iteration snapshot. The v1.4.0.6 IOCTL
 *     wrapper also touched the miniport extension after its inner handler had
 *     called IofCompleteRequest; remove that post-completion counter update.
 *     Flush immediately after loop-body entry, loopIter increment, diagIter
 *     selection, a fixed first-line prefix, the complete first snapshot and
 *     its commit marker so the next 0x1E narrows this boundary to one step.
 *   - v1.4.0.8 = teardown boundary localization. v1.4.0.7 persisted both
 *     T1 loop enter and T1 loop exit with no loop body, proving StopFlag was
 *     already set before the first iteration. Record every PnP minor and
 *     flushed checkpoints around each TouchStopHw operation, pending-IRP
 *     cancellation, thread return and MMIO unmap so the next 0x1E identifies
 *     the exact teardown call and whether STOP/REMOVE overlap.
 *   - v1.4.0.9 = post-START visibility. v1.4.0.8 logs ended at "PNP pass down"
 *     for a REMOVE that arrived with no preceding QUERY_REMOVE, immediately
 *     after a successful START. This build logs every internal HID minidriver
 *     IOCTL (code, buffer lengths, dispatch return) so HIDCLASS/mshidkmdf
 *     traffic between START and REMOVE becomes visible, logs the FDO pointer
 *     and synchronous return status of every PnP pass-down, and logs the
 *     asynchronous final status of stop-family pass-downs. No behavior change.
 *   - v1.4.0.10 = removal-trigger hunt. v1.4.0.9 proved the full HIDCLASS
 *     handshake (descriptor, attributes, report descriptor, two pending
 *     READ_REPORTs) then an unexplained REMOVE whose pass-down completed with
 *     SUCCESS - the hang lands after our last flush. This build timestamps
 *     every key marker (KeQuerySystemTime, boot-relative), logs read-IRP
 *     cancellation and report-push completion (rate-limited) so the pend=00
 *     gap is explained, and the live INF drops UpperFilters=mshidkmdf: a WDM
 *     HidRegisterMinidriver does not need the KMDF miniport filter, and a
 *     failing/foreign filter above HIDCLASS is the prime REMOVE suspect.
 *   - v1.4.0.11 = coordinate mapping fix. mshidkmdf was the hang culprit
 *     (dropping it boots to the PE desktop with live touch). The device tree
 *     (touchpanel,panel-coords = 21200x30000) and Android getevent -p (X max
 *     21199, Y max 29999) prove the firmware reports PORTRAIT super-res
 *     coordinates while the HID descriptor and PE display are landscape
 *     30000x21200 - the axes were transposed and every fy > 21200 contact was
 *     dropped by the range check. This build validates against the firmware
 *     space, logs firmware high-water marks, and transforms coordinates per
 *     the TouchMapMode registry bits (1 swap, 2 invert X, 4 invert Y).
 *   - v1.4.0.12 = responsiveness fix. The 2026-12-29 touch-working log showed
 *     two defects: (1) ten ESD-reflash cycles triggered by 11 consecutive
 *     0xFD frames (id31/evt5) in ordinary release traffic - deterministic fw
 *     output misread as ESD, each reflash blinding touch for seconds; (2) held
 *     fingers re-pushed every 4 ms frame (~250 reports/s/finger), saturating
 *     the HID read pipeline. This build removes the 0xFD/0xFE reflash path,
 *     throttles held-finger reports to movement-or-20ms, logs multi-contact
 *     frames (rate-limited), and doubles the log buffer.
 *   - v1.4.0.13 = idle-fill fix after the v1.4.0.12 total-touch-loss boot.
 *     With the ESD path gone, the fw's "no new data" placeholder frames
 *     (0xFF/0xFD/0xFE first byte, zero checksum byte - the id31 release
 *     channel family) started failing the checksum gate, so badRun hit 30
 *     every ~120 ms of idle and the fw was hammered with fwinfo/setpage/
 *     reflash transactions; the 2026-12-29 log shows it then never emitted a
 *     single valid contact frame again (60 s of pure fill, zero EV lines, two
 *     mid-session full reflashes). This build consumes those fill frames
 *     silently - no badRun, no recovery traffic - while keeping the 0x77 WDT
 *     path, the badRun->fwinfo->reflash backstop for genuine corruption, and
 *     the v1.4.0.12 throttle/multi-log/FWmax instrumentation.
 *   - v1.4.0.14 = arming tick + frame forensics. The v1.4.0.13 boot proved
 *     the recovery storm was NOT the blocker: with fill frames silently
 *     consumed and zero recovery traffic, the fw still emitted no contact
 *     frame all session (only FF/FD/FE fills, csum=00/FE). The only working
 *     build (v1.4.0.11) fired fwinfo+setpage every ~30 consecutive bad
 *     frames via badRun, and valid 0A frames appeared within ~0.5 s - so the
 *     HUAXING fw appears to need those periodic host transactions to keep
 *     reporting. This build reproduces that cadence from a dedicated fill
 *     counter (never badRun, never a storm), reflashing only after 3
 *     consecutive fwinfo failures (cap 3/session), and dumps the first few
 *     FF/FD/FE/valid frames byte-for-byte so the next boot answers what the
 *     fill frames actually carry even if the tick theory is wrong.
 *   - v1.4.0.15 = restore the fd/fe crash-reflash cure. The v1.4.0.14 boot
 *     disproved the arming-tick theory: ticks fired on cadence with fwinfo
 *     'ok', yet the fw emitted zero contact frames - it degraded FF(idle) to
 *     FD(crash spew) within ~2 s of loop start and stayed there while the
 *     dump-tail counter kept ticking (fw alive but stuck). v1.4.0.11, the
 *     only working build, cured exactly this state by reflashing after >10
 *     consecutive fd/fe frames (10 recoveries per session); v1.4.0.12-14
 *     removed the cure and touch died on the first crash. The reference
 *     Windows driver for this IC family uses the same rule (7x fd/fe = fw
 *     crash -> reflash). This build restores that path pre-gate (v1.4.0.11
 *     routing), keeps the ticks/dumps/throttle, and adds a 500-frame
 *     cooldown after each recovery attempt, a post-reflash first-frame
 *     probe, and iter stamps on every forensic dump.
 *   - v1.4.0.16 = starvation-window rescue + wrapping log. The v1.4.0.15
 *     boot proved touch returns after each fd/fe reflash cure but then dies
 *     for good: the fw can lock into a periodic [FD x10][fill x1] placeholder
 *     cadence in which WdtFdFeRun resets every 11th frame, the >10-consecutive
 *     rule never fires and no rescue ever happens again (the v1415 log end sat
 *     inside exactly this pattern). Every polled frame is now classified into
 *     a 256-frame window (fd/fe / real / fill); a window with >=50% fd/fe and
 *     zero real frames triggers the same reflash cure (shared 500-frame
 *     cooldown + post-reflash probe). The 64K log buffer also wraps (keeps the
 *     newest 48K behind a marker) and each flush truncates the ESP file, so
 *     the death tail is never lost again (v1.4.0.15 hit the cap and dropped
 *     everything after it).
 *   - v1.4.0.17 = staged crash cure + crash forensics. The v1.4.0.16 boot
 *     showed the HUAXING fw dying on a ~15-30 s cadence and living again
 *     after each full reflash - yet the flashed image is byte-identical to
 *     the one Android runs from /odm/firmware/tp/23926 (md5 51e12b9b...),
 *     so the fw is not intrinsically broken; the PE-side interaction is.
 *     Two external fixes were mined for this build: (1) TB373FU (Lenovo,
 *     same NT36532, same intermittent-dead signature) proved host cmd
 *     0x23 0x00 (ReK / force recalibration) restores touch from the bad
 *     state instantly, 2/2 reproduced, no reflash; (2) the OPLUS SM8650
 *     NT36532_noflash driver (same fw family, same 0x53/0x51 host-cmd
 *     dialect) cures the fw CRC reboot loop via swrst_sif 0xAA x2 +
 *     crc_err_flag 0x1FB535 clear + phase-III->II exit (0x1F035/0x3F035).
 *     The fd/fe crash path is now staged: snapshot the fw's self-reported
 *     state (reset-complete/handshake/fwinfo/crc-flag/phase registers),
 *     try ReK first (24-frame probe; >=3 clean frames = cured, no reflash),
 *     and only escalate to the OPLUS crc cure + full reflash when the probe
 *     expires. Recovery cooldown cut 500 -> 100 frames; starvation trip
 *     128 -> 64 fd frames per 256-window (real==0 guard unchanged).
 *   - v1.4.0.19 = crash eradication, reference-style. The v1418 boot (first
 *     with working logging: 512K buffer + wrap-freeze fix) proved the staged
 *     cure dead: all 24 fd/fe crash cycles ended with REK rb=0 and a no-op
 *     crc-cure before the reflash that worked - ~150 wasted iters each - and
 *     HUAXING fw noise contact blocks rode idle "real" frames into ~8558
 *     phantom HID reports (~40/s) while the system died at t=230 s mid a
 *     healthy window. This build: (1) tb710touch-style direct recovery -
 *     0xFE single frame or >10 FD frames -> snapshot + immediate full
 *     reflash (the x11 rule armed 24/24 in v1418); the fd run now persists
 *     across fill frames (the [FD x10][fill x1] lock class cures too) and
 *     the cooldown only arms after a FAILED reflash; (2) contact persistence
 *     filter - >=2 consecutive frames in, >=2 absent frames out, before any
 *     push, plus rate-limited suspect logs (id/xy/byte5) so systematic noise
 *     is identifiable from the next boot; (3) IOCTL flush gate 250 ms -> 1 s
 *     to cut the ESP FAT write storm.
 *   - v1.4.0.20 = arm-tick poison removal + idle-read throttle. The v1419
 *     boot (first with the persistence filter + direct recovery) proved the
 *     fw keeps crashing on a cadence no recovery path can outpace: every one
 *     of the 23 crash cycles began with exactly 8 fwinfo+setpage arm ticks
 *     at FillRun 30/60/.../240 and the fd spew started 3 fills after tick #8
 *     (win lines fd=11 fill=245 real=0 in every idle window; snap rst=0xA3
 *     crc=0x00 23/23). Dense-touch windows ran ZERO ticks (zero fills) and
 *     never crashed - touch worked perfectly there (w59/w60: 512 consecutive
 *     real frames), proving the tick was never needed for reporting. This
 *     build removes the arming tick entirely (idle = pure EVENT_BUF reads),
 *     feeds FillRun into the adaptive-poll slow decision (the old IdleFrames
 *     gate never fired because fill frames skip the accounting, so idle
 *     polling sat at 4ms forever; >=250 consecutive fills -> 50ms = 5x fewer
 *     idle reads), and moves the health-line counter to all read-back frames
 *     at a 2500-frame gate (15000 valid-decode frames was unreachable in
 *     crash-heavy sessions, hiding pd/hr).
 *   - v1.4.0.21 = INT-gated idle reads (Android model). The v1420 boot (first
 *     with the arm tick gone) falsified the tick theory: the fw still crashed
 *     14+ times, but the crash interval tracked the IDLE EVENT_BUF read COUNT
 *     (36-255 consecutive idle reads, variable), not any register transaction
 *     - real touch data kept the fw alive (w16/w59/w60: 134-512 consecutive
 *     real frames, zero crashes), and every reflash cost 3-5 s of blind touch
 *     (the user's "无法触摸" experience). Android never dies because it reads
 *     on the INT edge, not on a timer. This build gates the idle reads on the
 *     INT line (GPIO162): the idle level is sampled by majority vote when the
 *     gate arms (30 consecutive fill frames = panel idle proven), reads happen
 *     only when the line differs from that idle level (polarity-agnostic: live
 *     DT says falling-edge open-drain, the factory DSDT says ActiveHigh -
 *     measure, don't assume), and a 300 ms fallback read keeps touch alive if
 *     the INT line is broken. The gate disarms on any valid frame and on every
 *     crash signature (fd/fe, 0x77, fwinfo-fail) so recovery stays fast.
 *     Health line gains int=/fb= counters.
 *   - v1.4.0.22 = INT pull-up + slower fallback. The v1421 boot proved the
 *     keeper-configured INT line (GPIO162 CFG=0x3) never pulsed on touch: the
 *     3 logged "int data" (line HIGH) events all landed on FD crash frames, and
 *     the touch at iter 10C3 was caught by a 300 ms FALLBACK read, not by INT.
 *     Root cause: NT36532 INT is open-drain active-low (idle released, data
 *     pulled low; live DT irq-gpio 0x2002 = falling edge confirms idle HIGH),
 *     but CFG=0x3 (keeper, no pull-up) holds the released line LOW, so idle and
 *     data are indistinguishable and INT never fires. Fix: CFG 0x3 -> 0x2
 *     (pull-up) so the released line reads HIGH (matching Android), making idle
 *     HIGH / data LOW readable. Also slow the fallback 300 ms -> 1 s: the v1421
 *     fallback reads were still idle EVENT_BUF reads killing the fw (crash after
 *     ~44 idle reads); at 1 s the fw survives 36-255 s of idle and first-tap
 *     latency stays <=1 s if INT stays broken. Polarity-agnostic sampling is
 *     unchanged (it will now log idle=1 ones=08 when the pull-up lands).
 *   - v1.4.0.23 = pure INT-gating (fallback removed). The v1422 boot proved the
 *     INT line WORKS: all 5 "int data" events landed on valid frames with an
 *     immediate gate-off (INT HIGH = touch pending -> read -> valid frame). The
 *     pull-up did NOT raise the idle level (still idle=0 ones=00), so the line
 *     is NOT open-drain released - it is push-pull active-HIGH (idle driven LOW,
 *     data driven HIGH); the v1.4.0.22 open-drain diagnosis was wrong, but the
 *     polarity-agnostic gate handles it either way. The 14 remaining crashes all
 *     landed right after a touch window (win fd=000 real>0 -> FD a few iters
 *     later): the 30-fill arm burst + the 1 s fallback reads piled onto the
 *     ~36-read fw-crash threshold. Fix: remove the fallback entirely - when INT
 *     is idle, skip the read with no timer. Idle reads drop to the 30-fill arm
 *     burst alone (< 36), so the fw survives idle; INT catches every touch.
  *   - v1.4.0.24 = robust gate re-arm. The v1423 boot proved pure INT-gating cut
  *     the crashes 14 -> 3, but touch STILL failed: after every touch the gate
  *     never re-armed, so fast-mode idle reads kept piling onto the crash
  *     threshold. Root cause: the FillRun>=30 re-arm was defeated by idle
  *     heartbeat frames (valid-csum FF + id=0 no-contact markers) that route
  *     through the valid-frame path and reset FillRun to 0, and the gate was
  *     disarmed on EVERY valid frame (not just real contacts). Fix: (1) a new
  *     FastIdleRun counter that counts every fast-mode read and resets ONLY on
  *     a real contact (anyDown) or a crash signature, re-arming the gate at
  *     >=30 straight through the heartbeat interleaving; (2) the gate is now
  *     disarmed only on anyDown (real contact), so id=0 heartbeats no longer
  *     knock it off. Both arm paths share NvtArmIntGate (8x majority vote).
  *   - v1.4.0.25 = persistence filter reduced to slot-only confirm. The v1424
  *     boot proved the fw-crash war is OVER (fw=01/00 all session, zero fdfe
  *     reflashes, 11 gate on/off cycles, 701 reports) but touch now MISSES:
  *     swipes 5-6x with only 1 landing, 11 "susp first" seen-but-dropped.
  *     Root cause: the TOUCH_PERSIST_JUMP coordinate-stability guard - a fast
  *     swipe moves >1500 HID units per 4 ms frame, so the candidate reset
  *     every frame and never confirmed. The Lenovo tb710touch reference has
  *     NO persistence filter at all (direct detection); the INT gate already
  *     blocks the idle-frame noise the filter was built for (v1418 phantom
  *     storm), so the coord-jump guard is pure liability. Fix: confirm by
  *     slot persistence only (>=2 consecutive frames, same slot); single-frame
  *     noise still drops via CandRun reset (PhantomDrop counter).
  *   - v1.4.0.26 = fw-stuck phantom safety net. The v1425 boot proved the
  *     slot-only confirm works (1568 reports, 16 clean touch windows, fw=01/00
  *     zero crashes) but exposed a NEW end-of-session failure: after the last
  *     touch the fw STOPPED emitting idle fill frames (win fill=000 forever),
  *     the contact NEVER released (hr=613 hold-refreshes), and the INT gate
  *     never re-armed (int frozen) - a "phantom finger" pushed to Windows at
  *     ~45 reports/s for 20+ s. A latched fw frame is bit-frozen; a real finger
  *     always carries capacitive micro-noise. Fix: a confirmed slot whose HID
  *     coords stay identical for 500 frames (2 s) is force-released, the
  *     event-buffer page is re-synced, and the slot is cooled for 250 frames
  *     (anti-flicker). stuck= counter added to the health line.
 *   - v1.4.0.27 = per-window frame-dump diagnostics. The v1426 boot proved the
 *     report path healthy (rpt=2150 served vs 2262 IOCTL reads, PhantomDrop=0,
 *     fw zero crashes) yet fast swipes and taps still felt lost - so the loss
 *     is upstream (fw not emitting frames for fast/short touches) or in the
 *     Windows HID interpretation. Diagnostic additions: the first 40 raw frames
 *     of up to 8 touch windows (armed on the !anyDown->anyDown edge, gated or
 *     not) are logged byte-for-byte ("T1 wndump"); gate/susp/EV/hold log caps
 *     raised (96/48/48/24) so a whole test session stays visible; report-queue
 *     overflow + peak counters joined the health line (qovr=/qpeak=).
 *   - v1.4.0.28 = dense INT sampling + nodata trace. The v1427 boot proved the
 *     whole report path clean (qovr=0/qpeak=0 - every push completed a pending
 *     Windows IRP; the 8 dumped windows show fw reporting from the first
 *     caught frame) yet taps and swipe starts still felt lost - the loss sits
 *     in the gated-idle INT sampling: one 4 ms sample per iteration misses
 *     short fw INT pulses, so touches carrying few/sparse pulses (taps, swipe
 *     starts) stayed invisible until a dense motion-phase pulse happened to be
 *     hit (hence "feedback starts mid-swipe, tracking perfect after"). Fix +
 *     evidence: gated idle now samples INT every ~250 us (KeStallExecution-
 *     Processor, re-added to wdm_arm64.h) for up to 2 ms per iteration; the
 *     first 24 INT-high-no-contact frames are dumped byte-for-byte ("T1 int
 *     nodata"); 6 consecutive nodata flips a 0.5 s heartbeat backoff (idle-
 *     read crash insurance); new counters oor=/evt=/nod=/bk= in the health
 *     line; IntDataLog cap 8->24, window-dump cap 8->12.
 *   - v1.4.0.29 = one-notch headroom. v1428 confirmed the mechanism (32 clean
 *     windows, nod=0/bk=0 - every gated INT-high read was a real contact, zero
 *     heartbeat false-positives, delivery qovr=0/qpeak=0) and the user confirmed
 *     touch is now responsive ("很跟手"). Push one notch further: touch-window
 *     poll 4 -> 1 ms (per-frame read+push latency 4x lower; fw still reports at
 *     ~6-8 ms so duplicate reads are filtered by the moved/refresh checks and
 *     the Windows push rate stays at the fw report rate), gated-idle INT
 *     sampling 250 -> 125 us (touchdown caught within ~125 us). Frame-count
 *     thresholds scaled to the new cadence so real-time behaviour is unchanged:
 *     TOUCH_STUCK_FRAMES 500->2000 (still 2 s - a genuinely stationary finger
 *     must NOT be stuck-released at 0.5 s), TOUCH_STUCK_COOLDOWN 250->1000
 *     (still 1 s), hold-refresh 5->20 frames (still ~20 ms), backoff quiet-run
 *     125->500 iterations (still ~0.5 s). Side effect accepted: the 2-read
 *     confirm now fires within a single fw frame (duplicate reads), so its
 *     single-frame-noise protection degrades - the INT gate already blocks the
 *     noise class it was built for (v1418 storm was pre-gating), and pd= tracks
 *     any regression (v1428: pd=0001).
 *   - v1.4.0.30 = INT-triggered first frame confirms immediately (upstream
 *     issue #2, finding 1). v1429-style logs showed a valid single-frame tap
 *     ("T1 wndump w=25: 0A 0D 51 35 7A 07 ..." then all FF next frame) being
 *     dropped by the 2-frame persist filter (CandRun<2 -> no EV tip, no down
 *     ever reaches Windows), and every touch losing its first frame to the
 *     confirm delay. An INT-triggered read is already proven by the INT gate,
 *     so it confirms on the first frame; free-poll reads (gate off / no INT
 *     line) keep the 2-frame noise filter unchanged.
 *   - v1.4.0.31 = diagnostics that can see a whole session + INT-empty retry.
 *     The v1.4.0.30 boot hit every log cap (EV tip / susp first / int data all
 *     stopped at 48/24) so the second half of the session was blind; caps are
 *     raised (EV 192, susp 160, int data 64, nodata 64, wndump 24 windows,
 *     gate log 192, hold-refresh 64, FWmax 48, multi 32). Upstream issue #2
 *     finding 2 (INT pulse with an all-FF EVENT_BUF, plain re-reads stayed
 *     empty) gets a new lever: re-select the EVENT_BUF page and re-read once
 *     after 3 ms; counted as rs=<try>/<ok> in the health line.
 *   - v1.4.0.32 = non-blocking INT-gate re-arm (the v1.4.0.31 boot's real
 *     miss source). The log showed taps every ~0.13 s: each touch disarms the
 *     gate, then the re-arm waited 30 idle reads AND ran an 8 x DelayMs(5)
 *     majority vote - a ~70 ms hole per tap in which nothing is sampled and a
 *     fast tap leaves no trace at all. The vote is now one GPIO sample per
 *     loop iteration (8 iterations, reads keep running) and the idle-rearm
 *     threshold drops 30 -> 12 reads, so the hole shrinks to ~20 ms. The page
 *     resync retry (v1.4.0.31) recovered 0 of 16 INT-empty frames and stays as
 *     a counter only.
 *   - v1.4.0.33 = post-nodata free-poll grace. The v1.4.0.32 boot showed the
 *     re-arm hole is gone (re-arm ~17 ms after release, 0 arm aborts) yet
 *     rapid taps still hit INT-high/EVENT_BUF-FF frames (9 of 33 in the fast
 *     stretch). New lever: after such an empty frame the gate opens a short
 *     free-poll window (12 reads, ~12 ms) so a frame the fw delivers without
 *     a fresh INT can still land; counted as ng=<reads>/<hits> in the health
 *     line. 12 reads stays well below the ~36-idle-read fw crash threshold.
 *   - v1.4.0.37 = OEM probe-default host commands (upstream issue #2 finding
 *     4): EDGE_LIMIT {0x7A,40}, CHARGE {0x51}, WATER_POLLING {0x7F,0x07}
 *     sent once after the firmware download. Upstream measured them accepted
 *     but neutral; this build confirms it on our firmware.
 *   - v1.4.0.36 = quiet log. v1.4.0.35 (wndump off) cut the miss rate roughly
 *     in half (9 of 32 -> ~4 of 36), so the log IO is clearly part of it: the
 *     remaining per-IOCTL / per-push / per-candidate lines are now off too
 *     (TOUCH_VERBOSE_LOG 0). The health line and the EV tip log stay.
 *   - v1.4.0.35 = logging-load test. v1.4.0.34 lost 9 of 32 taps to INT-empty
 *     frames and nothing driver-side recovers them; the loop still wrote a 40
 *     frame hex wndump per touch window (a flush per frame) plus a health line
 *     every 2500 ticks. Both are now off/quieter (wndump cap 0, health 12000)
 *     to see whether the fw's empty-frame behaviour is timing-sensitive.
 *   - v1.4.0.34 = the user's remaining loss is in the fastest tap bursts; the
 *     grace window recovered 0 and the nodata turns out to be a pre-pulse (the
 *     real frame follows within a few ms in 9 of 10 cases). The last blind
 *     stretch is the re-arm itself: 12 idle reads + an 8-sample vote (~17 ms).
 *     Both are cut to the bone: re-arm starts after 2 idle reads and the vote
 *     needs 4 samples (abort if >=2 read high), so the hole drops to ~5 ms.
 */

#include "wdm_arm64.h"
#include "nvt_fw_blob.h"

/* Bit-bang transport surface (v1.3.0.0): ONLY the TLMM pin tile (0x0F130000
 * ..0x0F133000) + GPIO161/162 pages. No SE4/GCC/SMMU/DMA anywhere - the
 * GENI-route constants and struct fields were removed (never mapped/allocated
 * in the bit-bang route; the guarded cleanup blocks in TouchStopHw likewise). */
#define TLMM_GPIO161_PHYS  0x0F1A1000ULL
#define TLMM_GPIO162_PHYS  0x0F1A2000ULL

/* v1.4.0.39-edgelatch: TLMM GPIO162 raw-status edge latch (SM8650 pinctrl-msm layout,
 * same page as GPIO161/162 above). INTR_CFG +0x08: ENABLE=bit0 (0 = GIC summary IRQ
 * masked), POLARITY=bit1 (1=high), DETECT=bits[3:2] (01b=positive edge), RAW_STATUS_EN=bit4
 * (latches the edge into INTR_STATUS while masked). INTR_STATUS +0x0C bit0 is the
 * latched status; ack by writing 0. With RAW_STATUS_EN on and ENABLE off the edge is
 * captured in hardware at any pulse width and no interrupt is ever routed to Windows. */
#define TLMM_GPIO_CTL_OFF          0x00u
#define TLMM_GPIO_IO_OFF           0x04u
#define TLMM_GPIO_INTR_CFG_OFF     0x08u
#define TLMM_GPIO_INTR_STATUS_OFF  0x0Cu
#define TLMM_GPIO_CTL_MUX_MASK     (0xFu << 2)
#define TLMM_GPIO_CTL_OE_BIT       (1u << 9)
#define TLMM_INTR_CFG_ENABLE       (1u << 0)
#define TLMM_INTR_CFG_POLARITY     (1u << 1)
#define TLMM_INTR_CFG_DETECT_MASK  (3u << 2)
#define TLMM_INTR_CFG_DETECT_POS   (1u << 2)
#define TLMM_INTR_CFG_RAW_EN       (1u << 4)
#define TLMM_SPI48_PHYS    0x0F130000ULL /* GPIO48 pin page; 48-51 = 0x0F130000..0x0F133000 (0x0F100000 tile) */
#define NVT_XFER_CHUNK     2048u

#define NVT_SUPER_RES_N    10u
#define TOUCH_MAX_WIDTH    (3000u * NVT_SUPER_RES_N)  /* 30000 */
#define TOUCH_MAX_HEIGHT   (2120u * NVT_SUPER_RES_N)  /* 21200 */

/* v1.4.0.11: firmware portrait super-res space. OnePlus Pad Pro DT
 * touchpanel,panel-coords = (21200, 30000); Android getevent -p on
 * 2026-12-29 shows ABS X max 21199 (short edge) / Y max 29999 (long edge),
 * i.e. the kernel reports firmware coordinates unswapped. The HID descriptor
 * and PE display are landscape (30000 x 21200), so T1 must transpose. */
#define TOUCH_FW_MAX_X       21199u
#define TOUCH_FW_MAX_Y       29999u
#define TOUCH_MAX_FINGERS  10u
/* v1.4.0.19 persistence filter coord-jump window: UNUSED since v1.4.0.25
 * (the jump guard dropped fast swipes; confirm is now slot-persistence only,
 * see the filter block). Kept for history - the v1424 forensics cite 1500. */
/* v1.4.0.19 persistence filter coord-jump window: UNUSED since v1.4.0.25
 * (the jump guard dropped fast swipes; confirm is now slot-persistence only,
 * see the filter block). Kept for history - the v1424 forensics cite 1500. */
#define TOUCH_PERSIST_JUMP 1500u
/* v1.4.0.26 fw-stuck phantom safety net: a confirmed slot whose HID coords
  * stay bit-identical for TOUCH_STUCK_FRAMES (2 s, scaled with the poll rate)
  * is a latched
 * fw frame, not a real finger (capacitive panels always carry micro-noise). */
#define TOUCH_STUCK_FRAMES   2000u /* v1.4.0.29: 500->2000 for the 1 ms poll (still 2 s) */
#define TOUCH_STUCK_COOLDOWN 1000u /* v1.4.0.29: 250->1000 for the 1 ms poll (still 1 s) */
#define POINT_DATA_LEN     108u
#define POINT_CHECKSUM_LEN 65u

/* Novatek NT36532 register addresses (identical for cascade and single maps) */
#define NVT_ENG_RST_ADDR          0x7FFF80u
#define NVT_CHIP_VER_TRIM_ADDR    0x1FB104u
#define NVT_ENB_CASC_ADDR         0x1FB12Cu
#define NVT_SWRST_SIF_ADDR        0x1FB43Eu
#define NVT_G_ILM_CHECKSUM_ADDR   0x1FB500u
#define NVT_G_DLM_CHECKSUM_ADDR   0x1FB504u
#define NVT_BOOT_RDY_ADDR         0x1FB50Du
#define NVT_ILM_LENGTH_ADDR       0x1FB518u
#define NVT_R_ILM_CHECKSUM_ADDR   0x1FB520u
#define NVT_R_DLM_CHECKSUM_ADDR   0x1FB524u
#define NVT_ILM_DES_ADDR          0x1FB528u
#define NVT_DLM_DES_ADDR          0x1FB52Cu
#define NVT_DLM_LENGTH_ADDR       0x1FB530u
#define NVT_BLD_CRC_ADDR          0x1FB533u
#define NVT_TX_AUTO_COPY_EN       0x1FC925u
#define NVT_EVENT_BUF_ADDR        0x125800u
#define NVT_EVENT_HOST_CMD        0x50u
#define NVT_EVENT_RESET_COMPLETE  0x60u
#define NVT_EVENT_FWINFO          0x78u

/* Host-command & noise-mitigation addresses. Linux nvt_ts convention: the
 * EVENT_MAP_* values are offsets relative to EVENT_BUF (abs = EVENT_BUF + off);
 * charge-noise host commands 0x53/0x51 and the ACI error clear are the Lenovo
 * TB710FU patch-9 values (same NT36532 IC family). 0x1FB605 semantics on the
 * caihong HUAXING fw = T1 后复测 (R3). */
#define NVT_HOST_CMD_ADDR         (NVT_EVENT_BUF_ADDR + 0x50u) /* EVENT_MAP_HOST_CMD */
#define NVT_ACI_ERROR_ADDR        0x1FB605u
#define NVT_CMD_CHARGE_AC         0x53u /* EVENT_MAP_HOST_CMD <- 0x53: charge-noise immunity ON (AC) */
#define NVT_CMD_CHARGE_DC         0x51u /* EVENT_MAP_HOST_CMD <- 0x51: immunity OFF (DC) */
#define NVT_CRC_ERR_FLAG_ADDR     0x1FB535u /* v1.4.0.17 OPLUS: CRC error / reboot-loop flag (0x1F map) */
#define NVT_PHASE_ADDR_MAP1F      0x1F035u  /* v1.4.0.17 OPLUS: phase-III exit register (0x1F map) */
#define NVT_PHASE_ADDR_MAP3F      0x3F035u  /* v1.4.0.17 OPLUS: phase-III exit register (old 0x3F map) */
#define NVT_CMD_REK               0x23u     /* v1.4.0.17 TB373FU: ReK / force-recalibration host cmd */

/* R3 patch-9 write-path gate (charge host commands + ACI error clear).
 * Default 0: the read-path noise alignment (WDT/ESD consecutive-frame
 * thresholds, frame-skip counter) is ungated; only the two unverified-on-
 * caihong write forms are gated. Must precede first use (power cb + thread). */
#ifndef TOUCH_T1_NOISE
#define TOUCH_VERBOSE_LOG 0u      /* v1.4.0.36: per-IOCTL / per-push / per-candidate logs off */
#define TOUCH_T1_NOISE 0u
#endif

/* ---- touch-enrich constants (P3 arbitration: EVENT_BUF 0x125800 kept -
 * fw-blob byte scan hits 0x125800 BE24 x2 and never the reference repo's
 * 0x11C400 (their fw build); the address is per-fw-build, selected by
 * chip-id variant in the sheng map table. Host commands: direct dialect =
 * Novatek standard (sleep 0x11); the 0xBF frame {prefix,cmd,0,lo,hi} is the
 * vendor-extension dialect (scan mode / idle baseline / doze) with
 * completion = fw clears the byte at EVENT_MAP_HOST_CMD. ---- */
#define NVT_CMD_ENTER_SLEEP       0x11u /* direct: deep sleep (Linux nvt_ts suspend, 4 sources) */
#define NVT_CUSTOM_CMD_PREFIX     0xBFu /* vendor-extension frame prefix */
#define NVT_CMD_SCAN_MODE         0x04u /* 0xBF: keep finger THP scan mode */
#define NVT_CMD_IDLE_BASELINE     0x19u /* 0xBF: idle baseline update */
#define NVT_CMD_DOZE              0x01u /* 0xBF: enter doze (value 0x02) */
#define NVT_DOZE_DELAY_ADDR       0x113718u /* sheng: doze interval register */
#define NVT_LIGHT_DOZE_RESEND_MS  3000u /* sheng behavior: fingerless 3s resend */
/* Pen block in the 108-byte frame tail (dual-source shape: reference
 * ntinternal.c #if-0 block + erhai NT36536 live pen - both put a 14-byte
 * block at frame byte 65 = pt[66] here). HUAXING fw tail layout = T1
 * capture item; parser is gated and passive. */
#define NVT_PEN_BLK_OFF           66u
#define NVT_PEN_FMT_COORD         0x01u
#define NVT_PEN_FMT_NONE          0xFFu

/* ---- touch-enrich report model (P2): keypad (screen keys) + stylus (pen)
 * as separate top-level HID collections. Report ids sequential after the
 * feature reports (the reference used 9/11 inheriting FocalTech diagnostic
 * gaps; we have no diagnostic collections). ---- */
#define HID_REPORT_ID_KEYPAD      4u
#define HID_REPORT_ID_STYLUS      5u
#define HID_KEYPAD_REPORT_LEN     5u  /* id + 4 bytes (4 key bits + 28 padding bits) */
#define HID_PEN_REPORT_LEN        10u /* id + flags + x16 + y16 + pressure16 + tilt8 + tilt8 */
#define HID_MAX_REPORT_LEN        12u /* queue slot headroom over the 10B shapes */

/* ---- touch-enrich gates: ALL default 0. This batch is the post-T0'/T1
 * enrichment (task book section 9); every flip is a device-window product
 * decision (touch README gate table). Default build = v1.3.0.0 byte-for-byte
 * (the descriptor append below sits inside #if). ---- */
#ifndef TOUCH_RICH_REPORT
#define TOUCH_RICH_REPORT 0u      /* keypad/stylus descriptor collections + variable-length queue */
#endif
#ifndef TOUCH_T1_PEN
#define TOUCH_T1_PEN 0u           /* passive pen block parser (pt[66..79] hypothesis shape) */
#endif
#ifndef TOUCH_T1_DOZE
#define TOUCH_T1_DOZE 0u          /* 0xBF download tail + light-doze 3s resend mechanism */
#endif
#ifndef TOUCH_T1_SLEEP
#define TOUCH_T1_SLEEP 0u         /* display-off deep sleep 0x11 + display-on reflash wake chain */
#endif

#define HID_REPORT_ID_TOUCH       1u
#define HID_REPORT_ID_MAXCOUNT    2u
#define HID_REPORT_ID_THQA        3u
#define HID_TOUCH_REPORT_LEN      10u

#define MAX_PENDING_IRPS          16u
#define REPORT_QUEUE_CAP          64u
/* v1.4.0.18: 64K wrapped and then froze after the first fill (see
 * LogCompactLocked); 512K gives the crash forensics room to breathe and,
 * with the IOCTL flush gate below, keeps the ESP write rate sane. */
#define TOUCH_LOG_CAP             524288u

#define TLOG(...) DbgPrintEx(DPFLTR_IHVDRIVER_ID, DPFLTR_ERROR_LEVEL, "CAIHONGTOUCH: " __VA_ARGS__)

/* Minimal freestanding memory helpers in case compiler generates calls */
void *memcpy(void *dst, const void *src, size_t n) {
    UCHAR *d = (UCHAR *)dst;
    const UCHAR *s = (const UCHAR *)src;
    for (size_t i = 0; i < n; i++) d[i] = s[i];
    return dst;
}

void *memset(void *dst, int v, size_t n) {
    UCHAR *d = (UCHAR *)dst;
    for (size_t i = 0; i < n; i++) d[i] = (UCHAR)v;
    return dst;
}

void *memmove(void *dst, const void *src, size_t n) {
    UCHAR *d = (UCHAR *)dst;
    const UCHAR *s = (const UCHAR *)src;
    if (d == s || n == 0) return dst;
    if (d < s || d >= s + n) {
        for (size_t i = 0; i < n; i++) d[i] = s[i];
    } else {
        size_t i = n;
        d += n;
        s += n;
        while (i--) { *--d = *--s; }
    }
    return dst;
}

/* Windows 11 Multi-Touch HID Report Descriptor (Hybrid Mode, 10 contacts, 30000x21200).
 * touch-enrich: the touch application collection below is byte-identical to
 * v1.3.0.0; the keypad (id 4) and stylus (id 5) application collections append
 * behind TOUCH_RICH_REPORT (gate=0 keeps this array byte-for-byte the
 * deployed shape - the gen script asserts it). */
static const UCHAR g_HidReportDesc[] = {
    0x05, 0x0D,                         /* Usage Page (Digitizers) */
    0x09, 0x04,                         /* Usage (Touch Screen) */
    0xA1, 0x01,                         /* Collection (Application) */
    0x85, HID_REPORT_ID_TOUCH,          /*   Report ID (1) */
    0x09, 0x22,                         /*   Usage (Finger) */
    0xA1, 0x02,                         /*   Collection (Logical) */
    0x09, 0x42,                         /*     Usage (Tip Switch) */
    0x15, 0x00,                         /*     Logical Minimum (0) */
    0x25, 0x01,                         /*     Logical Maximum (1) */
    0x75, 0x01,                         /*     Report Size (1) */
    0x95, 0x01,                         /*     Report Count (1) */
    0x81, 0x02,                         /*     Input (Data, Var, Abs) */
    0x75, 0x01,                         /*     Report Size (1) */
    0x95, 0x07,                         /*     Report Count (7) - padding */
    0x81, 0x03,                         /*     Input (Const, Var, Abs) */
    0x09, 0x51,                         /*     Usage (Contact Identifier) */
    0x15, 0x00,                         /*     Logical Minimum (0) */
    0x26, 0xFF, 0x00,                   /*     Logical Maximum (255) */
    0x75, 0x08,                         /*     Report Size (8) */
    0x95, 0x01,                         /*     Report Count (1) */
    0x81, 0x02,                         /*     Input (Data, Var, Abs) */
    0x05, 0x01,                         /*     Usage Page (Generic Desktop) */
    0x09, 0x30,                         /*     Usage (X) */
    0x55, 0x0E,                         /*     Unit Exponent (-2: 0.1 mm) */
    0x65, 0x11,                         /*     Unit (SI Linear: cm) */
    0x35, 0x00,                         /*     Physical Minimum (0) */
    0x46, 0xC4, 0x09,                   /*     Physical Maximum (2500 -> 250.0 mm, caihong panel) */
    0x15, 0x00,                         /*     Logical Minimum (0) */
    0x26, 0x30, 0x75,                   /*     Logical Maximum (30000) */
    0x75, 0x10,                         /*     Report Size (16) */
    0x95, 0x01,                         /*     Report Count (1) */
    0x81, 0x02,                         /*     Input (Data, Var, Abs) */
    0x09, 0x31,                         /*     Usage (Y) */
    0x46, 0xEA, 0x06,                   /*     Physical Maximum (1770 -> 177.0 mm, caihong panel) */
    0x26, 0xD0, 0x52,                   /*     Logical Maximum (21200) */
    0x81, 0x02,                         /*     Input (Data, Var, Abs) */
    0xC0,                               /*   End Collection (Finger) */
    0x05, 0x0D,                         /*   Usage Page (Digitizers) */
    0x55, 0x0C,                         /*   Unit Exponent (-4: 100 us) */
    0x66, 0x01, 0x10,                   /*   Unit (SI Linear: Seconds) */
    0x35, 0x00,                         /*   Physical Minimum (0) */
    0x45, 0x00,                         /*   Physical Maximum (0) */
    0x09, 0x56,                         /*   Usage (Scan Time) */
    0x15, 0x00,                         /*   Logical Minimum (0) */
    0x27, 0xFF, 0xFF, 0x00, 0x00,       /*   Logical Maximum (65535) */
    0x75, 0x10,                         /*   Report Size (16) */
    0x95, 0x01,                         /*   Report Count (1) */
    0x81, 0x02,                         /*   Input (Data, Var, Abs) */
    0x55, 0x00,                         /*   Unit Exponent (0) */
    0x65, 0x00,                         /*   Unit (None) */
    0x09, 0x54,                         /*   Usage (Contact Count) */
    0x15, 0x00,                         /*   Logical Minimum (0) */
    0x25, TOUCH_MAX_FINGERS,            /*   Logical Maximum (10) */
    0x75, 0x08,                         /*   Report Size (8) */
    0x95, 0x01,                         /*   Report Count (1) */
    0x81, 0x02,                         /*   Input (Data, Var, Abs) */
    0x85, HID_REPORT_ID_MAXCOUNT,       /*   Report ID (2) */
    0x09, 0x55,                         /*   Usage (Contact Count Maximum) */
    0x15, 0x00,                         /*   Logical Minimum (0) */
    0x25, TOUCH_MAX_FINGERS,            /*   Logical Maximum (10) */
    0x75, 0x08,                         /*   Report Size (8) */
    0x95, 0x01,                         /*   Report Count (1) */
    0xB1, 0x02,                         /*   Feature (Data, Var, Abs) */
    0x85, HID_REPORT_ID_THQA,           /*   Report ID (3) */
    0x06, 0x00, 0xFF,                   /*   Usage Page (Vendor Defined 0xFF00) */
    0x09, 0xC5,                         /*   Usage (0xC5 - Device Certification Status) */
    0x15, 0x00,                         /*   Logical Minimum (0) */
    0x26, 0xFF, 0x00,                   /*   Logical Maximum (255) */
    0x75, 0x08,                         /*   Report Size (8) */
    0x96, 0x00, 0x01,                   /*   Report Count (256) */
    0xB1, 0x02,                         /*   Feature (Data, Var, Abs) */
    0xC0                                /* End Collection (Application) */
#if TOUCH_RICH_REPORT
    /* ---- touch-enrich P2 (semantics rebuilt from the reference report
     * model; no descriptor bytes copied - their shipped shape disables the
     * keypad collection and their stylus macro inverts the tilt logical
     * min/max, both corrected here). Report ids 4/5 sequential after the
     * touch feature reports. ---- */
    /* Keypad application (screen keys; caihong Linux exposes touchpanel_kpd
     * event7 - the frame ids that carry key events = T1 capture item, the
     * builder hook lands post-capture). 4 key bits + 28 padding = 4 bytes. */
    ,
    0x05, 0x01,       /*   Usage Page (Generic Desktop) */
    0x09, 0x0D,       /*   Usage (Portable Device Control) */
    0xA1, 0x01,       /*   Collection (Application) */
    0x85, HID_REPORT_ID_KEYPAD, /*     Report ID (4) */
    0x05, 0x01, 0x09, 0x81,                           /*     System Power Down */
    0x15, 0x00, 0x25, 0x01, 0x35, 0x00, 0x45, 0x01, 0x65, 0x00, 0x55, 0x00,
    0x75, 0x01, 0x95, 0x01, 0x81, 0x02,
    0x05, 0x07, 0x09, 0xE3,                           /*     Start (Keyboard Left GUI) */
    0x15, 0x00, 0x25, 0x01, 0x35, 0x00, 0x45, 0x01, 0x65, 0x00, 0x55, 0x00,
    0x75, 0x01, 0x95, 0x01, 0x81, 0x02,
    0x05, 0x0C, 0x0A, 0x21, 0x02,                     /*     AC Search (Consumer 0x221) */
    0x15, 0x00, 0x25, 0x01, 0x35, 0x00, 0x45, 0x01, 0x65, 0x00, 0x55, 0x00,
    0x75, 0x01, 0x95, 0x01, 0x81, 0x02,
    0x05, 0x0C, 0x0A, 0x24, 0x02,                     /*     AC Back (Consumer 0x224) */
    0x15, 0x00, 0x25, 0x01, 0x35, 0x00, 0x45, 0x01, 0x65, 0x00, 0x55, 0x00,
    0x75, 0x01, 0x95, 0x01, 0x81, 0x02,
    0x95, 0x1C,                                         /*     Report Count (28) padding */
    0x81, 0x03,                                         /*     Input (Const, Var, Abs) */
    0xC0,
    /* Stylus application (pen; OnePlus Pencil同总线). 9-byte body:
     * flags(Tip/Barrel/Eraser/Invert/InRange+3pad) + X16 + Y16 + Pressure16
     * + XTilt8s + YTilt8s. Pen coordinate space = finger space (panel units
     * x10 at parse time). Pressure logical 0..16384. Tilts signed -60..+60
     * (the reference macro's min/max inversion corrected). */
    0x05, 0x0D,       /*   Usage Page (Digitiser) */
    0x09, 0x02,       /*   Usage (Pen) */
    0xA1, 0x01,       /*   Collection (Application) */
    0x85, HID_REPORT_ID_STYLUS, /*     Report ID (5) */
    0x09, 0x20,       /*     Usage (Stylus) */
    0xA1, 0x00,       /*     Collection (Physical) */
    0x05, 0x0D, 0x09, 0x42, 0x15, 0x00, 0x25, 0x01, 0x75, 0x01, 0x95, 0x01, 0x81, 0x02, /* Tip */
    0x09, 0x44, 0x15, 0x00, 0x25, 0x01, 0x75, 0x01, 0x95, 0x01, 0x81, 0x02,             /* Barrel */
    0x09, 0x45, 0x15, 0x00, 0x25, 0x01, 0x75, 0x01, 0x95, 0x01, 0x81, 0x02,             /* Eraser */
    0x09, 0x3C, 0x15, 0x00, 0x25, 0x01, 0x75, 0x01, 0x95, 0x01, 0x81, 0x02,             /* Invert */
    0x09, 0x32, 0x15, 0x00, 0x25, 0x01, 0x75, 0x01, 0x95, 0x01, 0x81, 0x02,             /* In Range */
    0x75, 0x01, 0x95, 0x03, 0x81, 0x03,                                                   /* 3 padding */
    0x05, 0x01, 0x09, 0x30,                          /* X */
    0x55, 0x0E, 0x65, 0x11, 0x35, 0x00, 0x46, 0xC4, 0x09, 0x15, 0x00, 0x26, 0x30, 0x75,
    0x75, 0x10, 0x95, 0x01, 0x81, 0x02,
    0x09, 0x31,                          /* Y */
    0x46, 0xEA, 0x06, 0x26, 0xD0, 0x52, 0x81, 0x02,
    0x05, 0x0D, 0x09, 0x30, 0x15, 0x00, 0x26, 0x00, 0x40, 0x55, 0x00, 0x65, 0x00, 0x75, 0x10, 0x95, 0x01, 0x81, 0x02, /* Tip Pressure */
    0x09, 0x3D, 0x15, 0xC4, 0x25, 0x3C, 0x75, 0x08, 0x95, 0x01, 0x81, 0x02,   /* XTilt (-60..60) */
    0x09, 0x3E, 0x81, 0x02,                                                  /* YTilt */
    0xC0,
    0xC0
#endif
};

/* Standard Microsoft Windows 8/10/11 THQA certification blob (256 bytes) */
static const UCHAR g_ThqaBlob[256] = {
    0xFC, 0x28, 0xFE, 0x84, 0x40, 0xCB, 0x9A, 0x87, 0x0D, 0xBE, 0x57, 0x3C, 0xB6, 0x70, 0x09, 0x88,
    0x07, 0x97, 0x2D, 0x2B, 0xE3, 0x38, 0x34, 0xB6, 0x6C, 0xED, 0xB0, 0xF7, 0xE5, 0x9C, 0xF6, 0xC2,
    0x2E, 0x84, 0x1B, 0xE8, 0xB4, 0x51, 0x78, 0x43, 0x1F, 0x28, 0x4B, 0x7C, 0x2D, 0x53, 0xAF, 0xFC,
    0x47, 0x70, 0x1B, 0x59, 0x6F, 0x74, 0x43, 0xC4, 0xF3, 0x47, 0x18, 0x53, 0x1A, 0xA2, 0xA1, 0x71,
    0xC7, 0x95, 0x0E, 0x31, 0x55, 0x21, 0xD3, 0xB5, 0x1E, 0xE9, 0x0C, 0xBA, 0xEC, 0xB8, 0x89, 0x19,
    0x3E, 0xB3, 0xAF, 0x75, 0x81, 0x9D, 0x53, 0xB9, 0x41, 0x57, 0xF4, 0x6D, 0x39, 0x25, 0x29, 0x7C,
    0x87, 0xD9, 0xB4, 0x98, 0x45, 0x7D, 0xA7, 0x26, 0x9C, 0x65, 0x3B, 0x85, 0x68, 0x89, 0xD7, 0x3B,
    0xBD, 0xFF, 0x14, 0x67, 0xF2, 0x2B, 0xF0, 0x2A, 0x41, 0x54, 0xF0, 0xFD, 0x2C, 0x66, 0x7C, 0xF8,
    0xC0, 0x8F, 0x33, 0x13, 0x03, 0xF1, 0xD3, 0xC1, 0x0B, 0x89, 0xD9, 0x1B, 0x62, 0xCD, 0x51, 0xB7,
    0x80, 0xB8, 0xAF, 0x3A, 0x10, 0xC1, 0x8A, 0x5B, 0xE8, 0x8A, 0x56, 0xF0, 0x8C, 0xAA, 0xFA, 0x35,
    0xE9, 0x42, 0xC4, 0xD8, 0x55, 0xC3, 0x38, 0xCC, 0x2B, 0x53, 0x5C, 0x69, 0x52, 0xD5, 0xC8, 0x73,
    0x02, 0x38, 0x7C, 0x73, 0xB6, 0x41, 0xE7, 0xFF, 0x05, 0xD8, 0x2B, 0x79, 0x9A, 0xE2, 0x34, 0x60,
    0x8F, 0xA3, 0x32, 0x1F, 0x09, 0x78, 0x62, 0xBC, 0x80, 0xE3, 0x0F, 0xBD, 0x65, 0x20, 0x08, 0x13,
    0xC1, 0xE2, 0xEE, 0x53, 0x2D, 0x86, 0x7E, 0xA7, 0x5A, 0xC5, 0xD3, 0x7D, 0x98, 0xBE, 0x31, 0x48,
    0x1F, 0xFB, 0xDA, 0xAF, 0xA2, 0xA8, 0x6A, 0x89, 0xD6, 0xBF, 0xF2, 0xD3, 0x32, 0x2A, 0x9A, 0xE4,
    0xCF, 0x17, 0xB7, 0xB8, 0xF4, 0xE1, 0x33, 0x08, 0x24, 0x8B, 0xC4, 0x43, 0xA5, 0xE5, 0x24, 0xC2
};

typedef struct _NVT_BIN_PART {
    ULONG BinAddr;
    ULONG SramAddr;
    ULONG Size;
    ULONG Crc;
} NVT_BIN_PART;

typedef struct _TOUCH_DEV_EXT {
    PDEVICE_OBJECT Self;
    KSPIN_LOCK     Lock;
    PIRP           PendingIrps[MAX_PENDING_IRPS];
    ULONG          PendingIrpCount;
    volatile LONG  Removing;       /* 0=active, 1=stopped (restartable), 2=removed */
    KEVENT         PendingIrpsDrained;
    UCHAR          ReportQueue[REPORT_QUEUE_CAP][HID_MAX_REPORT_LEN]; /* touch-enrich: variable-length slots (touch 10B / pen 10B / keypad 5B) */
    UCHAR          ReportLen[REPORT_QUEUE_CAP];
    ULONG          QueueHead;
    ULONG          QueueTail;
    ULONG          QueueCount;

    PUCHAR         Gpio161Base;
    PUCHAR         Gpio162Base;
    PUCHAR         TlmmSpiBase;

    volatile LONG  StopFlag;
    volatile LONG  Running;
    volatile LONG  DisplayOff;
    BOOLEAN        TimerResSet;
    PVOID          PowerCbReg;
    KEVENT         WakeEvent;
    KEVENT         ThreadDone;
    PVOID          ThreadObj;
    volatile LONG  HidEntered;
    volatile LONG  HidFinished;
    volatile LONG  HidLastCode;
    volatile LONG  HidLastOutLen;
    volatile LONG  HidPendingMax;
    ULONG          MapMode;        /* v1.4.0.11 coord transform: 1 swap, 2 invX, 4 invY */
    USHORT         FwMaxX;         /* firmware-space high-water marks */
    USHORT         FwMaxY;
    ULONG          FwMaxLogCount;
    USHORT         PushX[TOUCH_MAX_FINGERS];   /* v1.4.0.12 held-finger throttle */
    USHORT         PushY[TOUCH_MAX_FINGERS];
    ULONG          PushFrame[TOUCH_MAX_FINGERS];
    ULONG          MultiLogCount;  /* rate-limited multi-contact frame log */
    ULONG          FillRun;        /* v1.4.0.14 consecutive idle-fill frames */
    ULONG          ArmTickFail;    /* v1.4.0.14 consecutive fwinfo tick failures */
    ULONG          ArmTickReflash; /* v1.4.0.14 tick-triggered reflashes (cap 3) */
    ULONG          ArmTicks;       /* v1.4.0.14 logged ticks (rate limit 8) */
    ULONG          DumpCnt[4];     /* v1.4.0.14 frame forensics: FF/FD/FE/valid */
    ULONG          FdFeReflashes;  /* v1.4.0.15 fd/fe crash-recovery reflashes */
    ULONG          FdFeCooldown;   /* v1.4.0.15 frames to skip after a recovery */
    ULONG          PostReflashProbe; /* v1.4.0.15 first-frame probe after reflash */
    ULONG          StarveIdx;      /* v1.4.0.16 frames classified in the open window */
    ULONG          StarveFd;       /* v1.4.0.16 fd/fe frames in the open window */
    ULONG          StarveReal;     /* v1.4.0.16 non-placeholder frames in the open window */
    ULONG          StarveFill;     /* v1.4.0.16 0xFF fill frames in the open window */
    ULONG          StarveWindows;  /* v1.4.0.16 completed 256-frame windows */
    ULONG          StarveReflashes; /* v1.4.0.16 starvation-triggered reflashes */
    BOOLEAN        Confirmed[TOUCH_MAX_FINGERS]; /* v1.4.0.19 persistence filter: slot confirmed down */
    ULONG          CandRun[TOUCH_MAX_FINGERS];   /* v1.4.0.19 consecutive down frames of the candidate */
    USHORT         CandX[TOUCH_MAX_FINGERS];     /* v1.4.0.19 candidate coords (HID space) */
    USHORT         CandY[TOUCH_MAX_FINGERS];
    ULONG          AbsentRun[TOUCH_MAX_FINGERS]; /* v1.4.0.19 consecutive absent frames; release needs >=2 */
    ULONG          SameCoordRun[TOUCH_MAX_FINGERS];  /* v1.4.0.26 consecutive frames the confirmed slot's coords stayed identical; a frozen run = fw-stuck phantom */
    ULONG          StuckCooldown[TOUCH_MAX_FINGERS]; /* v1.4.0.26 frames to ignore a slot after a stuck-release (anti-flicker) */
    ULONG          PhantomDrop;                  /* v1.4.0.19 candidate contacts dropped before confirmation */
    ULONG          StuckReleases;                /* v1.4.0.26 fw-stuck phantom contacts force-released */
    ULONG          WindowDumpCount;              /* v1.4.0.27 touch windows frame-dumped so far (cap 12 since v1.4.0.28) */
    ULONG          WindowDumpRemain;             /* v1.4.0.27 frames left to dump in the current window */
    BOOLEAN        LastAnyDown;                  /* v1.4.0.27 previous iteration's anyDown; the FALSE->TRUE edge arms a window dump */
    ULONG          QueueOverflow;                /* v1.4.0.27 reports dropped on queue overflow (oldest-evict) */
    ULONG          QueuePeak;                    /* v1.4.0.27 high-water mark of the report queue depth */
    ULONG          IntNoData;                    /* v1.4.0.28 INT-high reads with no valid contact */
    ULONG          IntNoDataLog;                 /* v1.4.0.28 nodata frame-dump log count (cap 24) */
    ULONG          IntNoDataStreak;              /* v1.4.0.28 consecutive INT-high nodata reads */
    BOOLEAN        IntBackoff;                   /* v1.4.0.28 heartbeat backoff: skip INT-triggered reads */
    ULONG          IntQuietRun;                  /* v1.4.0.28 iterations inside backoff (resume at 125) */
    BOOLEAN        IntLatchOn;                   /* v1.4.0.39 TLMM GPIO162 raw-status edge latch armed */
    ULONG          IntLatchEdges;                /* v1.4.0.39 latched rising edges consumed (INT pulses seen) */
    ULONG          IntLatchLevels;               /* v1.4.0.39 idle IO-level samples that differed from idle level */
    ULONG          IntBackoffs;                  /* v1.4.0.28 times backoff engaged */
    ULONG          OorDrop;                      /* v1.4.0.28 contact blocks dropped: coords out of fw range */
    ULONG          EvtSkip;                      /* v1.4.0.28 id 1-10 blocks with evt outside 1/2 */
    ULONG          HoldRefresh;                  /* v1.4.0.19 no-move held refresh pushes (phantom suspects) */
    ULONG          HoldRefreshLog;               /* v1.4.0.19 rate-limited hold-refresh log count */
    ULONG          SuspLogCount;                 /* v1.4.0.19 first-sighting suspect log count (cap 48 since v1.4.0.27) */
    BOOLEAN        IntGated;         /* v1.4.0.21: idle reads gated by the INT line (Android model) */
    BOOLEAN        IntIdleValid;     /* v1.4.0.21: boot-sampled INT idle level is valid */
    ULONG          IntIdleLevel;     /* v1.4.0.21: majority-sampled INT idle level (0/1) */
    ULONGLONG      IntFallbackQpc;   /* v1.4.0.23: unused (fallback removed); kept for layout */
    BOOLEAN        ArmPending;       /* v1.4.0.32 non-blocking INT gate arm vote in progress */
    ULONG          ArmOnes;          /* v1.4.0.32 arm vote: samples that read high */
    ULONG          ArmCount;         /* v1.4.0.32 arm vote: samples taken */
    BOOLEAN        ArmIsFill;        /* v1.4.0.32 arm vote tag: TRUE = initial (fill) arm */
    ULONG          ArmIter;          /* v1.4.0.32 arm vote: iteration the vote started */
    ULONG          ArmRetries;       /* v1.4.0.32 arm votes aborted because the line was not idle */
    ULONG          NoDataGrace;      /* v1.4.0.33 free-poll reads left after an INT-empty frame */
    ULONG          NoDataGraceReads; /* v1.4.0.33 total grace reads (diagnostic) */
    ULONG          NoDataGraceHits;  /* v1.4.0.33 grace reads that delivered a contact frame */
    ULONG          IntResyncTry;     /* v1.4.0.31 INT-empty frame: page-resync + re-read attempts */
    ULONG          IntResyncOk;      /* v1.4.0.31 resync re-read that recovered a contact frame */
    ULONG          IntDataIters;     /* v1.4.0.21: iterations where INT showed the data level */
    ULONG          IntDataLog;       /* v1.4.0.21: rate-limited data-level log count (cap 24 since v1.4.0.28) */
    ULONG          FallbackReads;    /* v1.4.0.23: fallback removed, stays 0 (forensic confirmation) */
    ULONG          FallbackLog;      /* v1.4.0.23: unused (fallback removed) */
    ULONG          IntGateLog;       /* v1.4.0.21: gate on/off log count (cap 96 since v1.4.0.27) */
    ULONG          FastIdleRun;      /* v1.4.0.24: fast-mode reads since last real contact; re-arms the INT gate at >=30 (immune to idle-heartbeat FillRun resets) */
    KEVENT         LogLock;

    ULONG          SclkDiv;
    UCHAR          ChipId[6];
    UCHAR          FwVer;
    UCHAR          FwVerInv;
    UCHAR          IsCascade;
    ULONG          FlashOkCount;
    ULONG          FlashFailCount;
    ULONG          SpiErrors;
    ULONG          CsumErrors;
    ULONG          ReportsSent;
    ULONG          FrameSkipCount;   /* anomaly frames: id>10 incl. DATA_PROTOCOL (id=30) non-coordinate status frames (id=0 no-contact marker is normal traffic, not counted) */
    ULONG          Wdt77Run;         /* consecutive 0x77 frames (reflash at >=3; Lenovo patch-9 alignment) */
    ULONG          WdtFdFeRun;       /* consecutive 0xFD/0xFE frames (reflash at >10) */
    ULONG          IdleFrames;       /* frames without a down-contact (adaptive poll: 4ms -> 50ms at >=250) */
    ULONG          HealthTicks;      /* frames since last health log line (~60s at 4ms bring-up poll) */
    BOOLEAN        OnAc;             /* last GUID_ACDC_POWER_SOURCE state (PoAc=0/PoDc=1/PoHot=2) */
    /* touch-enrich state (dormant unless their gate is flipped) */
    ULONG          PenFrames;        /* pen tail frames with a known format id (TOUCH_T1_PEN) */
    ULONG          PenSamples;       /* pen coordinate blocks decoded */
    ULONG          DozeResends;      /* light-doze host command resends (TOUCH_T1_DOZE) */
    ULONGLONG      LastDownKpc;      /* KPC of last down-contact (doze arming) */
    BOOLEAN        PenDown;          /* pen contact held (release tracking) */
    BOOLEAN        DozeSent;         /* light-doze command outstanding */
    BOOLEAN        WantSleep;        /* display-off deep-sleep request (set by power cb) */
    BOOLEAN        SleepSent;        /* deep-sleep 0x11 actually sent by the thread */
    USHORT         FwPid;            /* fw project id from the fwinfo block (forensics) */
    PVOID          PowerCbReg2;      /* GUID_ACDC_POWER_SOURCE registration handle */

    NTSTATUS       LogCreateSt;
    NTSTATUS       LogWriteSt;
    ULONGLONG      LastIoctlFlushQpc; /* v1.4.0.18: IOCTL-storm flush gate stamp (0 = never) */
    BOOLEAN        LogPathReady;
    WCHAR          LogPath[260];
    CHAR           LogBuf[TOUCH_LOG_CAP];
    CHAR           LogSnapshot[TOUCH_LOG_CAP];
    ULONG          LogLen;
} TOUCH_DEV_EXT, *PTOUCH_DEV_EXT;

static const GUID GUID_CONSOLE_DISPLAY_STATE = {
    0x6FE69556u, 0x704Au, 0x47A0u, { 0x8Fu, 0x24u, 0xC2u, 0x8Du, 0x93u, 0x6Fu, 0xDAu, 0x47u }
};
static const GUID GUID_ACDC_POWER_SOURCE = {
    0x5D3E9A59u, 0xE9D5u, 0x4B00u, { 0xA6u, 0xBDu, 0xFFu, 0x34u, 0xFFu, 0x51u, 0x65u, 0x48u }
};

static BOOLEAN NvtWriteAddr(PTOUCH_DEV_EXT E, ULONG addr, UCHAR val); /* fwd: power-cb charge path */
static VOID LogAppendStr(PTOUCH_DEV_EXT E, PCSTR s);                 /* fwd: power-cb diagnostics */
static VOID LogAppendHex(PTOUCH_DEV_EXT E, ULONG v, ULONG digits);
static VOID LogFlushToFile(PTOUCH_DEV_EXT E);
static BOOLEAN NvtCustomCmd(PTOUCH_DEV_EXT E, UCHAR cmd, USHORT value); /* fwd: 0xBF vendor frame (TOUCH_T1_DOZE) */
static BOOLEAN NvtHostCmd2WithRb(PTOUCH_DEV_EXT E, UCHAR cmd);  /* fwd: charge 2B form + rb poll (TOUCH_T1_NOISE) */
static VOID NvtDownloadDiag(PTOUCH_DEV_EXT E, const NVT_BIN_PART *parts, ULONG partCount); /* fwd: dl failure forensics */
static ULONG RdLe32(const UCHAR *p); /* fwd: NvtDownloadDiag reads LE32 (defined later in file) */

static BOOLEAN TouchGuidEqual(const GUID *a, const GUID *b) {
    if (a->Data1 != b->Data1 || a->Data2 != b->Data2 || a->Data3 != b->Data3) return FALSE;
    for (ULONG i = 0; i < 8u; i++) if (a->Data4[i] != b->Data4[i]) return FALSE;
    return TRUE;
}

/* Display-off suspends the poll loop (WakeEvent); ACDC transitions drive the
   Lenovo patch-9 charge-noise host commands (gated TOUCH_T1_NOISE). */
static NTSTATUS TouchPowerSettingCb(LPCGUID SettingGuid, PVOID Value, ULONG ValueLength, PVOID Context) {
    PTOUCH_DEV_EXT E = (PTOUCH_DEV_EXT)Context;
    if (E == NULL || Value == NULL || ValueLength < sizeof(ULONG)) return STATUS_SUCCESS;
    ULONG st = *(const ULONG *)Value;
    if (SettingGuid != NULL && TouchGuidEqual(SettingGuid, &GUID_CONSOLE_DISPLAY_STATE)) {
        LONG off = (st == 2u) ? 1 : 0; /* GUID_CONSOLE_DISPLAY_STATE: 1=on, 2=off (dimmed keeps polling) - pre-batch-2 code tested st==0, which never occurs, so the DisplayOff suspension never armed */
        LONG prev = __atomic_exchange_n(&E->DisplayOff, off, __ATOMIC_SEQ_CST);
        if (prev != off) KeSetEvent(&E->WakeEvent, IO_NO_INCREMENT, FALSE);
#if TOUCH_T1_SLEEP
        E->WantSleep = (BOOLEAN)off; /* display-off deep-sleep request; the thread arms 0x11 (display-on runs the wake chain) */
#endif
    } else if (SettingGuid != NULL && TouchGuidEqual(SettingGuid, &GUID_ACDC_POWER_SOURCE)) {
        BOOLEAN onAc = (st == 0u); /* PoAc=0 / PoDc=1 / PoHot=2 */
        if (onAc != E->OnAc) {
            E->OnAc = onAc;
#if TOUCH_T1_NOISE
            {
                /* enrich: 2-byte direct form + fw-clear readback poll (patch 9 item 1) */
                BOOLEAN rb = NvtHostCmd2WithRb(E, onAc ? NVT_CMD_CHARGE_AC : NVT_CMD_CHARGE_DC);
                LogAppendStr(E, "T1 charge cmd="); LogAppendHex(E, onAc ? 0x53u : 0x51u, 2);
                LogAppendStr(E, " rb="); LogAppendHex(E, rb ? 1u : 0u, 1);
                LogAppendStr(E, "\r\n"); LogFlushToFile(E);
            }
#else
            LogAppendStr(E, "ACDC="); LogAppendHex(E, onAc ? 0u : 1u, 1);
            LogAppendStr(E, " (charge cmd gated off)\r\n"); LogFlushToFile(E);
#endif
        }
    }
    return STATUS_SUCCESS;
}

static PTOUCH_DEV_EXT GetMiniExt(PDEVICE_OBJECT DevObj) {
    PHID_DEVICE_EXTENSION hidExt = (PHID_DEVICE_EXTENSION)DevObj->DeviceExtension;
    return (PTOUCH_DEV_EXT)hidExt->MiniDeviceExtension;
}

static PDEVICE_OBJECT GetNextDev(PDEVICE_OBJECT DevObj) {
    PHID_DEVICE_EXTENSION hidExt = (PHID_DEVICE_EXTENSION)DevObj->DeviceExtension;
    return hidExt->NextDeviceObject;
}

/* ---- Boot log (PASSIVE_LEVEL; ESP path supplied by the live harness) ---- */
/* v1.4.0.18: the v1.4.0.16 compact set LogLen = cap-1, but every append gate
 * is "LogLen + 1 < cap", so after the FIRST wrap nothing could ever append
 * again: each later append re-ran compact, shifting the buffer one byte left
 * and stuffing one NUL at the tail. The v1417 ESP log showed exactly that
 * erosion - ~12K of text ground down by ~53K compacts, a 53K NUL tail, and
 * every T1/download/crash line eaten before the next flush. The new compact
 * drops the oldest half (copying only the live text extent, never the
 * terminator byte) and leaves cap/2 of free room, so appends resume and the
 * next compact comes ~cap/2 bytes later - amortized O(1), no DISPATCH-level
 * memmove storms. Caller holds E->Lock. */
static VOID LogCompactLocked(PTOUCH_DEV_EXT E) {
    static const CHAR kMarker[] = "\r\n=== LOG WRAPPED: oldest half dropped ===\r\n";
    const ULONG mlen = (ULONG)(sizeof(kMarker) - 1u);
    const ULONG cap  = (ULONG)sizeof(E->LogBuf);
    const ULONG keep = (cap / 2u) - mlen - 1u;
    const ULONG end  = E->LogLen; /* live text extent; LogBuf[end] is the NUL */
    if (end < keep + mlen + 1u) return; /* defensive: the gates never hit this */
    memmove(E->LogBuf + mlen, E->LogBuf + (end - keep), keep);
    memcpy(E->LogBuf, kMarker, mlen);
    E->LogLen = mlen + keep;
    E->LogBuf[E->LogLen] = 0;
}

static VOID LogAppendStr(PTOUCH_DEV_EXT E, PCSTR s) {
    KIRQL oldIrql = KeAcquireSpinLockRaiseToDpc(&E->Lock);
    if (E->LogLen + 1 >= sizeof(E->LogBuf)) LogCompactLocked(E);
    while (*s && E->LogLen + 1 < sizeof(E->LogBuf)) {
        E->LogBuf[E->LogLen++] = *s++;
    }
    E->LogBuf[E->LogLen] = 0;
    KeReleaseSpinLock(&E->Lock, oldIrql);
}

static VOID LogAppendHex(PTOUCH_DEV_EXT E, ULONG v, ULONG digits) {
    static const CHAR hex[] = "0123456789ABCDEF";
    KIRQL oldIrql = KeAcquireSpinLockRaiseToDpc(&E->Lock);
    if (E->LogLen + digits + 1 >= sizeof(E->LogBuf)) LogCompactLocked(E);
    for (LONG i = (LONG)digits - 1; i >= 0; i--) {
        if (E->LogLen + 1 < sizeof(E->LogBuf)) {
            E->LogBuf[E->LogLen++] = hex[(v >> (i * 4)) & 0xFu];
        }
    }
    E->LogBuf[E->LogLen] = 0;
    KeReleaseSpinLock(&E->Lock, oldIrql);
}

/* v1.4.0.10: monotonic timestamp (seconds.millis in hex) so driver markers
   can be ordered against each other and against setupapi event gaps.
   Spinlock-safe at any IRQL <= DISPATCH; callers that flush must be at
   PASSIVE. KeQuerySystemTime/KeQueryInterruptTime are ARM64 intrinsics
   (not in ntoskrnl.lib), so derive time from the exported QPC. */
static LARGE_INTEGER g_TouchQpcFreq; /* zero until first LogAppendTime call */
static VOID LogAppendTime(PTOUCH_DEV_EXT E) {
    LARGE_INTEGER now = KeQueryPerformanceCounter(NULL);
    ULONGLONG freq = (ULONGLONG)g_TouchQpcFreq.QuadPart;
    if (freq == 0ULL) {
        LARGE_INTEGER f;
        KeQueryPerformanceCounter(&f);
        freq = (ULONGLONG)f.QuadPart;
        if (freq == 0ULL) freq = 19200000ULL;
        g_TouchQpcFreq.QuadPart = (LONGLONG)freq;
    }
    ULONGLONG ticks = (ULONGLONG)now.QuadPart;
    ULONG secs = (ULONG)(ticks / freq);
    ULONG milli = (ULONG)((ticks % freq) * 1000ULL / freq);
    LogAppendStr(E, "t=");
    LogAppendHex(E, secs, 4);
    LogAppendStr(E, ".");
    LogAppendHex(E, milli, 3);
}

static VOID TouchRegLoadLogPath(PTOUCH_DEV_EXT E) {
    UNICODE_STRING keyPath;
    UNICODE_STRING valueName;
    OBJECT_ATTRIBUTES oa;
    HANDLE hk = NULL;
    union {
        ULONG Align;
        UCHAR Bytes[640];
    } q;
    ULONG got = 0;

    /* v1.4.0.11 default mapping: swap + invert Y (ccw landscape). The live
       harness writes TouchMapMode explicitly; this keeps sane behavior when
       the registry value is absent. */
    E->MapMode = 5u;

    RtlInitUnicodeString(&valueName, L"LogPath");
    RtlInitUnicodeString(&keyPath, L"\\Registry\\Machine\\System\\CurrentControlSet\\Services\\caihongtouch");
    InitObjAttr(&oa, &keyPath, OBJ_CASE_INSENSITIVE | OBJ_KERNEL_HANDLE);
    if (!NT_SUCCESS(ZwOpenKey(&hk, KEY_READ, &oa)) || hk == NULL) return;

    /* TouchMapMode (REG_DWORD) first: it must load even if LogPath is bad. */
    memset(&q, 0, sizeof(q));
    got = 0;
    RtlInitUnicodeString(&valueName, L"TouchMapMode");
    NTSTATUS ms = ZwQueryValueKey(hk, &valueName, 2u /* KeyValuePartialInformation */,
                                  &q, sizeof(q.Bytes), &got);
    if (NT_SUCCESS(ms) && got >= 16u && RdLe32(q.Bytes + 4u) == 4u && RdLe32(q.Bytes + 8u) == 4u) {
        E->MapMode = RdLe32(q.Bytes + 12u);
    }

    memset(&q, 0, sizeof(q));
    got = 0;
    RtlInitUnicodeString(&valueName, L"LogPath");
    NTSTATUS qs = ZwQueryValueKey(hk, &valueName, 2u /* KeyValuePartialInformation */,
                                  &q, sizeof(q.Bytes), &got);
    ZwClose(hk);
    if (!NT_SUCCESS(qs) || got < 12u) return;

    ULONG type = RdLe32(q.Bytes + 4u);
    ULONG bytes = RdLe32(q.Bytes + 8u);
    ULONG wchars = bytes / 2u;
    if (type != 1u /* REG_SZ */ || bytes < 4u || (bytes & 1u) != 0u ||
        got < 12u + bytes || wchars > sizeof(E->LogPath) / sizeof(E->LogPath[0])) {
        return;
    }
    memcpy(E->LogPath, q.Bytes + 12u, bytes);
    if (E->LogPath[wchars - 1u] != 0u) {
        memset(E->LogPath, 0, sizeof(E->LogPath));
        return;
    }
    E->LogPathReady = TRUE;
}

static VOID LogFlushToFile(PTOUCH_DEV_EXT E) {
    UNICODE_STRING path;
    OBJECT_ATTRIBUTES oa;
    IO_STATUS_BLOCK iosb;
    HANDLE h = NULL;
    NTSTATUS st;
    ULONG len;
    KIRQL oldIrql;

    KeWaitForSingleObject(&E->LogLock, Executive, KernelMode, FALSE, NULL);
    oldIrql = KeAcquireSpinLockRaiseToDpc(&E->Lock);
    len = E->LogLen;
    if (len > sizeof(E->LogSnapshot)) len = sizeof(E->LogSnapshot);
    memcpy(E->LogSnapshot, E->LogBuf, len);
    KeReleaseSpinLock(&E->Lock, oldIrql);

    RtlInitUnicodeString(&path, E->LogPathReady ? E->LogPath : L"\\SystemRoot\\caihongtouch.log");
    InitObjAttr(&oa, &path, OBJ_CASE_INSENSITIVE | OBJ_KERNEL_HANDLE);
    st = ZwCreateFile(&h, GENERIC_WRITE | SYNCHRONIZE, &oa, &iosb, NULL,
                      FILE_ATTRIBUTE_NORMAL, FILE_SHARE_READ, FILE_OPEN_IF,
                      FILE_SYNCHRONOUS_IO_NONALERT, NULL, 0);
    E->LogCreateSt = st;
    if (NT_SUCCESS(st) && h != NULL) {
        NTSTATUS ws = ZwWriteFile(h, NULL, NULL, NULL, &iosb, E->LogSnapshot, len, NULL, NULL);
        E->LogWriteSt = ws;
        (VOID)ZwFlushBuffersFile(h, &iosb);   /* make the step marker survive a hard crash (900E dump) */
        /* v1.4.0.16: truncate stale bytes past len - after a log wrap the
         * buffer shrinks and the file would otherwise keep the old tail. */
        {
            IO_STATUS_BLOCK iosbTrunc;
            FILE_END_OF_FILE_INFORMATION eofi;
            eofi.EndOfFile.QuadPart = (LONGLONG)len;
            (VOID)ZwSetInformationFile(h, &iosbTrunc, &eofi, sizeof(eofi), FileEndOfFileInformation);
        }
        ZwClose(h);
    }
    KeSetEvent(&E->LogLock, IO_NO_INCREMENT, FALSE);
}

/* v1.4.0.18: HIDCLASS/mshidkmdf internal-IOCTL traffic arrives as a storm
 * (~150 lines/s during the v1417 boot). Every line used to rewrite the whole
 * log file; with the 512K buffer that would be tens of MB/s of FAT32 writes.
 * v1.4.0.19: gate raised 250 ms -> 1 s - the v1418 boot logged ~8992 IOCTL
 * entries and the ESP FAT write storm is a death suspect; the lines still
 * land in the buffer and ride along with the next flush (IOCTL, PnP, or any
 * T1/crash marker, which stay unthrottled so the death sequence is always
 * persisted). */
static VOID TouchIoctlLogFlush(PTOUCH_DEV_EXT E) {
    ULONGLONG freq = (ULONGLONG)g_TouchQpcFreq.QuadPart;
    ULONGLONG now;
    if (freq == 0ULL) freq = 19200000ULL;
    now = (ULONGLONG)KeQueryPerformanceCounter(NULL).QuadPart;
    if (E->LastIoctlFlushQpc != 0ULL && (now - E->LastIoctlFlushQpc) < freq) {
        return;
    }
    E->LastIoctlFlushQpc = now;
    LogFlushToFile(E);
}

static VOID DelayMs(ULONG ms) {
    LARGE_INTEGER dly;
    dly.QuadPart = -10000LL * (LONGLONG)ms;
    KeDelayExecutionThread(KernelMode, FALSE, &dly);
}

/* v1.4.0.39-edgelatch: arm the TLMM GPIO162 raw rising-edge latch. The pin is forced
 * to plain input (func 0, OE 0); GIC enable stays 0 so nothing is ever delivered to
 * Windows while RAW_STATUS_EN still latches the edge in INTR_STATUS. */
static VOID Gpio162LatchArm(PTOUCH_DEV_EXT E, BOOLEAN logIt) {
    if (E->Gpio162Base == NULL) return;
    ULONG ctl  = ReadReg32((volatile ULONG *)(E->Gpio162Base + TLMM_GPIO_CTL_OFF));
    ULONG icfg = ReadReg32((volatile ULONG *)(E->Gpio162Base + TLMM_GPIO_INTR_CFG_OFF));
    ULONG newCtl  = ctl & ~(TLMM_GPIO_CTL_MUX_MASK | TLMM_GPIO_CTL_OE_BIT);
    ULONG newIcfg = (icfg & ~(TLMM_INTR_CFG_ENABLE | TLMM_INTR_CFG_POLARITY | TLMM_INTR_CFG_DETECT_MASK))
                    | TLMM_INTR_CFG_RAW_EN | TLMM_INTR_CFG_DETECT_POS | TLMM_INTR_CFG_POLARITY;
    WriteReg32((volatile ULONG *)(E->Gpio162Base + TLMM_GPIO_CTL_OFF), newCtl);
    WriteReg32((volatile ULONG *)(E->Gpio162Base + TLMM_GPIO_INTR_CFG_OFF), newIcfg);
    /* Clear any spurious latch raised while enabling RAW_STATUS_EN (pinctrl-msm does the same). */
    WriteReg32((volatile ULONG *)(E->Gpio162Base + TLMM_GPIO_INTR_STATUS_OFF), 0u);
    (void)ReadReg32((volatile ULONG *)(E->Gpio162Base + TLMM_GPIO_INTR_STATUS_OFF));
    E->IntLatchOn = TRUE;
    if (logIt) {
        LogAppendStr(E, "T1 G162 latch arm ctl="); LogAppendHex(E, ctl, 4);
        LogAppendStr(E, "->"); LogAppendHex(E, newCtl, 4);
        LogAppendStr(E, " icfg="); LogAppendHex(E, icfg, 4);
        LogAppendStr(E, "->"); LogAppendHex(E, newIcfg, 4);
        LogAppendStr(E, " rb="); LogAppendHex(E, ReadReg32((volatile ULONG *)(E->Gpio162Base + TLMM_GPIO_INTR_CFG_OFF)), 4);
        LogAppendStr(E, " stat="); LogAppendHex(E, ReadReg32((volatile ULONG *)(E->Gpio162Base + TLMM_GPIO_INTR_STATUS_OFF)), 2);
        LogAppendStr(E, "\r\n"); LogFlushToFile(E);
    }
}

/* Consume a latched INT edge: ack BEFORE the SPI read so an edge arriving during the
 * transfer latches again for the next loop iteration. */
static BOOLEAN Gpio162TakeEdge(PTOUCH_DEV_EXT E) {
    if (E->Gpio162Base == NULL || !E->IntLatchOn) return FALSE;
    if ((ReadReg32((volatile ULONG *)(E->Gpio162Base + TLMM_GPIO_INTR_STATUS_OFF)) & 1u) != 0u) {
        WriteReg32((volatile ULONG *)(E->Gpio162Base + TLMM_GPIO_INTR_STATUS_OFF), 0u);
        E->IntLatchEdges++;
        return TRUE;
    }
    return FALSE;
}

/* ---- TLMM GPIO bit-bang SPI transport on GPIO48..51 (replaces GENI QUPv3 SE4) ----
 * caihong (OnePlus Pad Pro, SM8650) locks the GCC/QUP clock registers behind
 * TrustZone/XPU: writing them from non-secure EL1 traps (UEFI CaiHongUsbPhy hit a
 * Synchronous External Abort there; our 1.0.0.2/1.0.0.3 GENI bring-up twice dumped
 * the SoC into Qualcomm DLOAD (900E)). Lenovo Y900 (mojito, SM8750P) solves it in
 * mojito_touch.c by driving the very same 4 pins as plain GPIO: no GCC vote, no
 * SE4 register access, no SMMU bypass, no DMA.
 *
 * pin map (caihong live DT: spi@a90000 pinctrl-0 = qupv3_se4_spi_pins):
 * GPIO48=MISO(qup1_se4_l0) 49=MOSI(l1) 50=CLK(l2) 51=CS(l3); cs-gpio=51,
 * reset-gpio=161, int=162 (nt36532@0 node).
 * TLMM pin pages: 0x0F100000 + pin*0x1000:  +0x00 CFG, +0x04 IN_OUT (bit0=IN, bit1=OUT)
 * The DT pinctrl@f000000 node base 0x0F000000 is the controller GLOBAL tile;
 * the per-pin register file is a separate tile at +0x100000 (SM8650 TLMM tiles;
 * matches tb710touch's proven GPIO161=0x0F1A1000/GPIO162=0x0F1A2000, mojito_touch
 * TLMM_PA(n)=0x0F100000+n*0x1000, Sharky TouchBoard.h TB_TLMM_BASE=0x0F100000,
 * and caihongprobe PE readouts). v1.1.0.0 used 0x0F030000 here (global tile) -
 * every GPIO48-51 write faulted the SoC (see header).
 * CFG = pull[1:0] | func<<2 | drv[2:0]<<6 | OE<<9
 * pin values = mojito_touch stock pinctrl: MISO in drv2, MOSI out drv2, CLK out
 * drv6, CS out drv4 pull-up (idle high). SPI mode 0, sample MISO at rising edge.
 */
#define BB_PIN_MISO  0u
#define BB_PIN_MOSI  1u
#define BB_PIN_CLK   2u
#define BB_PIN_CS    3u
#define BB_PAGE(p)   ((p) * 0x1000u)
#define BB_CFG       0x00u
#define BB_IO        0x04u

/* Bit delay. v1.3.0.0: scales with E->SclkDiv so the SeReinit(sclkDiv=3) slow
 * fallback is real (bit-bang has no hardware divider; 24 nops = nominal 9.6 MHz
 * class, 48 nops = half). */
static VOID BbDelay(PTOUCH_DEV_EXT E) {
    volatile ULONG i;
    ULONG n = (E->SclkDiv >= 3u) ? 48u : 24u;
    for (i = 0; i < n; i++) { __asm__ __volatile__("nop"); }
}

static ULONG BbRd(PTOUCH_DEV_EXT E, ULONG off) {
    return ReadReg32((volatile ULONG *)(E->TlmmSpiBase + off));
}

static VOID BbWr(PTOUCH_DEV_EXT E, ULONG off, ULONG v) {
    WriteReg32((volatile ULONG *)(E->TlmmSpiBase + off), v);
}

static VOID BbPinOut(PTOUCH_DEV_EXT E, ULONG pin, BOOLEAN high) {
    BbWr(E, BB_PAGE(pin) + BB_IO, high ? 2u : 0u);
}

static BOOLEAN BbPinIn(PTOUCH_DEV_EXT E, ULONG pin) {
    return (BbRd(E, BB_PAGE(pin) + BB_IO) & 1u) != 0u;
}

/* Map TLMM pages 48..51 and put the pins into GPIO bit-bang state.
 * v1.2.0.0: staged bb t1..t9 markers (flushed after every write group) so one
 * boot localizes any residual register trap to a single write, plus CFG/IO
 * readback proving the writes landed. */
static BOOLEAN TouchBbPrepare(PTOUCH_DEV_EXT E) {
    PHYSICAL_ADDRESS pa;

    if (E->TlmmSpiBase == NULL) {
        pa.QuadPart = (LONGLONG)TLMM_SPI48_PHYS;
        E->TlmmSpiBase = (PUCHAR)MmMapIoSpaceEx(pa, 0x4000u, PAGE_READWRITE | PAGE_NOCACHE);
    }
    if (E->TlmmSpiBase == NULL) return FALSE;
    LogAppendStr(E, "bb t1: map48-51 ok\r\n"); LogFlushToFile(E);

    /* idle levels before enabling outputs */
    BbWr(E, BB_PAGE(BB_PIN_CLK) + BB_IO, 0u);
    BbWr(E, BB_PAGE(BB_PIN_MOSI) + BB_IO, 0u);
    BbWr(E, BB_PAGE(BB_PIN_CS) + BB_IO, 2u);
    LogAppendStr(E, "bb t2: idle io\r\n"); LogFlushToFile(E);

    BbWr(E, BB_PAGE(BB_PIN_MISO) + BB_CFG, 0x081u); /* in,  drv2, pull-down */
    LogAppendStr(E, "bb t3: miso cfg\r\n"); LogFlushToFile(E);
    BbWr(E, BB_PAGE(BB_PIN_MOSI) + BB_CFG, 0x281u); /* out, drv2, pull-down, OE */
    LogAppendStr(E, "bb t4: mosi cfg\r\n"); LogFlushToFile(E);
    BbWr(E, BB_PAGE(BB_PIN_CLK)  + BB_CFG, 0x381u); /* out, drv6, pull-down, OE */
    LogAppendStr(E, "bb t5: clk cfg\r\n"); LogFlushToFile(E);
    BbWr(E, BB_PAGE(BB_PIN_CS)   + BB_CFG, 0x303u); /* out, drv4, keeper, OE (pull field 0b11=keeper; CS is driven so pull is don't-care) */
    LogAppendStr(E, "bb t6: cs cfg\r\n"); LogFlushToFile(E);
    BbWr(E, BB_PAGE(BB_PIN_CS)   + BB_IO,  2u);     /* CS high */
    LogAppendStr(E, "bb t7: cs high\r\n"); LogFlushToFile(E);

    if (E->Gpio162Base != NULL) {
        /* INT pin: plain input, CFG=0x2 (pull field 0b10=pull-up). v1.4.0.22:
           the NT36532 INT is open-drain active-low (idle released, data pulled
           low; live DT irq-gpio 0x2002 = falling edge => idle HIGH), so the
           released line NEEDS a pull-up to read HIGH. v1.4.0.21 used 0x3
           (keeper, no pull-up) which held the released line LOW - idle and data
           were indistinguishable and INT never fired on touch (v1421: the 3
           logged line-HIGH events all landed on FD crash frames; touch was
           caught by the fallback read instead). 0x2 makes idle read HIGH. */
        WriteReg32((volatile ULONG *)(E->Gpio162Base + 0x00u), 0x02u);
    }
    Gpio162LatchArm(E, TRUE); /* v1.4.0.39: edge latch on for the whole session */
    LogAppendStr(E, "bb t8: g162 int cfg\r\n"); LogFlushToFile(E);
    BbDelay(E);

    /* readback: the written CFG/IO words must round-trip (write-landed proof) */
    LogAppendStr(E, "bb t9: rb io48="); LogAppendHex(E, BbRd(E, BB_PAGE(0) + BB_IO), 2);
    LogAppendStr(E, " io49="); LogAppendHex(E, BbRd(E, BB_PAGE(1) + BB_IO), 2);
    LogAppendStr(E, " io50="); LogAppendHex(E, BbRd(E, BB_PAGE(2) + BB_IO), 2);
    LogAppendStr(E, " io51="); LogAppendHex(E, BbRd(E, BB_PAGE(3) + BB_IO), 2);
    LogAppendStr(E, " cfg48="); LogAppendHex(E, BbRd(E, BB_PAGE(0) + BB_CFG), 3);
    LogAppendStr(E, " cfg49="); LogAppendHex(E, BbRd(E, BB_PAGE(1) + BB_CFG), 3);
    LogAppendStr(E, " cfg50="); LogAppendHex(E, BbRd(E, BB_PAGE(2) + BB_CFG), 3);
    LogAppendStr(E, " cfg51="); LogAppendHex(E, BbRd(E, BB_PAGE(3) + BB_CFG), 3);
    LogAppendStr(E, " g162=");
    LogAppendHex(E, (E->Gpio162Base != NULL) ? ReadReg32((volatile ULONG *)(E->Gpio162Base + 0x00u)) : 0xFFFFFFFFu, 8);
    LogAppendStr(E, " int162io=");
    LogAppendHex(E, (E->Gpio162Base != NULL) ? ReadReg32((volatile ULONG *)(E->Gpio162Base + 0x04u)) : 0xFFFFFFFFu, 8);
    LogAppendStr(E, "\r\n");
    LogFlushToFile(E);
    return TRUE;
}

/* Kept under the old name: the protocol layer calls SeReinit() once before use.
 * v1.3.0.0: honors sclkDiv (the old code discarded it and hardcoded 2, which
 * made the 6.4 MHz-class fallback a no-op). */
static BOOLEAN SeReinit(PTOUCH_DEV_EXT E, ULONG sclkDiv) {
    E->SclkDiv = sclkDiv;
    if (!TouchBbPrepare(E)) {
        LogAppendStr(E, "bb: pin prep FAIL\r\n");
        LogFlushToFile(E);
        return FALSE;
    }
    return TRUE;
}

static BOOLEAN GeniSpiXfer(PTOUCH_DEV_EXT E, const UCHAR *tx, UCHAR *rx, ULONG len) {
    ULONG i;
    int b;

    if (len == 0u || len > 4096u) return FALSE;
    if (E->TlmmSpiBase == NULL) return FALSE;

    BbPinOut(E, BB_PIN_CS, FALSE);
    BbDelay(E);
    for (i = 0; i < len; i++) {
        UCHAR out = (tx != NULL) ? tx[i] : 0u;
        UCHAR in = 0u;
        for (b = 7; b >= 0; b--) {
            BbPinOut(E, BB_PIN_MOSI, ((out >> b) & 1u) != 0u);
            BbDelay(E);
            BbPinOut(E, BB_PIN_CLK, TRUE);
            BbDelay(E);
            if (rx != NULL && BbPinIn(E, BB_PIN_MISO)) {
                in |= (UCHAR)(1u << b);
            }
            BbPinOut(E, BB_PIN_CLK, FALSE);
            BbDelay(E);
        }
        if (rx != NULL) rx[i] = in;
    }
    BbDelay(E);
    BbPinOut(E, BB_PIN_CS, TRUE);
    BbDelay(E);
    return TRUE;
}


/* ---- Novatek NT36532 SPI Protocol (exact port of NT36XXX_SPI) ---- */
static BOOLEAN NvtSpiWrite(PTOUCH_DEV_EXT E, UCHAR *buf, ULONG len) {
    buf[0] = (UCHAR)(buf[0] | 0x80u);
    for (ULONG r = 0; r < 5u; r++) {
        if (GeniSpiXfer(E, buf, NULL, len)) return TRUE;
        E->SpiErrors++;   /* v1.3.0.0: counter was never incremented (T2) */
    }
    return FALSE;
}

static BOOLEAN NvtSpiRead(PTOUCH_DEV_EXT E, UCHAR *buf, ULONG len) {
    /* Linux NT36XXX_SPI: DUMMY_BYTES = 1, copy rbuf[2..len] -> buf[1..len-1] */
    UCHAR tx[128];
    UCHAR rx[128];
    if (len == 0 || len + 1u > sizeof(tx)) return FALSE;
    memset(tx, 0, len + 1u);
    tx[0] = (UCHAR)(buf[0] & 0x7Fu);
    for (ULONG r = 0; r < 5u; r++) {
        if (GeniSpiXfer(E, tx, rx, len + 1u)) {
            if (len > 1u) memcpy(buf + 1, rx + 2, len - 1u);
            return TRUE;
        }
        E->SpiErrors++;   /* v1.3.0.0: counter was never incremented (T2) */
    }
    return FALSE;
}

static BOOLEAN NvtSetPage(PTOUCH_DEV_EXT E, ULONG addr) {
    UCHAR buf[3];
    buf[0] = 0xFFu;
    buf[1] = (UCHAR)((addr >> 15) & 0xFFu);
    buf[2] = (UCHAR)((addr >> 7) & 0xFFu);
    return NvtSpiWrite(E, buf, 3u);
}

static BOOLEAN NvtWriteAddr(PTOUCH_DEV_EXT E, ULONG addr, UCHAR val) {
    UCHAR buf[2];
    if (!NvtSetPage(E, addr)) return FALSE;
    buf[0] = (UCHAR)(addr & 0x7Fu);
    buf[1] = val;
    return NvtSpiWrite(E, buf, 2u);
}

static VOID NvtSetResetPin(PTOUCH_DEV_EXT E, BOOLEAN high) {
    if (E->Gpio161Base == NULL) return;
    /* Ensure GPIO 161 is output (bit 9 = OE, func 0) */
    WriteReg32((volatile ULONG *)(E->Gpio161Base + 0x00), 0x200u);
    WriteReg32((volatile ULONG *)(E->Gpio161Base + 0x04), high ? 2u : 0u);
}

static VOID NvtEngReset(PTOUCH_DEV_EXT E) {
    /* eng reset pulse width: v1.3.0.0 carried the Lenovo-port 2ms; the
       sheng mainline study (delay 1 + 10), the reference Windows port (10ms)
       and Linux nvt_ts all sit at ~10ms - align to the consensus (T0' chipid
       readback validates the whole sequence). */
    NvtWriteAddr(E, NVT_ENG_RST_ADDR, 0x5Au);
    DelayMs(10);
}

/* Host command via EVENT_MAP_HOST_CMD (event-map offset 0x50, absolute
 * EVENT_BUF+0x50; Linux nvt_ts convention - page scheme cross-validated against
 * the mainline-adjacent NT36672A RFC port: 0xFF + addr>>15 + addr>>7). */
static BOOLEAN NvtSendHostCommand(PTOUCH_DEV_EXT E, UCHAR cmd) {
    return NvtWriteAddr(E, NVT_HOST_CMD_ADDR, cmd);
}

/* v1.4.0.37: 2-byte host command {cmd, val} at EVENT_MAP_HOST_CMD + the
 * fw-clear readback poll (same shape as the charge helper, but always
 * compiled). Used for the OEM probe-default commands from upstream issue #2
 * finding 4 that our driver never sent: EDGE_LIMIT {0x7A, 40}, CHARGE {0x51},
 * WATER_POLLING {0x7F, 0x07}. */
static BOOLEAN NvtHostCmd2(PTOUCH_DEV_EXT E, UCHAR cmd, UCHAR val) {
    UCHAR buf[3];
    ULONG i;
    if (!NvtSetPage(E, NVT_HOST_CMD_ADDR)) return FALSE;
    buf[0] = (UCHAR)(NVT_HOST_CMD_ADDR & 0x7Fu);
    buf[1] = cmd;
    buf[2] = val;
    if (!NvtSpiWrite(E, buf, 3u)) return FALSE;
    for (i = 0; i < 20u; i++) {
        memset(buf, 0, sizeof(buf));
        buf[0] = (UCHAR)(NVT_HOST_CMD_ADDR & 0x7Fu);
        if (NvtSpiRead(E, buf, 2u) && buf[1] == 0x00u) return TRUE;
        DelayMs(1);
    }
    return FALSE;
}

#if TOUCH_T1_NOISE
/* Direct 2-byte host command {cmd, 0x00} at EVENT_MAP_HOST_CMD + the Lenovo
 * patch-9 completion check: the fw clears the command byte after consuming
 * it, so poll the readback until 0x00 (rb). Charge dialect arbitrated
 * 4-source (Lenovo patch 9 / Linux nvt_power_supply_work / sheng
 * nvt_set_charger_mode / reference enum): direct form, NOT the 0xBF frame
 * (that frame is the vendor-extension dialect for scan-mode/baseline/doze).
 * Called only from the three charge send points below. */
static BOOLEAN NvtHostCmd2WithRb(PTOUCH_DEV_EXT E, UCHAR cmd) {
    UCHAR buf[3];
    ULONG i;
    if (!NvtSetPage(E, NVT_HOST_CMD_ADDR)) return FALSE;
    buf[0] = (UCHAR)(NVT_HOST_CMD_ADDR & 0x7Fu);
    buf[1] = cmd;
    buf[2] = 0x00u;
    if (!NvtSpiWrite(E, buf, 3u)) return FALSE;
    for (i = 0; i < 20u; i++) {
        memset(buf, 0, sizeof(buf));
        buf[0] = (UCHAR)(NVT_HOST_CMD_ADDR & 0x7Fu);
        if (NvtSpiRead(E, buf, 2u) && buf[1] == 0x00u) return TRUE; /* fw consumed + cleared */
        DelayMs(1);
    }
    return FALSE;
}
#endif

#if TOUCH_T1_DOZE
/* Vendor-extension command: 0xBF frame {0xBF, cmd, 0, lo, hi} at
 * EVENT_MAP_HOST_CMD; completion = fw clears the prefix byte (sheng
 * nvt_set_custom_cmd poll shape; reference ntfwupdate 35ms delay shape).
 * Applicability of the 0xBF dialect to the caihong HUAXING fw = T1 capture
 * item (OnePlus supply-chain fw vs Xiaomi dialect). */
static BOOLEAN NvtCustomCmd(PTOUCH_DEV_EXT E, UCHAR cmd, USHORT value) {
    UCHAR buf[6];
    ULONG t;
    for (t = 0; t < 5u; t++) {
        DelayMs(35);
        if (!NvtSetPage(E, NVT_EVENT_BUF_ADDR)) continue;
        buf[0] = (UCHAR)(NVT_EVENT_HOST_CMD & 0x7Fu);
        buf[1] = NVT_CUSTOM_CMD_PREFIX;
        buf[2] = cmd;
        buf[3] = 0x00u;
        buf[4] = (UCHAR)(value & 0xFFu);
        buf[5] = (UCHAR)((value >> 8) & 0xFFu);
        if (!NvtSpiWrite(E, buf, 6u)) continue;
        DelayMs(20);
        memset(buf, 0, sizeof(buf));
        buf[0] = (UCHAR)(NVT_EVENT_HOST_CMD & 0x7Fu);
        if (NvtSpiRead(E, buf, 2u) && buf[1] == 0x00u) return TRUE;
    }
    return FALSE;
}
#endif

/* Download-failure forensics (read-only; sheng/reference vendor-driver
 * shape): BLD-CRC flags at 0x1FB533 (bit2 crc_done, bit0 ilm ok, bit1 dlm
 * ok - same value the reference calls NT36XXX_PAGE_CRC 0x1FB535, ours is the
 * Linux/ sheng value) + golden vs result CRCs at g_ilm/g_dlm (0x1FB500/
 * 0x1FB504) and r_ilm/r_dlm (0x1FB520/0x1FB524) + SRAM 3-window readback
 * (ILM start / ILM end-32 / DLM start) against the image. Failure path only;
 * the working path never runs this. */
static VOID NvtDownloadDiag(PTOUCH_DEV_EXT E, const NVT_BIN_PART *parts, ULONG partCount) {
    UCHAR buf[40];
    ULONG i;
    NvtSetPage(E, NVT_BLD_CRC_ADDR);
    memset(buf, 0, sizeof(buf));
    buf[0] = (UCHAR)(NVT_BLD_CRC_ADDR & 0x7Fu);
    if (NvtSpiRead(E, buf, 2u)) {
        LogAppendStr(E, "dl diag: bld_crc_flags=0x"); LogAppendHex(E, buf[1], 2);
        LogAppendStr(E, "\r\n");
    }
    for (i = 0; i < 2u && i < partCount; i++) {
        ULONG gaddr = (i == 0u) ? NVT_G_ILM_CHECKSUM_ADDR : NVT_G_DLM_CHECKSUM_ADDR;
        ULONG raddr = (i == 0u) ? NVT_R_ILM_CHECKSUM_ADDR : NVT_R_DLM_CHECKSUM_ADDR;
        UCHAR gb[5], rb[5];
        NvtSetPage(E, gaddr);
        memset(gb, 0, sizeof(gb)); gb[0] = (UCHAR)(gaddr & 0x7Fu);
        (VOID)NvtSpiRead(E, gb, 5u);
        NvtSetPage(E, raddr);
        memset(rb, 0, sizeof(rb)); rb[0] = (UCHAR)(raddr & 0x7Fu);
        (VOID)NvtSpiRead(E, rb, 5u);
        LogAppendStr(E, "dl diag: p"); LogAppendHex(E, i, 1);
        LogAppendStr(E, " golden=0x"); LogAppendHex(E, RdLe32(gb + 1), 8);
        LogAppendStr(E, " result=0x"); LogAppendHex(E, RdLe32(rb + 1), 8);
        LogAppendStr(E, " bin=0x"); LogAppendHex(E, parts[i].Crc, 8);
        LogAppendStr(E, "\r\n");
    }
    if (partCount >= 2u && parts[0].Size >= 32u && parts[1].Size >= 32u) {
        struct { ULONG sram; ULONG bin; } w[3];
        UCHAR sram[32], img[32];
        ULONG badTotal = 0;
        w[0].sram = parts[0].SramAddr; w[0].bin = parts[0].BinAddr;                          /* ILM start */
        w[1].sram = parts[0].SramAddr + parts[0].Size - 32u; w[1].bin = parts[0].BinAddr + parts[0].Size - 32u; /* ILM end */
        w[2].sram = parts[1].SramAddr; w[2].bin = parts[1].BinAddr;                          /* DLM start */
        for (i = 0; i < 3u; i++) {
            ULONG j, bad = 0;
            if (w[i].bin + 32u > NVT_FW_BLOB_SIZE) continue;
            memset(sram, 0, sizeof(sram));
            NvtSetPage(E, w[i].sram);
            sram[0] = (UCHAR)(w[i].sram & 0x7Fu);
            if (!NvtSpiRead(E, sram, 32u)) continue;
            memcpy(img, g_NvtFwBlob + w[i].bin, 32u);
            for (j = 0; j < 32u; j++) if (sram[j + 1u] != img[j]) bad++;
            badTotal += bad;
            LogAppendStr(E, "dl diag: win"); LogAppendHex(E, i, 1);
            LogAppendStr(E, " bad="); LogAppendHex(E, bad, 2);
            LogAppendStr(E, "\r\n");
        }
        LogAppendStr(E, "dl diag: sram_bad_total="); LogAppendHex(E, badTotal, 2);
        LogAppendStr(E, "\r\n");
    }
    LogFlushToFile(E);
}

static VOID NvtBootloaderReset(PTOUCH_DEV_EXT E) {
    /* 0x69 -> SWRST_N8 (0x1FB43E): tb710 heritage, same IC family. Caution
       (UniXNU NT36672A RFC port, 2026-09): on some Novatek TDDI the 0x69 form
       also resets the display timing generator (LCD blackout); the alternative
       is SPI_RD_FAST <- 0x00. If T1 shows a display blackout during fw
       download on caihong, switch to the SPI_RD_FAST form. */
    /* 0x69 -> SWRST_N8 (0x1FB43E): tb710 heritage, same IC family. Caution
       (UniXNU NT36672A RFC port, 2026-09): on some Novatek TDDI the 0x69 form
       also resets the display timing generator (LCD blackout); the alternative
       is SPI_RD_FAST <- 0x00. If T1 shows a display blackout during fw
       download on caihong, switch to the SPI_RD_FAST form.
       enrich: pulse 6->5ms (reference/sheng/Linux consensus). */
    NvtWriteAddr(E, NVT_SWRST_SIF_ADDR, 0x69u);
    DelayMs(5);
}

static BOOLEAN NvtCheckChipId(PTOUCH_DEV_EXT E) {
    UCHAR buf[8];
    for (ULONG retry = 0; retry < 5u; retry++) {
        NvtBootloaderReset(E);
        NvtSetPage(E, NVT_CHIP_VER_TRIM_ADDR);
        memset(buf, 0, sizeof(buf));
        buf[0] = (UCHAR)(NVT_CHIP_VER_TRIM_ADDR & 0x7Fu);
        NvtSpiWrite(E, buf, 7u);

        memset(buf, 0, sizeof(buf));
        buf[0] = (UCHAR)(NVT_CHIP_VER_TRIM_ADDR & 0x7Fu);
        if (!NvtSpiRead(E, buf, 7u)) {
            DelayMs(10);
            continue;
        }
        memcpy(E->ChipId, buf + 1, 6u);
        if (buf[4] == 0x32u && buf[5] == 0x65u && buf[6] == 0x03u) {
            /* Check cascade bit at 0x1FB12C */
            NvtSetPage(E, NVT_ENB_CASC_ADDR);
            buf[0] = (UCHAR)(NVT_ENB_CASC_ADDR & 0x7Fu);
            buf[1] = 0;
            NvtSpiRead(E, buf, 2u);
            E->IsCascade = (buf[1] & 1u) ? 0 : 1;
            return TRUE;
        }
        DelayMs(10);
    }
    return FALSE;
}

static ULONG RdLe32(const UCHAR *p) {
    return (ULONG)p[0] | ((ULONG)p[1] << 8) | ((ULONG)p[2] << 16) | ((ULONG)p[3] << 24);
}

static VOID NvtSetBldCrcBank(PTOUCH_DEV_EXT E, ULONG desAddr, ULONG sramAddr,
                             ULONG lenAddr, ULONG size, ULONG gCsumAddr, ULONG crc) {
    UCHAR buf[5];
    NvtSetPage(E, desAddr);

    buf[0] = (UCHAR)(desAddr & 0x7Fu);
    buf[1] = (UCHAR)(sramAddr & 0xFFu);
    buf[2] = (UCHAR)((sramAddr >> 8) & 0xFFu);
    buf[3] = (UCHAR)((sramAddr >> 16) & 0xFFu);
    NvtSpiWrite(E, buf, 4u);

    buf[0] = (UCHAR)(lenAddr & 0x7Fu);
    buf[1] = (UCHAR)(size & 0xFFu);
    buf[2] = (UCHAR)((size >> 8) & 0xFFu);
    buf[3] = (UCHAR)((size >> 16) & 0xFFu);
    NvtSpiWrite(E, buf, 4u); /* HWCRC_LEN_3Bytes */

    buf[0] = (UCHAR)(gCsumAddr & 0x7Fu);
    buf[1] = (UCHAR)(crc & 0xFFu);
    buf[2] = (UCHAR)((crc >> 8) & 0xFFu);
    buf[3] = (UCHAR)((crc >> 16) & 0xFFu);
    buf[4] = (UCHAR)((crc >> 24) & 0xFFu);
    NvtSpiWrite(E, buf, 5u);
}

static BOOLEAN NvtWriteSram(PTOUCH_DEV_EXT E, ULONG sramAddr, ULONG binAddr, ULONG totalBytes) {
    static UCHAR s_Chunk[NVT_XFER_CHUNK + 4u];
    ULONG rem = totalBytes;

    while (rem > 0) {
        ULONG chunk = (rem < NVT_XFER_CHUNK) ? rem : NVT_XFER_CHUNK;
        if (!NvtSetPage(E, sramAddr)) return FALSE;
        s_Chunk[0] = (UCHAR)(sramAddr & 0x7Fu);
        memcpy(s_Chunk + 1, g_NvtFwBlob + binAddr, chunk);
        if (!NvtSpiWrite(E, s_Chunk, chunk + 1u)) return FALSE;
        sramAddr += chunk;
        binAddr  += chunk;
        rem      -= chunk;
    }
    return TRUE;
}

static BOOLEAN NvtWaitAutoCopy(PTOUCH_DEV_EXT E) {
    UCHAR buf[2];
    for (ULONG i = 0; i < 200u; i++) {
        NvtSetPage(E, NVT_TX_AUTO_COPY_EN);
        buf[0] = (UCHAR)(NVT_TX_AUTO_COPY_EN & 0x7Fu);
        buf[1] = 0xFFu;
        if (NvtSpiRead(E, buf, 2u) && buf[1] == 0x00u) return TRUE;
        DelayMs(1);
    }
    return FALSE;
}

static BOOLEAN NvtCheckResetState(PTOUCH_DEV_EXT E, UCHAR minState) {
    UCHAR buf[6];
    NvtSetPage(E, NVT_EVENT_BUF_ADDR | NVT_EVENT_RESET_COMPLETE);
    for (ULONG retry = 0; retry < 25u; retry++) {
        memset(buf, 0, sizeof(buf));
        buf[0] = NVT_EVENT_RESET_COMPLETE;
        if (NvtSpiRead(E, buf, 6u) && buf[1] >= minState && buf[1] <= 0xAFu) {
            return TRUE;
        }
        DelayMs(10);
    }
    return FALSE;
}

static BOOLEAN NvtGetFwInfo(PTOUCH_DEV_EXT E) {
    UCHAR buf[40];
    for (ULONG r = 0; r < 5u; r++) {
        NvtSetPage(E, NVT_EVENT_BUF_ADDR | NVT_EVENT_FWINFO);
        memset(buf, 0, sizeof(buf));
        buf[0] = NVT_EVENT_FWINFO;
        if (NvtSpiRead(E, buf, 39u) && (UCHAR)(buf[1] + buf[2]) == 0xFFu && buf[1] != 0u) {
            E->FwVer = buf[1];
            E->FwVerInv = buf[2];
            E->FwPid = (USHORT)(buf[35] | (buf[36] << 8)); /* sheng nvt_get_fw_info: pid at fwinfo bytes 34/35 LE */
            return TRUE;
        }
        DelayMs(20);
    }
    return FALSE;
}

static BOOLEAN NvtDownloadFirmware(PTOUCH_DEV_EXT E) {
    NVT_BIN_PART parts[32];
    ULONG headerEnd = RdLe32(g_NvtFwBlob + 0);
    UCHAR casc2nd   = (g_NvtFwBlob[0x20] & 0x02u) >> 1;
    UCHAR ovlyInfo  = (g_NvtFwBlob[0x28] & 0x10u) >> 4;
    UCHAR ovlyNum   = ovlyInfo ? (g_NvtFwBlob[0x28] & 0x0Fu) : 0u;
    ULONG infoNum   = 0;
    ULONG pos       = 0x30u;
    ULONG limit     = casc2nd ? (headerEnd / 2u) : headerEnd;
    while (pos < limit) { infoNum++; pos += 0x10u; }
    if (casc2nd) infoNum++;

    ULONG partCount = 2u + infoNum + ovlyNum;
    LogAppendStr(E, "T1 fw parse end=0x"); LogAppendHex(E, headerEnd, 4);
    LogAppendStr(E, " casc="); LogAppendHex(E, casc2nd, 1);
    LogAppendStr(E, " info="); LogAppendHex(E, infoNum, 2);
    LogAppendStr(E, " ovly="); LogAppendHex(E, ovlyNum, 2);
    LogAppendStr(E, " parts="); LogAppendHex(E, partCount, 2);
    LogAppendStr(E, "\r\n"); LogFlushToFile(E);
    if (partCount > 32u) {
        LogAppendStr(E, "T1 fw parse FAIL partCount\r\n"); LogFlushToFile(E);
        return FALSE;
    }

    BOOLEAN foundBinHdr = FALSE;
    for (ULONG i = 0; i < partCount; i++) {
        if (i < 2u) {
            parts[i].BinAddr  = RdLe32(g_NvtFwBlob + i * 12u);
            parts[i].SramAddr = RdLe32(g_NvtFwBlob + 4u + i * 12u);
            parts[i].Size     = RdLe32(g_NvtFwBlob + 8u + i * 12u);
            parts[i].Crc      = RdLe32(g_NvtFwBlob + 0x18u + i * 4u);
        } else if (i < 2u + infoNum) {
            ULONG p = (!foundBinHdr) ? (0x30u + 0x10u * (i - 2u)) : (headerEnd - 0x10u);
            parts[i].SramAddr = RdLe32(g_NvtFwBlob + p);
            parts[i].Size     = RdLe32(g_NvtFwBlob + p + 4u);
            parts[i].BinAddr  = RdLe32(g_NvtFwBlob + p + 8u);
            parts[i].Crc      = RdLe32(g_NvtFwBlob + p + 12u);
            if (parts[i].BinAddr < headerEnd && parts[i].Size != 0u) foundBinHdr = TRUE;
        } else {
            ULONG p = parts[1].BinAddr + 0x10u * (i - 2u - infoNum);
            parts[i].SramAddr = RdLe32(g_NvtFwBlob + p);
            parts[i].Size     = RdLe32(g_NvtFwBlob + p + 4u);
            parts[i].BinAddr  = RdLe32(g_NvtFwBlob + p + 8u);
            parts[i].Crc      = RdLe32(g_NvtFwBlob + p + 12u);
        }
        if (parts[i].BinAddr + parts[i].Size >= NVT_FW_BLOB_SIZE) {
            LogAppendStr(E, "T1 fw parse FAIL part="); LogAppendHex(E, i, 2);
            LogAppendStr(E, " bin=0x"); LogAppendHex(E, parts[i].BinAddr, 8);
            LogAppendStr(E, " size=0x"); LogAppendHex(E, parts[i].Size, 8);
            LogAppendStr(E, "\r\n"); LogFlushToFile(E);
            return FALSE;
        }
    }

    for (ULONG retry = 0; retry < 3u; retry++) {
        BOOLEAN ok = TRUE;
        UCHAR cmd[8];

        LogAppendStr(E, "T1 dl retry="); LogAppendHex(E, retry, 1);
        LogAppendStr(E, " bootreset\r\n"); LogFlushToFile(E);
        NvtBootloaderReset(E);
        NvtSetBldCrcBank(E, NVT_ILM_DES_ADDR, parts[0].SramAddr,
                         NVT_ILM_LENGTH_ADDR, parts[0].Size,
                         NVT_G_ILM_CHECKSUM_ADDR, parts[0].Crc);
        NvtSetBldCrcBank(E, NVT_DLM_DES_ADDR, parts[1].SramAddr,
                         NVT_DLM_LENGTH_ADDR, parts[1].Size,
                         NVT_G_DLM_CHECKSUM_ADDR, parts[1].Crc);
        LogAppendStr(E, "T1 dl crc-bank done\r\n"); LogFlushToFile(E);

        if (casc2nd) {
            /* CHECK_TX_AUTO_COPY_EN: write 0x56 to 0x1FC925 */
            NvtWriteAddr(E, NVT_TX_AUTO_COPY_EN, 0x56u);
            LogAppendStr(E, "T1 dl autocopy armed\r\n"); LogFlushToFile(E);
        }

        for (ULONG i = 0; i < partCount; i++) {
            if (parts[i].Size == 0u) continue;
            LogAppendStr(E, "T1 dl part="); LogAppendHex(E, i, 2);
            LogAppendStr(E, " bin=0x"); LogAppendHex(E, parts[i].BinAddr, 6);
            LogAppendStr(E, " sram=0x"); LogAppendHex(E, parts[i].SramAddr, 6);
            LogAppendStr(E, " size=0x"); LogAppendHex(E, parts[i].Size, 6);
            LogAppendStr(E, "\r\n"); LogFlushToFile(E);
            if (!NvtWriteSram(E, parts[i].SramAddr, parts[i].BinAddr, parts[i].Size + 1u)) {
                LogAppendStr(E, "T1 dl part FAIL index="); LogAppendHex(E, i, 2);
                LogAppendStr(E, "\r\n"); LogFlushToFile(E);
                ok = FALSE;
                break;
            }
        }
        if (!ok) continue;
        LogAppendStr(E, "T1 dl sram writes done\r\n"); LogFlushToFile(E);

        if (casc2nd && !NvtWaitAutoCopy(E)) {
            LogAppendStr(E, "T1 dl autocopy timeout\r\n"); LogFlushToFile(E);
            continue;
        }
        LogAppendStr(E, "T1 dl autocopy done\r\n"); LogFlushToFile(E);

        /* nvt_fw_crc_enable() */
        NvtSetPage(E, NVT_EVENT_BUF_ADDR);
        memset(cmd, 0, sizeof(cmd));
        cmd[0] = NVT_EVENT_RESET_COMPLETE;
        NvtSpiWrite(E, cmd, 7u);
        cmd[0] = NVT_EVENT_HOST_CMD;
        cmd[1] = 0xAEu;
        cmd[2] = 0x00u;
        NvtSpiWrite(E, cmd, 3u);

        /* nvt_boot_ready() */
        NvtWriteAddr(E, NVT_BOOT_RDY_ADDR, 0x01u);
        DelayMs(5);
        LogAppendStr(E, "T1 dl boot-ready sent\r\n"); LogFlushToFile(E);

        if (!NvtCheckResetState(E, 0xA0u)) {
            LogAppendStr(E, "T1 dl reset-state timeout\r\n"); LogFlushToFile(E);
            continue;
        }
        LogAppendStr(E, "T1 dl reset-state ok\r\n"); LogFlushToFile(E);
        if (!NvtGetFwInfo(E)) {
            LogAppendStr(E, "T1 dl fwinfo timeout\r\n"); LogFlushToFile(E);
            continue;
        }
        LogAppendStr(E, "T1 dl fwinfo ok\r\n"); LogFlushToFile(E);
#if TOUCH_T1_DOZE
        /* Post-download tail (sheng nvt_start_scanning shape; the reference
           port carries a partial tail without completion polls). 0xBF
           dialect applicability to the HUAXING fw = T1 capture item. */
        {
            BOOLEAN tail = TRUE;
            UCHAR db[3];
            tail &= NvtCustomCmd(E, NVT_CMD_SCAN_MODE, 0x00u);
            tail &= NvtCustomCmd(E, NVT_CMD_IDLE_BASELINE, 0x00u);
            if (NvtSetPage(E, NVT_DOZE_DELAY_ADDR)) {
                db[0] = (UCHAR)(NVT_DOZE_DELAY_ADDR & 0x7Fu);
                db[1] = 120u;
                db[2] = 0u;
                (VOID)NvtSpiWrite(E, db, 3u); /* doze interval 120 (sheng value) */
            }
            tail &= NvtCustomCmd(E, NVT_CMD_DOZE, 0x02u);
            LogAppendStr(E, "T1 dl tail="); LogAppendHex(E, tail ? 1u : 0u, 1);
            LogAppendStr(E, "\r\n"); LogFlushToFile(E);
        }
#endif
        /* Leave page on EVENT_BUF_ADDR for coordinate reads */
        NvtSetPage(E, NVT_EVENT_BUF_ADDR);
        return TRUE;
    }
    /* Failure path: read-only forensics (BLD-CRC flags + golden/result CRCs
       + SRAM 3-window readback) so the T1 decision-tree 'download failed'
       branch has fw-side evidence instead of a black box. */
    NvtDownloadDiag(E, parts, partCount);
    return FALSE;
}

static BOOLEAN NvtBootAndFlash(PTOUCH_DEV_EXT E) {
    /* Hardware reset pulse on GPIO 161 (RESX) + eng reset (exact Linux sequence) */
    LogAppendStr(E, "T1 boot reset begin\r\n"); LogFlushToFile(E);
    NvtSetResetPin(E, FALSE);
    DelayMs(2);
    NvtEngReset(E);
    NvtSetResetPin(E, TRUE);
    DelayMs(15);
    LogAppendStr(E, "T1 boot reset done\r\n"); LogFlushToFile(E);

    if (!NvtCheckChipId(E)) {
        /* Fallback to slower SCLK (6.4 MHz) if 9.6 MHz failed */
        if (E->SclkDiv != 3u) {
            SeReinit(E, 3u);
            NvtSetResetPin(E, FALSE);
            DelayMs(2);
            NvtEngReset(E);
            NvtSetResetPin(E, TRUE);
            DelayMs(15);
            if (!NvtCheckChipId(E)) {
                LogAppendStr(E, "T1 boot chipid FAIL slow\r\n"); LogFlushToFile(E);
                E->FlashFailCount++;
                return FALSE;
            }
        } else {
            LogAppendStr(E, "T1 boot chipid FAIL\r\n"); LogFlushToFile(E);
            E->FlashFailCount++;
            return FALSE;
        }
    }
    LogAppendStr(E, "T1 boot chipid ok\r\n"); LogFlushToFile(E);

    if (!NvtDownloadFirmware(E)) {
        LogAppendStr(E, "T1 download FAIL\r\n"); LogFlushToFile(E);
        E->FlashFailCount++;
        return FALSE;
    }
    LogAppendStr(E, "T1 download OK\r\n"); LogFlushToFile(E);
    E->FlashOkCount++;
    return TRUE;
}

/* ---- HID Report Queue & Pending Read IRP Completion ---- */
static VOID TouchPendingIrpsCompleted(PTOUCH_DEV_EXT E, ULONG count) {
    BOOLEAN signal = FALSE;
    KIRQL oldIrql = KeAcquireSpinLockRaiseToDpc(&E->Lock);

    if (count >= E->PendingIrpCount) {
        E->PendingIrpCount = 0u;
    } else {
        E->PendingIrpCount -= count;
    }
    signal = (E->PendingIrpCount == 0u);
    KeReleaseSpinLock(&E->Lock, oldIrql);

    if (signal) {
        KeSetEvent(&E->PendingIrpsDrained, IO_NO_INCREMENT, FALSE);
    }
}

static VOID TouchSignalIfPendingIrpsDrained(PTOUCH_DEV_EXT E) {
    BOOLEAN signal;
    KIRQL oldIrql = KeAcquireSpinLockRaiseToDpc(&E->Lock);

    signal = (E->PendingIrpCount == 0u);
    KeReleaseSpinLock(&E->Lock, oldIrql);

    if (signal) {
        KeSetEvent(&E->PendingIrpsDrained, IO_NO_INCREMENT, FALSE);
    }
}

static VOID TouchCancelReadIrp(PDEVICE_OBJECT DevObj, PIRP Irp) {
    PTOUCH_DEV_EXT E = GetMiniExt(DevObj);
    KIRQL oldIrql;
    BOOLEAN found = FALSE;

    IoReleaseCancelSpinLock(Irp->CancelIrql);

    oldIrql = KeAcquireSpinLockRaiseToDpc(&E->Lock);
    for (ULONG i = 0; i < MAX_PENDING_IRPS; i++) {
        if (E->PendingIrps[i] == Irp) {
            E->PendingIrps[i] = NULL;
            found = TRUE;
            break;
        }
    }
    KeReleaseSpinLock(&E->Lock, oldIrql);

    /* v1.4.0.10: buffered marker only - the cancel routine runs at DISPATCH
       and must not flush; the next PASSIVE flush emits this line, which tells
       us whether HIDCLASS cancelled the ping-pong reads before a REMOVE. */
    LogAppendTime(E);
    LogAppendStr(E, found ? " CANCEL read fired found=1\r\n" : " CANCEL read lost slot\r\n");

    Irp->IoStatus.Status = STATUS_CANCELLED;
    Irp->IoStatus.Information = 0;
    IofCompleteRequest(Irp, IO_NO_INCREMENT);

    if (found) {
        /* Count stays live until IofCompleteRequest, so REMOVE cannot return
           while a cancelled request is still on a completion path. */
        TouchPendingIrpsCompleted(E, 1u);
    } else {
        TLOG("cancel routine lost pending slot for IRP %p\n", Irp);
    }
}

static VOID TouchPushHidReport(PTOUCH_DEV_EXT E, const UCHAR rpt[HID_MAX_REPORT_LEN], UCHAR len) {
    PIRP irpToComplete = NULL;
    KIRQL oldIrql = KeAcquireSpinLockRaiseToDpc(&E->Lock);

    for (ULONG i = 0; i < MAX_PENDING_IRPS; i++) {
        PIRP cand = E->PendingIrps[i];
        if (cand != NULL) {
            if (IoSetCancelRoutine(cand, NULL) != NULL) {
                E->PendingIrps[i] = NULL;
                irpToComplete = cand;
                break;
            }
            /* Cancel owns the slot and its final completion reference. */
        }
    }

    if (irpToComplete == NULL) {
        if (E->QueueCount == REPORT_QUEUE_CAP) {
            E->QueueHead = (E->QueueHead + 1u) % REPORT_QUEUE_CAP;
            E->QueueCount--;
            E->QueueOverflow++; /* v1.4.0.27: oldest report evicted, Windows not draining fast enough */
        }
        if (len == 0u || len > HID_MAX_REPORT_LEN) len = HID_TOUCH_REPORT_LEN; /* paranoia; callers pass constants */
        memcpy(E->ReportQueue[E->QueueTail], rpt, len);
        E->ReportLen[E->QueueTail] = len;
        E->QueueTail = (E->QueueTail + 1u) % REPORT_QUEUE_CAP;
        E->QueueCount++;
        if (E->QueueCount > E->QueuePeak) E->QueuePeak = E->QueueCount; /* v1.4.0.27 high-water */
    }

    KeReleaseSpinLock(&E->Lock, oldIrql);

    if (irpToComplete != NULL) {
        PIO_STACK_LOCATION sp = IoGetCurrentIrpStackLocation(irpToComplete);
        NTSTATUS cst = STATUS_BUFFER_TOO_SMALL;
        ULONG cinfo = 0;
        BOOLEAN doLog = (E->ReportsSent < 8u); /* rate-limit: first 8 pushes */
        if (irpToComplete->UserBuffer != NULL && sp->Parameters.DeviceIoControl.OutputBufferLength >= HID_TOUCH_REPORT_LEN) {
            memcpy(irpToComplete->UserBuffer, rpt, HID_TOUCH_REPORT_LEN);
            irpToComplete->IoStatus.Status = STATUS_SUCCESS;
            irpToComplete->IoStatus.Information = HID_TOUCH_REPORT_LEN;
            E->ReportsSent++;
            cst = STATUS_SUCCESS;
            cinfo = HID_TOUCH_REPORT_LEN;
        } else {
            irpToComplete->IoStatus.Status = STATUS_BUFFER_TOO_SMALL;
            irpToComplete->IoStatus.Information = 0;
        }
        IofCompleteRequest(irpToComplete, IO_NO_INCREMENT);
        if (doLog) {
            /* Caller is the T1 thread (PASSIVE): flush so report flow is
               visible even if the system hangs right after. */
            LogAppendTime(E);
            LogAppendStr(E, " push complete st=0x"); LogAppendHex(E, (ULONG)cst, 8);
            LogAppendStr(E, " info="); LogAppendHex(E, cinfo, 2);
            LogAppendStr(E, "\r\n"); LogFlushToFile(E);
        }
        TouchPendingIrpsCompleted(E, 1u);
    }
}

static VOID TouchCancelAllPendingIrps(PTOUCH_DEV_EXT E) {
    PIRP list[MAX_PENDING_IRPS];
    ULONG count = 0;

    LogAppendStr(E, "CANCEL begin\r\n"); LogFlushToFile(E);
    KIRQL oldIrql = KeAcquireSpinLockRaiseToDpc(&E->Lock);

    for (ULONG i = 0; i < MAX_PENDING_IRPS; i++) {
        PIRP cand = E->PendingIrps[i];
        if (cand != NULL) {
            if (IoSetCancelRoutine(cand, NULL) != NULL) {
                E->PendingIrps[i] = NULL;
                list[count++] = cand;
            }
            /* If the exchange returned NULL, the cancel routine owns the
               slot. It can acquire E->Lock only after we release it. */
        }
    }
    E->QueueHead = E->QueueTail = E->QueueCount = 0;
    KeReleaseSpinLock(&E->Lock, oldIrql);
    LogAppendStr(E, "CANCEL lock released n="); LogAppendHex(E, count, 2);
    LogAppendStr(E, "\r\n"); LogFlushToFile(E);

    for (ULONG i = 0; i < count; i++) {
        LogAppendStr(E, "CANCEL complete begin i="); LogAppendHex(E, i, 2);
        LogAppendStr(E, "\r\n"); LogFlushToFile(E);
        list[i]->IoStatus.Status = STATUS_CANCELLED;
        list[i]->IoStatus.Information = 0;
        IofCompleteRequest(list[i], IO_NO_INCREMENT);
        LogAppendStr(E, "CANCEL complete done i="); LogAppendHex(E, i, 2);
        LogAppendStr(E, "\r\n"); LogFlushToFile(E);
    }
    if (count != 0u) {
        TouchPendingIrpsCompleted(E, count);
    }
    LogAppendStr(E, "CANCEL signal begin\r\n"); LogFlushToFile(E);
    TouchSignalIfPendingIrpsDrained(E);
    LogAppendStr(E, "CANCEL exit\r\n"); LogFlushToFile(E);
}

/* ---- Polling Thread: Reads NT36532 108-byte frames & emits Windows HID reports ---- */
static BOOLEAN VerifyPointChecksum(const UCHAR *pt) {
    UCHAR sum = 0;
    for (ULONG i = 0; i < POINT_CHECKSUM_LEN - 1u; i++) {
        sum = (UCHAR)(sum + pt[i + 1u]);
    }
    sum = (UCHAR)((~sum) + 1u);
    return (sum == pt[POINT_CHECKSUM_LEN]);
}

/* Read one register through the page scheme and log "tag=0xvv". Read-only;
 * used for crash-state forensics. */
static VOID NvtSnapReg(PTOUCH_DEV_EXT E, PCSTR tag, ULONG addr) {
    UCHAR buf[4];
    memset(buf, 0, sizeof(buf));
    buf[0] = (UCHAR)(addr & 0x7Fu);
    NvtSetPage(E, addr);
    if (NvtSpiRead(E, buf, 2u)) {
        LogAppendStr(E, " "); LogAppendStr(E, tag); LogAppendStr(E, "=0x");
        LogAppendHex(E, buf[1], 2);
    } else {
        LogAppendStr(E, " "); LogAppendStr(E, tag); LogAppendStr(E, "=--");
    }
}

/* Crash-state snapshot: the fw's own view of itself at the moment the fd/fe
 * spew starts. rst = RESET_COMPLETE (0xA0 init / 0xA1 ReK / 0xA2 ReK done /
 * 0xAF normal-run per the vendor reset-state enum), hs = HANDSHAKING pipe
 * byte, fw = FWINFO, crc = OPLUS crc_err_flag, ph1f/ph3f = OPLUS phase
 * registers (0xA5 = IC in phase III, the CRC reboot loop). */
static VOID NvtCrashSnapshot(PTOUCH_DEV_EXT E, ULONG iter) {
    LogAppendStr(E, "T1 snap @iter="); LogAppendHex(E, iter, 4);
    NvtSnapReg(E, "rst", NVT_EVENT_BUF_ADDR + 0x60u);
    NvtSnapReg(E, "hs",  NVT_EVENT_BUF_ADDR + 0x51u);
    NvtSnapReg(E, "fw",  NVT_EVENT_BUF_ADDR + 0x78u);
    NvtSnapReg(E, "crc", NVT_CRC_ERR_FLAG_ADDR);
    NvtSnapReg(E, "ph1f", NVT_PHASE_ADDR_MAP1F);
    NvtSnapReg(E, "ph3f", NVT_PHASE_ADDR_MAP3F);
    LogAppendStr(E, "\r\n");
    LogFlushToFile(E);
}

/* v1.4.0.16 starvation rescue: classify every polled frame into a 256-frame
 * window; fd >= 50% with zero real frames = the fw spews placeholders with no
 * contact data. The v1.4.0.15 boot showed such a [FD x10][fill x1] cadence
 * defeats the >10-consecutive rule (WdtFdFeRun resets every 11th frame), so
 * touch locked dead with no rescue ever firing again. Reflash with the same
 * cure + cooldown + post-reflash probe as the x11 path. */
#define STARVE_WIN     256u
#define STARVE_FD_TRIP 64u /* v1.4.0.17: was 128 (50%); the v1.4.0.16 boot showed
                           * crash windows sitting below the trip while touch was
                           * already dead; the real==0 guard still applies */

static VOID StarveNote(PTOUCH_DEV_EXT E, UCHAR cls, ULONG iter) {
    if (cls == 1u) E->StarveFd++;
    else if (cls == 2u) E->StarveReal++;
    else E->StarveFill++;
    E->StarveIdx++;
    if (E->StarveIdx < STARVE_WIN) return;
    E->StarveIdx = 0;
    E->StarveWindows++;
    LogAppendStr(E, "T1 win fd="); LogAppendHex(E, E->StarveFd, 3);
    LogAppendStr(E, " fill="); LogAppendHex(E, E->StarveFill, 3);
    LogAppendStr(E, " real="); LogAppendHex(E, E->StarveReal, 3);
    LogAppendStr(E, " w="); LogAppendHex(E, E->StarveWindows, 4);
    LogAppendStr(E, " @iter="); LogAppendHex(E, iter, 4);
    if (E->StarveFd >= STARVE_FD_TRIP && E->StarveReal == 0u && E->FdFeCooldown == 0u) {
        E->StarveReflashes++;
        LogAppendStr(E, " T1 STARVE reflash #"); LogAppendHex(E, E->StarveReflashes, 2);
        if (NvtBootAndFlash(E)) {
            LogAppendStr(E, " ok\r\n");
        } else {
            LogAppendStr(E, " FAIL\r\n");
        }
        E->FdFeCooldown = 100u; /* v1.4.0.17: was 500 (~25 s blind after each cure) */
        E->PostReflashProbe = 1u;
    } else {
        LogAppendStr(E, "\r\n");
    }
    LogFlushToFile(E);
    E->StarveFd = 0;
    E->StarveReal = 0;
    E->StarveFill = 0;
}

/* v1.4.0.24: sample the INT idle level (8x majority vote) and arm the
 * idle-read gate. Shared by the initial arm (FillRun>=30) and the robust
 * post-touch re-arm (FastIdleRun>=30). Polarity-agnostic majority vote over
 * ~40 ms rejects single-sample noise; sets IntIdleValid so the gate block
 * can skip idle EVENT_BUF reads (the fw-crash source). */
/* v1.4.0.32: NON-BLOCKING arm. The old 8 x DelayMs(5) majority vote was a
 * ~40 ms hole right after every touch (plus the 30 idle reads before it), and
 * the v1.4.0.31 boot showed rapid single taps landing in that hole and
 * vanishing with no log line at all. The vote is now one GPIO sample per loop
 * iteration (reads keep running), 8 samples ~1 ms apart. A vote that reads
 * mostly high is not idle -> abort and let the idle counter restart. */
static VOID NvtArmIntGate(PTOUCH_DEV_EXT E, PCSTR tag, ULONG iter) {
    E->ArmPending = TRUE;
    E->ArmOnes = 0u;
    E->ArmCount = 0u;
    E->ArmIsFill = (tag[0] == 'f') ? TRUE : FALSE;
    E->ArmIter = iter;
}

/* Called once per loop iteration while the vote is running. Returns TRUE when
 * the vote finished (armed or aborted). */
static BOOLEAN NvtArmVoteStep(PTOUCH_DEV_EXT E) {
    if (!E->ArmPending) return FALSE;
    if (E->Gpio162Base != NULL) {
        E->ArmOnes += (ReadReg32((volatile ULONG *)(E->Gpio162Base + 0x04u)) & 1u);
    }
    E->ArmCount++;
    if (E->ArmCount < 4u) return FALSE;
    E->ArmPending = FALSE;
    if (E->ArmOnes >= 2u) {
        E->ArmRetries++;
        E->FastIdleRun = 0;
        if (E->IntGateLog < 192u) {
            E->IntGateLog++;
            LogAppendStr(E, "T1 int gate arm abort (not idle) @iter="); LogAppendHex(E, E->ArmIter, 4);
            LogAppendStr(E, " ones="); LogAppendHex(E, E->ArmOnes, 2);
            LogAppendStr(E, "\r\n"); LogFlushToFile(E);
        }
        return TRUE;
    }
    E->IntIdleLevel = 0u;
    E->IntIdleValid = TRUE;
    E->IntGated = TRUE;
    /* v1.4.0.39: fresh idle -> clear any edge latched during the active phase */
    Gpio162LatchArm(E, FALSE);
    E->IntFallbackQpc = 0ULL;
    if (E->IntGateLog < 192u) {
        E->IntGateLog++;
        LogAppendStr(E, "T1 int gate on (");
        LogAppendStr(E, E->ArmIsFill ? "fill" : "rearm");
        LogAppendStr(E, ") @iter=");
        LogAppendHex(E, E->ArmIter, 4);
        LogAppendStr(E, " idle=");
        LogAppendHex(E, E->IntIdleLevel, 1);
        LogAppendStr(E, " ones=");
        LogAppendHex(E, E->ArmOnes, 2);
        LogAppendStr(E, " nb=1");
        LogAppendStr(E, "\r\n");
        LogFlushToFile(E);
    }
    return TRUE;
}

static VOID TouchThread(PVOID Ctx) {
    PTOUCH_DEV_EXT E = (PTOUCH_DEV_EXT)Ctx;
    UCHAR pt[POINT_DATA_LEN + 4u];
    BOOLEAN prevDown[TOUCH_MAX_FINGERS];
    USHORT  prevX[TOUCH_MAX_FINGERS];
    USHORT  prevY[TOUCH_MAX_FINGERS];
    LARGE_INTEGER freq;
    ULONG idleTicks = 0;
    ULONG badRun = 0;
    ULONG loggedEvents = 0;
    ULONG loopIter = 0;

    memset(prevDown, 0, sizeof(prevDown));
    memset(prevX, 0, sizeof(prevX));
    memset(prevY, 0, sizeof(prevY));
    KeQueryPerformanceCounter(&freq);
    if (freq.QuadPart <= 0) freq.QuadPart = 19200000LL;

    LogAppendStr(E, "caihong NT36532 touch driver v1.4.0.17 start\r\n");
    LogFlushToFile(E);
    E->LastDownKpc = (ULONGLONG)KeQueryPerformanceCounter(NULL).QuadPart; /* doze arming baseline */

    LogAppendStr(E, "T1 SeReinit begin\r\n"); LogFlushToFile(E);
    if (!SeReinit(E, 2u)) {
        LogAppendStr(E, "SeReinit failed!\r\n");
        LogFlushToFile(E);
        E->Running = 0;
        KeSetEvent(&E->ThreadDone, IO_NO_INCREMENT, FALSE);
        PsTerminateSystemThread(STATUS_SUCCESS);
        return;
    }
    LogAppendStr(E, "T1 SeReinit ok\r\n"); LogFlushToFile(E);

    if (NvtBootAndFlash(E)) {
        TLOG("NT36532 ready: id=%02X %02X %02X %02X %02X %02X casc=%u fw=0x%02X/~0x%02X\n",
             E->ChipId[0], E->ChipId[1], E->ChipId[2], E->ChipId[3], E->ChipId[4], E->ChipId[5],
             E->IsCascade, E->FwVer, E->FwVerInv);
        LogAppendStr(E, "NT36532 OK id=");
        for (ULONG k = 0; k < 6u; k++) { LogAppendHex(E, E->ChipId[k], 2); }
        LogAppendStr(E, " casc="); LogAppendHex(E, E->IsCascade, 1);
        LogAppendStr(E, " fw=0x"); LogAppendHex(E, E->FwVer, 2);
        LogAppendStr(E, " sclkDiv="); LogAppendHex(E, E->SclkDiv, 1);
        LogAppendStr(E, " pid=0x"); LogAppendHex(E, E->FwPid, 4);
        LogAppendStr(E, "\r\n");
        /* v1.4.0.37: OEM probe-default commands (upstream issue #2, finding 4).
         * Upstream measured them as accepted (readback 0x00) but neutral; sent
         * once here so this build can confirm on the same firmware. */
        {
            BOOLEAN e1 = NvtHostCmd2(E, 0x7Au, 0x28u); /* EDGE_LIMIT 40 */
            BOOLEAN e2 = NvtHostCmd2(E, 0x51u, 0x00u); /* CHARGE (DC) */
            BOOLEAN e3 = NvtHostCmd2(E, 0x7Fu, 0x07u); /* WATER_POLLING */
            LogAppendStr(E, "T1 oeminit edge="); LogAppendHex(E, e1 ? 1u : 0u, 1);
            LogAppendStr(E, " chg="); LogAppendHex(E, e2 ? 1u : 0u, 1);
            LogAppendStr(E, " water="); LogAppendHex(E, e3 ? 1u : 0u, 1);
            LogAppendStr(E, "\r\n"); LogFlushToFile(E);
        }
#if TOUCH_T1_NOISE
        /* boot-time AC form (Lenovo patch 9: 开机下发 0x53); ACDC callback
           maintains thereafter. enrich: 2-byte direct form {0x53,0x00} +
           fw-clear readback poll (patch-9 item 1; sheng/Linux shape). */
        {
            BOOLEAN rb = NvtHostCmd2WithRb(E, NVT_CMD_CHARGE_AC);
            LogAppendStr(E, "T1 charge cmd=53 boot rb="); LogAppendHex(E, rb ? 1u : 0u, 1);
            LogAppendStr(E, "\r\n"); LogFlushToFile(E);
        }
        E->OnAc = TRUE; /* state parity with the AC form just sent - PoRegisterPowerSettingCallback delivers no initial state, so without this the fw-reload resend (below) would fire the DC form on a never-transitioned boot until the first real ACDC event */
#endif
    } else {
        TLOG("NT36532 init failed: id=%02X %02X %02X %02X %02X %02X spiErr=%u\n",
             E->ChipId[0], E->ChipId[1], E->ChipId[2], E->ChipId[3], E->ChipId[4], E->ChipId[5], E->SpiErrors);
        LogAppendStr(E, "NT36532 INIT FAIL id=");
        for (ULONG k = 0; k < 6u; k++) { LogAppendHex(E, E->ChipId[k], 2); }
        LogAppendStr(E, " spiErr=0x"); LogAppendHex(E, E->SpiErrors, 8);
        LogAppendStr(E, "\r\n");
    }
    LogFlushToFile(E);
    LogAppendStr(E, "T1 loop enter stop=");
    LogAppendHex(E, (ULONG)E->StopFlag, 1);
    LogAppendStr(E, " rem="); LogAppendHex(E, (ULONG)E->Removing, 1);
    LogAppendStr(E, " throbj="); LogAppendHex(E, (E->ThreadObj != NULL) ? 1u : 0u, 1);
    LogAppendStr(E, " cb1="); LogAppendHex(E, (E->PowerCbReg != NULL) ? 1u : 0u, 1);
    LogAppendStr(E, " cb2="); LogAppendHex(E, (E->PowerCbReg2 != NULL) ? 1u : 0u, 1);
    LogAppendStr(E, " pend="); LogAppendHex(E, E->PendingIrpCount, 2);
    LogAppendStr(E, "\r\n");
    LogFlushToFile(E);

    while (!E->StopFlag) {
        BOOLEAN diagIter;
        if (loopIter == 0u) {
            LogAppendStr(E, "T1 loop body\r\n");
            LogFlushToFile(E);
        }
        loopIter++;
        if (loopIter == 1u) {
            LogAppendStr(E, "T1 post-inc\r\n");
            LogFlushToFile(E);
        }
        diagIter = (loopIter <= 3u) || (loopIter == 10u) || (loopIter == 25u) ||
                   (loopIter == 100u) || (loopIter == 250u) || (loopIter == 500u) ||
                   (loopIter == 1000u) || (loopIter == 1250u) || (loopIter == 1251u) ||
                   (loopIter == 1500u) || (loopIter == 2000u) || (loopIter == 5000u) ||
                   (loopIter == 10000u) || (loopIter == 15000u);
        if (diagIter) {
            if (loopIter == 1u) {
                LogAppendStr(E, "T1 post-diag\r\n");
                LogFlushToFile(E);
                LogAppendStr(E, "T1 iter=0001 begin\r\n");
                LogFlushToFile(E);
            }
            LogAppendStr(E, "T1 iter="); LogAppendHex(E, loopIter, 4);
            LogAppendStr(E, " begin stop="); LogAppendHex(E, (ULONG)E->StopFlag, 1);
            LogAppendStr(E, " display="); LogAppendHex(E, (ULONG)E->DisplayOff, 1);
            LogAppendStr(E, " timer="); LogAppendHex(E, E->TimerResSet ? 1u : 0u, 1);
            LogAppendStr(E, " hid="); LogAppendHex(E, (ULONG)E->HidEntered, 4);
            LogAppendStr(E, " last="); LogAppendHex(E, (ULONG)E->HidLastCode, 8);
            LogAppendStr(E, " out="); LogAppendHex(E, (ULONG)E->HidLastOutLen, 4);
            LogAppendStr(E, " pend="); LogAppendHex(E, E->PendingIrpCount, 2);
            LogAppendStr(E, " max="); LogAppendHex(E, (ULONG)E->HidPendingMax, 2);
            LogAppendStr(E, "\r\n");
            LogFlushToFile(E);
            if (loopIter == 1u) {
                LogAppendStr(E, "T1 iter=0001 committed\r\n");
                LogFlushToFile(E);
            }
        }
        if (__atomic_load_n(&E->DisplayOff, __ATOMIC_ACQUIRE)) {
            if (E->TimerResSet) {
                ExSetTimerResolution(10000u, FALSE);
                E->TimerResSet = FALSE;
            }
#if TOUCH_T1_SLEEP
            /* Deep-sleep arm (Linux nvt_ts suspend shape: direct 0x11 at
               EVENT_MAP_HOST_CMD). Documented trade-off: the IC stops
               scanning, so wake-on-touch is dead until the display-on wake
               chain below runs (reflash + state wait + charge resend - the
               Linux nvt_ts resume shape, which reloads fw on every resume
               for the same reason). Flip = product decision (power vs
               tap-to-wake). */
            if (E->WantSleep && !E->SleepSent) {
                (VOID)NvtSendHostCommand(E, NVT_CMD_ENTER_SLEEP);
                E->SleepSent = TRUE;
                LogAppendStr(E, "T1 sleep 0x11 sent\r\n"); LogFlushToFile(E);
            }
#endif
            KeClearEvent(&E->WakeEvent);
            if (E->StopFlag) break;
            if (__atomic_load_n(&E->DisplayOff, __ATOMIC_ACQUIRE)) {
                if (diagIter) {
                    LogAppendStr(E, "T1 displayoff wait\r\n");
                    LogFlushToFile(E);
                }
                (void)KeWaitForSingleObject(&E->WakeEvent, Executive, KernelMode, FALSE, NULL);
            }
            continue;
        }
#if TOUCH_T1_SLEEP
        /* Deep-sleep wake chain (Linux nvt_ts resume + reference power.c
           display-on shape): the 0x11 deep sleep burns the MCU fw state, so
           wake = transport re-init + full fw download + reset-state/fwinfo
           handshake + charge command resend. Runs once per display-off->on
           cycle, gated by the same flip as the arm above. */
        if (E->SleepSent) {
            E->SleepSent = FALSE;
            SeReinit(E, E->SclkDiv);
            if (NvtBootAndFlash(E)) {
                LogAppendStr(E, "T1 wake reflash ok\r\n");
#if TOUCH_T1_NOISE
                (VOID)NvtHostCmd2WithRb(E, E->OnAc ? NVT_CMD_CHARGE_AC : NVT_CMD_CHARGE_DC);
#endif
            } else {
                LogAppendStr(E, "T1 wake reflash FAIL\r\n");
            }
            LogFlushToFile(E);
        }
#endif
        if (diagIter) {
            LogAppendStr(E, "T1 timer begin\r\n");
            LogFlushToFile(E);
        }
        if (!E->TimerResSet) {
            ExSetTimerResolution(10000u, TRUE);
            E->TimerResSet = TRUE;
        }
        if (diagIter) {
            LogAppendStr(E, "T1 timer done\r\n");
            LogFlushToFile(E);
        }
        /* Adaptive poll (R3/UniXNU-sheng behavior): 4ms bring-up headroom;
         * 50ms after 250 frames (~1s) without a down-contact (IC active scan
         * ~120Hz - sheng median report interval 8.3ms; uke polling ~58fps stable).
         * v1.4.0.20: FillRun feeds the slow decision too - the old IdleFrames
         * gate never fired because FF fill frames skip the accounting (they
         * continue at the csum gate), so idle polling sat at 4ms forever.
         * >=250 consecutive fills (~2.4s untouched) -> 50ms: 5x fewer idle
         * EVENT_BUF reads while the panel is untouched. */
        {
            /* v1.4.0.29: 4 -> 1 ms touch-window poll (ExSetTimerResolution(1 ms)
             * is already set at bring-up; KeDelayExecutionThread(1) lands ~1-2 ms).
             * Per-frame read+push latency drops 4x. Duplicate reads of the ~6-8 ms
             * fw frame are filtered by the moved/refresh checks below, so the
             * Windows push rate stays at the fw report rate. */
            ULONG pollMs = (E->IdleFrames >= 250u || E->FillRun >= 250u) ? 50u : 1u;
            /* v1.4.0.28: gated idle runs dense 250us INT sampling below -
             * skip the coarse delay so the dense window is not diluted. */
            BOOLEAN gatedDense = (E->Gpio162Base != NULL && E->IntGated && E->IntIdleValid && !E->IntBackoff);
            if (diagIter) {
                LogAppendStr(E, "T1 delay begin ms="); LogAppendHex(E, pollMs, 4);
                LogAppendStr(E, gatedDense ? " dense\r\n" : "\r\n"); LogFlushToFile(E);
            }
            if (!gatedDense) DelayMs(pollMs);
            else if (E->IntLatchOn) DelayMs(1u); /* v1.4.0.39: hardware latch holds any INT edge; sleep instead of busy-poll */
            if (diagIter) {
                LogAppendStr(E, "T1 delay done\r\n");
                LogFlushToFile(E);
            }
        }
        if (E->StopFlag) break;

        /* If never flashed successfully yet, retry every 2 seconds */
        if (E->FlashOkCount == 0) {
            idleTicks++;
            if (idleTicks >= 500u) {
                idleTicks = 0;
                SeReinit(E, E->SclkDiv);
                if (NvtBootAndFlash(E)) {
                    LogAppendStr(E, "Retry NT36532 OK fw=0x"); LogAppendHex(E, E->FwVer, 2); LogAppendStr(E, "\r\n");
#if TOUCH_T1_NOISE
                    (VOID)NvtHostCmd2WithRb(E, E->OnAc ? NVT_CMD_CHARGE_AC : NVT_CMD_CHARGE_DC); /* patch 9: re-send on fw reload (enrich: 2B form + rb poll) */
#endif
                    LogFlushToFile(E);
                }
            }
            continue;
        }

        E->HealthTicks++; /* v1.4.0.21: count every iteration (gated skips included) */
        /* v1.4.0.24: robust gate re-arm. The old FillRun>=30 arm was defeated
         * by idle heartbeat frames (valid-csum FF + id=0 markers) that route
         * through the valid-frame path and reset FillRun, so after a touch the
         * gate never re-armed and fast-mode idle reads crashed the fw (v1423:
         * 3 crashes, every one right after a touch window). FastIdleRun counts
         * every fast-mode read and resets ONLY on a real contact (anyDown) or a
         * crash signature, so it accumulates straight through the heartbeat
         * interleaving. At >=30 idle reads (~120 ms untouched) re-sample the
         * INT idle level and re-arm the gate. */
        if (E->Gpio162Base != NULL && !E->IntGated && !E->ArmPending && E->FastIdleRun >= 2u) {
            NvtArmIntGate(E, "rearm", loopIter);
            E->FastIdleRun = 0;
        }
        /* v1.4.0.32: advance the non-blocking arm vote (one sample per loop). */
        if (E->ArmPending) (VOID)NvtArmVoteStep(E);
        /* v1.4.0.21: INT-gated idle reads (Android model). v1420 forensics:
           the fw dies from the IDLE EVENT_BUF read count (36-255 consecutive
           idle reads = crash, variable; real touch data keeps it alive), and
           every reflash costs 3-5 s of blind touch. Android survives because
           it reads on the INT edge, not on a timer. Gate the idle reads on
           GPIO162: the idle level is sampled by majority vote when the gate
           arms (30 consecutive fill frames = panel idle proven), a read
           happens only when the line differs from that idle level
           (polarity-agnostic). v1.4.0.23: NO fallback read - the INT line is
           proven working (v1422), and every fallback read is idle-read fw
           poison that piles onto the ~36-read crash threshold. Gpio162Base==
           NULL or an un-sampled idle level -> always read (old behavior). */
        BOOLEAN readViaInt = FALSE; /* v1.4.0.28: this iteration's read was INT-triggered */
        if (E->Gpio162Base != NULL && E->IntGated && E->IntIdleValid) {
            /* v1.4.0.33: after an INT pulse whose EVENT_BUF was all FF, the
             * fw sometimes delivers the frame a few ms later WITHOUT another
             * INT. Open a short free-poll grace window (reads every loop
             * iteration, no INT needed) so that frame can still land; 12
             * reads stays far below the ~36-idle-read fw crash threshold. */
            if (E->NoDataGrace > 0u && !E->IntBackoff) {
                E->NoDataGrace--;
                E->NoDataGraceReads++;
                goto nvt_do_read;
            }
            if (E->IntBackoff) {
                /* v1.4.0.28: heartbeat-FF backoff. Six consecutive INT-high
                 * reads with no valid contact = the fw pulsing INT on idle
                 * heartbeats; each is an idle EVENT_BUF read that piles onto
                 * the ~36-read crash threshold. Stop reading on INT-high;
                 * resume dense sampling after 125 quiet iterations (~0.5 s). */
                E->IntQuietRun++;
                if (E->IntQuietRun >= 500u) { /* v1.4.0.29: 125->500 for the 1 ms poll (still ~0.5 s) */
                    E->IntBackoff = FALSE;
                    E->IntNoDataStreak = 0u;
                    E->IntQuietRun = 0u;
                    LogAppendStr(E, "T1 int backoff off @iter="); LogAppendHex(E, loopIter, 4);
                    LogAppendStr(E, "\r\n"); LogFlushToFile(E);
                }
                continue;
            }
            /* v1.4.0.28: dense INT sampling. One 4 ms sample per iteration
             * misses short fw INT pulses - a tap or swipe start carries few,
             * sparse pulses and stayed invisible until a dense motion-phase
             * pulse happened to be hit (v1427: feedback started mid-swipe,
             * taps often dead). v1.4.0.29: 250 -> 125 us samples (v1428 proved
             * the mechanism: 32 windows, nod=0 - every INT-high read was a real
             * contact, zero heartbeat false-positives); touchdown now caught
             * within ~125 us. The v1.4.0.21 gating rationale is unchanged:
             * idle reads still only happen on the INT data level, never on a
             * timer. */
            BOOLEAN intHigh = FALSE;
            ULONG s;
            if (E->IntLatchOn) {
                /* v1.4.0.39: the TLMM edge latch captured every INT pulse that occurred
                 * during the 1 ms sleep, no matter how short. One IO-level sample per
                 * loop stays as a level-held fallback. 2 MMIO reads per ms, no stalls. */
                BOOLEAN edge = Gpio162TakeEdge(E);
                BOOLEAN lvl = (ReadReg32((volatile ULONG *)(E->Gpio162Base + TLMM_GPIO_IO_OFF)) & 1u) != 0u;
                if (edge) intHigh = TRUE;
                if (lvl != E->IntIdleLevel) {
                    /* Level shows data: ack whatever latch the same pulse set, then read. */
                    WriteReg32((volatile ULONG *)(E->Gpio162Base + TLMM_GPIO_INTR_STATUS_OFF), 0u);
                    E->IntLatchLevels++;
                    intHigh = TRUE;
                }
            } else {
                for (s = 0u; s < 16u; s++) {
                    KeStallExecutionProcessor(125u);
                    BOOLEAN lvl = (ReadReg32((volatile ULONG *)(E->Gpio162Base + 0x04u)) & 1u) != 0u;
                    if (lvl != E->IntIdleLevel) { intHigh = TRUE; break; }
                }
            }
            if (intHigh) {
                /* INT shows the data level: a touch frame is pending -> read. */
                readViaInt = TRUE;
                E->IntDataIters++;
                if (TOUCH_VERBOSE_LOG && E->IntDataLog < 64u) {
                    E->IntDataLog++;
                    LogAppendStr(E, "T1 int data #");
                    LogAppendHex(E, E->IntDataLog, 2);
                    LogAppendStr(E, " @iter=");
                    LogAppendHex(E, loopIter, 4);
                    LogAppendStr(E, "\r\n");
                    LogFlushToFile(E);
                }
            } else {
                /* v1.4.0.23: INT idle -> skip the read ENTIRELY (no fallback).
                   v1422 proved the INT line works (5/5 int-data events landed on
                   valid frames + gate-off), so the fallback read is redundant -
                   and every fallback read is an idle EVENT_BUF read that piles
                   onto the ~36-read fw-crash threshold (the v1422 crashes all
                   landed right after a touch window: 30-fill arm burst + fallback
                   reads crossed it). Pure INT-gating: zero idle reads after the
                   30-fill burst, so the fw survives idle indefinitely. */
                continue;
            }
        }

        /* v1.4.0.24: this iteration reached the read (gate off, or INT showed
         * the data level). Count it toward the re-arm threshold; gated-skip
         * iterations (INT idle -> continue) never get here. */
nvt_do_read:
        E->FastIdleRun++;

        /* Read 108-byte touch frame from EVENT_BUF_ADDR (offset 0x00) */
        memset(pt, 0, sizeof(pt));
        pt[0] = 0x00u;
        if (diagIter) {
            LogAppendStr(E, "T1 read begin\r\n");
            LogFlushToFile(E);
        }
        {
            BOOLEAN rdOk = NvtSpiRead(E, pt, POINT_DATA_LEN + 1u);
            if (diagIter) {
                LogAppendStr(E, "T1 read ret="); LogAppendHex(E, rdOk ? 1u : 0u, 1);
                LogAppendStr(E, " pt1="); LogAppendHex(E, pt[1], 2);
                LogAppendStr(E, "\r\n"); LogFlushToFile(E);
            }
            if (!rdOk) {
                badRun++;
                if (badRun >= 20u) {
                    badRun = 0;
                    SeReinit(E, E->SclkDiv);
                    NvtSetPage(E, NVT_EVENT_BUF_ADDR);
                }
                continue;
            }
            /* v1.4.0.31 (upstream issue #2, finding 2): the fw pulses INT with
             * an all-FF EVENT_BUF ("INT empty frame") - the tap is lost
             * because the buffer read happens to see no contact yet. Plain
             * delayed re-reads stayed empty (upstream tried 4 x 5 ms), so try
             * a different lever first: re-select the EVENT_BUF page and read
             * once more after 3 ms (a drifted page pointer would hide the
             * frame that the same pulse carries). Counts rs=<try>/<ok>. */
            if (readViaInt && pt[1] == 0xFFu) {
                E->IntResyncTry++;
                NvtSetPage(E, NVT_EVENT_BUF_ADDR);
                DelayMs(3);
                if (NvtSpiRead(E, pt, POINT_DATA_LEN + 1u) && pt[1] != 0xFFu) {
                    E->IntResyncOk++;
                }
            }
            /* v1.4.0.16: starvation-window classification of every frame that
               reads back: 1 = fd/fe crash placeholder, 2 = real data,
               3 = 0xFF idle fill. */
            {
                UCHAR cls = (pt[1] == 0xFDu || pt[1] == 0xFEu) ? 1u
                          : ((pt[1] == 0xFFu) ? 3u : 2u);
                StarveNote(E, cls, loopIter);
            }
        }

        /* v1.4.0.27: per-window raw frame dump. Up to 8 touch windows (armed on
         * the !anyDown -> anyDown edge below) log their first 40 frames
         * byte-for-byte, so the next boot can answer "did the fw report the
         * fast swipe at all?" without another guess round. */
        if (E->WindowDumpRemain > 0u) {
            E->WindowDumpRemain--;
            LogAppendTime(E);
            LogAppendStr(E, " T1 wndump w="); LogAppendHex(E, E->WindowDumpCount, 2);
            LogAppendStr(E, " it="); LogAppendHex(E, loopIter, 4);
            LogAppendStr(E, ":");
            for (ULONG k = 1u; k <= 24u; k++) { LogAppendStr(E, " "); LogAppendHex(E, pt[k], 2); }
            LogAppendStr(E, "\r\n"); LogFlushToFile(E);
        }

        if (E->PostReflashProbe) {
            E->PostReflashProbe = 0u;
            LogAppendStr(E, "T1 post-reflash first frame pt1="); LogAppendHex(E, pt[1], 2);
            LogAppendStr(E, " csumbyte="); LogAppendHex(E, pt[POINT_CHECKSUM_LEN], 2);
            LogAppendStr(E, " @iter="); LogAppendHex(E, loopIter, 4); LogAppendStr(E, "\r\n"); LogFlushToFile(E);
        }
        if (E->FdFeCooldown > 0u) E->FdFeCooldown--; /* v1.4.0.15 recovery cooldown */

        /* WDT/ESD recovery signatures. v1.4.0.19: aligned to tb710touch
         * 933-939 (0x77/0xFE single frame = WDT signature -> immediate
         * reflash). 0xFE now reflashes on the FIRST frame (see the fd/fe
         * path below); 0x77 keeps the >=3-consecutive rule (a single noisy
         * 0x77 frame is not WDT; 0x77 never appeared in the v1418 session).
         * The ACI error register 0x1FB605 clear (0xA5) write path stays
         * gated TOUCH_T1_NOISE. */
        if (pt[1] == 0x77u) {
            E->IntGated = FALSE; /* v1.4.0.21: WDT signature -> fast mode until the next idle proven */
            E->FastIdleRun = 0;  /* v1.4.0.24: WDT = not idle; restart the re-arm count */
            E->Wdt77Run++;
            if (E->Wdt77Run >= 3u) {
                TLOG("NT36532 WDT 0x77 x%u, reflashing\n", E->Wdt77Run);
                LogAppendStr(E, "T1 wdt77 x"); LogAppendHex(E, E->Wdt77Run, 2); LogAppendStr(E, "\r\n"); LogFlushToFile(E);
                NvtBootAndFlash(E);
                E->Wdt77Run = 0;
            }
            badRun = 0;
            continue;
        }
        /* v1.4.0.19: reference-style DIRECT recovery (tb710touch 933-939:
           a 0xFE frame IS the WDT signature -> immediate NvtBootAndFlash,
           no probe/cooldown/ladder). The v1.4.0.17 staged cure proved dead
           on the v1418 boot: REK cmd23 rb=0 on 24/24 cycles and the crc-cure
           a no-op 24/24 (snap rst=0xA3 crc=0x00 every time) - every cycle
           burned ~150 iters on the ladder before reaching the reflash that
           actually worked. New rules:
           - 0xFE single frame -> snapshot + immediate reflash (reference).
             FE never appears in healthy traffic on this fw (v1418: zero FE
             frames all session; every fd/fe run was a genuine crash), so a
             single FE frame cannot false-trigger.
           - 0xFD accumulates WdtFdFeRun; >10 -> snapshot + immediate reflash
             (the proven v1.4.0.11 x11 cure - v1418 armed it 24/24). The run
             now persists across FF fill frames and resets only on valid
             frames (below), so the [FD x10][fill x1] cadence that defeated
             the old consecutive rule (the v1.4.0.15/16 lock class, and what
             STARVE exists for) also cures.
           - Cooldown no longer gates recovery; it only arms after a FAILED
           reflash so a genuinely dead fw cannot be reflash-looped. */
        if (pt[1] == 0xFDu || pt[1] == 0xFEu) {
            E->Wdt77Run = 0;
            E->FillRun = 0;
            badRun = 0;
            E->IntGated = FALSE; /* v1.4.0.21: crash signature -> fast mode until the next idle proven */
            E->FastIdleRun = 0;  /* v1.4.0.24: crash = not idle; restart the re-arm count */
            E->WdtFdFeRun++;
            if (E->WdtFdFeRun == 1u) {
                LogAppendStr(E, "T1 fdfe run start pt1="); LogAppendHex(E, pt[1], 2);
                LogAppendStr(E, " @iter="); LogAppendHex(E, loopIter, 4); LogAppendStr(E, "\r\n"); LogFlushToFile(E);
            }
            ULONG dtc = (pt[1] == 0xFDu) ? 1u : 2u;
            if (E->DumpCnt[dtc] < 2u) {
                E->DumpCnt[dtc]++;
                LogAppendStr(E, "T1 fill "); LogAppendHex(E, pt[1], 2); LogAppendStr(E, " dump @iter="); LogAppendHex(E, loopIter, 4); LogAppendStr(E, ":");
                for (ULONG k = 1u; k <= POINT_DATA_LEN; k++) { LogAppendStr(E, " "); LogAppendHex(E, pt[k], 2); }
                LogAppendStr(E, "\r\n"); LogFlushToFile(E);
            }
            if ((pt[1] == 0xFEu || E->WdtFdFeRun > 10u) && E->FdFeCooldown == 0u) {
                E->WdtFdFeRun = 0;
                NvtCrashSnapshot(E, loopIter);
                E->FdFeReflashes++;
                LogAppendStr(E, "T1 fdfe direct reflash #"); LogAppendHex(E, E->FdFeReflashes, 2);
                LogAppendStr(E, " @iter="); LogAppendHex(E, loopIter, 4); LogAppendStr(E, "\r\n"); LogFlushToFile(E);
                TLOG("NT36532 fd/fe crash: direct reflash\n");
                if (NvtBootAndFlash(E)) {
                    LogAppendStr(E, "T1 fdfe reflash ok\r\n");
                    E->PostReflashProbe = 1u;
                } else {
                    LogAppendStr(E, "T1 fdfe reflash FAIL, cooldown 100\r\n");
                    E->FdFeCooldown = 100u;
                }
                LogFlushToFile(E);
            }
            continue;
        }
        E->Wdt77Run = 0;
        /* v1.4.0.19: WdtFdFeRun is NOT reset here anymore - it persists
           across fill/bad frames and resets only on valid frames (below),
           so the [FD x10][fill x1] cadence accumulates past the x11 rule. */

        {
            BOOLEAN csumOk = VerifyPointChecksum(pt);
            if (diagIter) {
                LogAppendStr(E, "T1 csum ret="); LogAppendHex(E, csumOk ? 1u : 0u, 1);
                LogAppendStr(E, " pt1="); LogAppendHex(E, pt[1], 2);
                LogAppendStr(E, " csum="); LogAppendHex(E, pt[POINT_CHECKSUM_LEN], 2);
                LogAppendStr(E, "\r\n"); LogFlushToFile(E);
            }
            if (!csumOk) {
                /* v1.4.0.15: 0xFF idle-fill only - FD/FE short-circuit on the
                   crash-recovery path above and never reach the gate; any
                   other bad-checksum first byte still feeds badRun ->
                   fwinfo -> reflash below.
                   v1.4.0.20: the v1.4.0.14 arming tick is REMOVED - the v1419
                   boot proved it is fw poison, not a harmless liveness probe:
                   all 23 crash cycles began with exactly 8 fwinfo+setpage
                   ticks at FillRun 30/60/.../240 and the fd spew started 3
                   fills after tick #8 (win fd=11 fill=245 real=0 in every
                   idle window). Dense-touch windows ran zero ticks and never
                   crashed, and touch worked perfectly there - the tick was
                   never needed for reporting (liveness theory already
                   disproved by v1.4.0.14). Idle = pure EVENT_BUF reads now. */
                if (pt[1] == 0xFFu) {
                    badRun = 0;
                    E->FillRun++;
                    /* v1.4.0.21: 30 consecutive idle fills (~120 ms untouched
                       at the 4 ms poll) = panel idle proven -> sample the INT
                       idle level by majority vote and arm the gate. Sampling
                       here (not at boot) avoids the pre-fw-download and
                       reset-pulse ambiguity: the IC is booted, the fw is
                       alive, and 30 fills prove no contact.
                       v1.4.0.24: this FillRun arm is now the INITIAL-arm
                       fallback; the robust post-touch re-arm lives above the
                       gate block (FastIdleRun>=30) and normally fires first. */
                    if (E->Gpio162Base != NULL && !E->IntGated && !E->ArmPending && E->FillRun >= 30u) {
                        NvtArmIntGate(E, "fill", loopIter);
                    }
                    /* v1.4.0.14 frame forensics: dump the first two FF frames
                       byte-for-byte; the FD/FE dumps moved to the crash path
                       above. iter stamp added in v1.4.0.15. */
                    if (E->DumpCnt[0] < 2u) {
                        E->DumpCnt[0]++;
                        LogAppendStr(E, "T1 fill FF dump @iter="); LogAppendHex(E, loopIter, 4); LogAppendStr(E, ":");
                        for (ULONG k = 1u; k <= POINT_DATA_LEN; k++) { LogAppendStr(E, " "); LogAppendHex(E, pt[k], 2); }
                        LogAppendStr(E, "\r\n"); LogFlushToFile(E);
                    }
                    continue;
                }
                E->CsumErrors++;
                badRun++;
                if (badRun >= 30u) {
                    badRun = 0;
                    E->IntGated = FALSE; /* v1.4.0.21: fwinfo-fail reflash -> fast mode */
                    E->FastIdleRun = 0;  /* v1.4.0.24: fw dead = not idle; restart the re-arm count */
                    if (!NvtGetFwInfo(E)) {
                        TLOG("NT36532 FW dead (csum fail), reflashing\n");
                        SeReinit(E, E->SclkDiv);
                        NvtBootAndFlash(E);
                    } else {
                        NvtSetPage(E, NVT_EVENT_BUF_ADDR);
                    }
                }
                continue;
            }
        }
        badRun = 0;
        E->FillRun = 0; /* v1.4.0.14: a valid frame restarts the idle cadence */
        E->WdtFdFeRun = 0; /* v1.4.0.19: only a valid frame clears the fd/fe crash run */
        /* v1.4.0.24: the gate disarm moved BELOW the contact parse and is now
         * conditioned on anyDown (a REAL contact). Disarming on every valid
         * frame - including the id=0 idle heartbeat markers - was the v1423
         * re-arm bug: heartbeats kept knocking the gate off faster than it
         * could re-arm. */
        /* v1.4.0.14 frame forensics: dump the first four valid frames in
           full, so coordinate layout questions never need another boot. */
        if (E->DumpCnt[3] < 4u) {
            E->DumpCnt[3]++;
            LogAppendStr(E, "T1 VALID "); LogAppendHex(E, pt[1], 2);
            LogAppendStr(E, " csum="); LogAppendHex(E, pt[POINT_CHECKSUM_LEN], 2);
            LogAppendStr(E, " dump @iter="); LogAppendHex(E, loopIter, 4); LogAppendStr(E, ":");
            for (ULONG k = 1u; k <= POINT_DATA_LEN; k++) { LogAppendStr(E, " "); LogAppendHex(E, pt[k], 2); }
            LogAppendStr(E, "\r\n"); LogFlushToFile(E);
        }

        /* Parse up to 10 contacts (NVT_SUPER_RESOLUTION_N = 10 -> X:0..30000, Y:0..21200).
         * enrich (P3 arbitration; Lenovo patch-9 doc: 'skip id=30 status
         * frames but keep held fingers; 0xFF/id=31 = normal release'): a FULL
         * DATA_PROTOCOL (id=30) status frame - first block id 30 - is skipped
         * at FRAME level. v1.3.0.0 skipped per-block only, so a whole status
         * frame (charge noise emits these) parsed as 'all slots lifted' and
         * mass-released held fingers - the exact断触 class patch 9 exists to
         * fix. id=31 (raw 0xFF = id31/evt7) = the normal release channel per
         * patch 9, reclassified here from anomaly to normal (held slots
         * release via absence, as before). */
        BOOLEAN frameSkip = ((pt[1] >> 3) == 30u);
        if (frameSkip) E->FrameSkipCount++;
        BOOLEAN nowDown[TOUCH_MAX_FINGERS];
        USHORT  nowX[TOUCH_MAX_FINGERS];
        USHORT  nowY[TOUCH_MAX_FINGERS];

        BOOLEAN anyDown = FALSE;
        memset(nowDown, 0, sizeof(nowDown));
        for (ULONG i = 0; i < TOUCH_MAX_FINGERS; i++) {
            ULONG pos = 1u + 6u * i;
            UCHAR b0  = pt[pos];
            UCHAR id  = (UCHAR)(b0 >> 3);
            UCHAR evt = (UCHAR)(b0 & 0x07u);
            if (id == 0u) continue;               /* no-contact marker: normal idle traffic */
            if (id == 31u) continue;              /* patch 9: 0xFF/id31 = normal release channel (not an anomaly) */
            if (id > TOUCH_MAX_FINGERS) {         /* id>10 incl. DATA_PROTOCOL (id=30) blocks inside a
                                                     * mixed frame: skip but keep held fingers
                                                     * (Lenovo patch 9: never treat as release) */
                E->FrameSkipCount++;
                continue;
            }
            if (evt == 1u || evt == 2u) {
                ULONG fx = ((ULONG)pt[pos + 1u] << 8) | (ULONG)pt[pos + 2u];
                ULONG fy = ((ULONG)pt[pos + 3u] << 8) | (ULONG)pt[pos + 4u];
                /* v1.4.0.11: validate in firmware portrait space, not the
                   landscape HID space (the old check silently dropped every
                   contact with fy > 21200 - the bottom 26% of the panel). */
                if (fx > TOUCH_FW_MAX_X || fy > TOUCH_FW_MAX_Y) { E->OorDrop++; continue; } /* v1.4.0.28: count silently-dropped out-of-range blocks */
                /* High-water firmware coordinates: one rate-limited line per
                   new max, so a corner-tap session reveals the true space. */
                if (fx > E->FwMaxX) {
                    E->FwMaxX = (USHORT)fx;
                    if (E->FwMaxLogCount < 48u) {
                        E->FwMaxLogCount++;
                        LogAppendTime(E);
                        LogAppendStr(E, " FWmax x="); LogAppendHex(E, fx, 4);
                        LogAppendStr(E, " y="); LogAppendHex(E, fy, 4);
                        LogAppendStr(E, "\r\n"); LogFlushToFile(E);
                    }
                }
                if (fy > E->FwMaxY) {
                    E->FwMaxY = (USHORT)fy;
                    if (E->FwMaxLogCount < 48u) {
                        E->FwMaxLogCount++;
                        LogAppendTime(E);
                        LogAppendStr(E, " FWmax y="); LogAppendHex(E, fy, 4);
                        LogAppendStr(E, " x="); LogAppendHex(E, fx, 4);
                        LogAppendStr(E, "\r\n"); LogFlushToFile(E);
                    }
                }
                /* v1.4.0.11: portrait fw -> landscape HID transform. MapMode
                   bits: 1 swap X/Y, 2 invert HID X, 4 invert HID Y. cw
                   landscape = 3 (hx = 30000-fy, hy = fx); ccw = 5
                   (hx = fy, hy = 21200-fx). Default 5, harness-overridable. */
                USHORT hx = (USHORT)((E->MapMode & 1u) ? fy : fx);
                USHORT hy = (USHORT)((E->MapMode & 1u) ? fx : fy);
                if (E->MapMode & 2u) hx = (USHORT)(TOUCH_MAX_WIDTH - hx);
                if (E->MapMode & 4u) hy = (USHORT)(TOUCH_MAX_HEIGHT - hy);
                UCHAR slot = (UCHAR)(id - 1u);
                nowDown[slot] = TRUE;
                anyDown = TRUE;
                nowX[slot] = hx;
                nowY[slot] = hy;
            }
            else {
                E->EvtSkip++; /* v1.4.0.28: id 1-10 block with evt outside 1/2 */
            }
        }

        /* v1.4.0.24: disarm the gate ONLY on a real contact (anyDown). Idle
         * heartbeat frames (id=0 markers, valid-csum FF) have anyDown==FALSE
         * and must NOT disarm the gate. A real touch disarms -> fast polling
         * for responsiveness; the gate re-arms via FastIdleRun once the
         * contact ends. */
        if (anyDown && E->NoDataGraceReads != 0u && E->NoDataGrace > 0u) E->NoDataGraceHits++;
        if (E->IntGated && anyDown) {
            E->IntGated = FALSE;
            if (E->IntGateLog < 192u) {
                E->IntGateLog++;
                LogAppendStr(E, "T1 int gate off @iter=");
                LogAppendHex(E, loopIter, 4);
                LogAppendStr(E, "\r\n");
                LogFlushToFile(E);
            }
        }

        /* v1.4.0.27: arm a raw-frame dump on EVERY new contact window, gated or
         * not (the gate-off block above only fires while gated). 12 windows x 40
         * frames keeps the log lean while covering a whole test session. */
        /* v1.4.0.35: per-frame wndump logging disabled - it wrote 40 hex lines
         * with a flush per frame to the ESP, the heaviest per-iteration cost in
         * the loop. Re-enable by raising the cap back to 24u. */
        if (anyDown && !E->LastAnyDown && E->WindowDumpCount < 0u) {
            E->WindowDumpCount++;
            E->WindowDumpRemain = 40u;
            LogAppendStr(E, "T1 wndump arm #"); LogAppendHex(E, E->WindowDumpCount, 2);
            LogAppendStr(E, " @iter="); LogAppendHex(E, loopIter, 4);
            LogAppendStr(E, "\r\n"); LogFlushToFile(E);
        }

        /* v1.4.0.28: INT-high-but-no-contact trace. Dense sampling caught an
         * INT pulse but the frame carries no valid contact (idle heartbeat /
         * settling scan). Log the first 24 such frames byte-for-byte; six
         * consecutive flips on the backoff so idle-read accumulation cannot
         * crash the fw. The streak resets on any real contact. */
        if (readViaInt && !anyDown) {
            E->IntNoData++;
            E->IntNoDataStreak++;
            E->NoDataGrace = 12u; /* v1.4.0.33: short free-poll grace window */
            if (E->IntNoDataStreak >= 6u && !E->IntBackoff) {
                E->IntBackoff = TRUE;
                E->IntQuietRun = 0u;
                E->IntBackoffs++;
                LogAppendTime(E);
                LogAppendStr(E, " T1 int backoff on (streak) @iter="); LogAppendHex(E, loopIter, 4);
                LogAppendStr(E, "\r\n"); LogFlushToFile(E);
            }
            if (E->IntNoDataLog < 64u) {
                E->IntNoDataLog++;
                LogAppendTime(E);
                LogAppendStr(E, " T1 int nodata #"); LogAppendHex(E, E->IntNoDataLog, 2);
                LogAppendStr(E, " it="); LogAppendHex(E, loopIter, 4);
                LogAppendStr(E, ":");
                for (ULONG k = 1u; k <= 24u; k++) { LogAppendStr(E, " "); LogAppendHex(E, pt[k], 2); }
                LogAppendStr(E, "\r\n"); LogFlushToFile(E);
            }
        } else if (anyDown) {
            E->IntNoDataStreak = 0u;
        }

        /* Build Hybrid-Mode list: currently down + just released.
           frameSkip (full id=30 status frame): NO release-diff - the frame
           carries no contact state, so the held-finger diff must not run
           (the mass-release fix; see the parse-loop note above).
           v1.4.0.19 persistence filter: the v1418 boot pushed ~8558 HID
           reports (~40/s) while idle - HUAXING fw noise contact blocks
           (id 1-10, evt 1/2, valid coords) riding idle "real" frames,
           re-pushed by the held-finger throttle until the fw crashed and
           the system died. A contact now needs >=2 consecutive frames
            (same slot) before its first push and >=2 consecutive absent
            frames before its release (~8 ms extra at the 4 ms poll,
            imperceptible). Single-frame
           noise is dropped (PhantomDrop counter); systematic noise that
           survives the filter is exposed by the rate-limited "susp first"
           / "hold-refresh" suspect logs (id/xy/byte5) for the next filter
           pass. */
        struct { UCHAR tip; UCHAR id; USHORT x; USHORT y; } ev[TOUCH_MAX_FINGERS];
        ULONG evCnt = 0;
        if (!frameSkip)
        for (ULONG s = 0; s < TOUCH_MAX_FINGERS; s++) {
            /* v1.4.0.26: post-stuck-release cooldown - ignore this slot briefly
             * so a still-stuck fw cannot flicker a phantom contact back on. */
            if (E->StuckCooldown[s] > 0u) {
                E->StuckCooldown[s]--;
                if (nowDown[s]) E->SameCoordRun[s] = 0u;
                continue;
            }
            if (nowDown[s]) {
                E->AbsentRun[s] = 0u;
                BOOLEAN fresh = FALSE;
                if (!E->Confirmed[s]) {
                    /* v1.4.0.25: confirm by SLOT persistence only (>=2 consecutive
                     * frames), NOT coordinate stability. The old TOUCH_PERSIST_JUMP
                     * reset was the v1424 touch-miss root cause: a fast swipe moves
                     * >1500 HID units per 4 ms frame, so the candidate reset every
                     * frame and never confirmed (swipes 5-6x, only 1 landed; 11
                     * "susp first" seen-but-dropped). The Lenovo tb710touch reference
                     * has NO persistence filter at all (direct detection). The INT
                     * gate already blocks the idle-frame noise that the filter was
                     * built for (v1418 phantom storm), so the coord-jump guard is now
                     * pure liability. Single-frame noise is still dropped below
                     * (slot does not persist -> CandRun reset -> PhantomDrop). */
                    if (E->CandRun[s] == 0u) {
                        E->CandX[s] = nowX[s];
                        E->CandY[s] = nowY[s];
                        E->CandRun[s] = 1u;
                     if (TOUCH_VERBOSE_LOG && E->SuspLogCount < 160u) {
                            E->SuspLogCount++;
                            LogAppendTime(E);
                            LogAppendStr(E, " T1 susp first id="); LogAppendHex(E, (UCHAR)(s + 1u), 1);
                            LogAppendStr(E, " x="); LogAppendHex(E, nowX[s], 4);
                            LogAppendStr(E, " y="); LogAppendHex(E, nowY[s], 4);
                            LogAppendStr(E, " b5="); LogAppendHex(E, pt[1u + 6u * s + 5u], 2);
                            LogAppendStr(E, "\r\n"); LogFlushToFile(E);
                        }
                        /* v1.4.0.30 (upstream issue #2, finding 1): a read the
                         * INT gate triggered already proves a real touch frame,
                         * so the first frame confirms immediately - a valid
                         * single-frame tap is no longer eaten by the 2-frame
                         * filter and every touch starts one frame earlier.
                         * Free-poll reads keep the noise filter. */
                        if (!readViaInt) continue;
                    }
                    E->CandRun[s]++;
                    if (E->CandRun[s] < 2u) continue;
                    E->Confirmed[s] = TRUE;
                    fresh = TRUE;
                }
                /* v1.4.0.26: frozen-coord stuck detection. A confirmed slot whose
                 * HID coords stay bit-identical for a full 2 s is a latched fw
                 * frame, not a real finger (capacitive panels always carry
                 * micro-noise). v1425 tail proved it: after the last touch the
                 * fw stopped emitting idle fills (win fill=000 forever), the
                 * contact never released (hr=613), and the INT gate never
                 * re-armed (int stuck) - a phantom finger pushed to Windows at
                 * ~45/s for 20+ s. Force-release, re-sync the event-buffer page,
                 * and cool the slot down so the flicker cannot loop. */
                if (nowX[s] == E->PushX[s] && nowY[s] == E->PushY[s]) {
                    E->SameCoordRun[s]++;
                } else {
                    E->SameCoordRun[s] = 0u;
                }
                if (E->SameCoordRun[s] >= TOUCH_STUCK_FRAMES) {
                    ev[evCnt].tip = 0u;
                    ev[evCnt].id  = (UCHAR)s;
                    ev[evCnt].x   = prevX[s];
                    ev[evCnt].y   = prevY[s];
                    evCnt++;
                    E->Confirmed[s] = FALSE;
                    E->CandRun[s] = 0u;
                    E->AbsentRun[s] = 0u;
                    E->SameCoordRun[s] = 0u;
                    E->StuckReleases++;
                    E->StuckCooldown[s] = TOUCH_STUCK_COOLDOWN;
                    LogAppendTime(E);
                    LogAppendStr(E, " T1 stuck-release id="); LogAppendHex(E, (UCHAR)(s + 1u), 1);
                    LogAppendStr(E, " x="); LogAppendHex(E, prevX[s], 4);
                    LogAppendStr(E, " y="); LogAppendHex(E, prevY[s], 4);
                    LogAppendStr(E, " total="); LogAppendHex(E, E->StuckReleases, 2);
                    LogAppendStr(E, "\r\n"); LogFlushToFile(E);
                    NvtSetPage(E, NVT_EVENT_BUF_ADDR); /* light fw re-sync of the latched buffer */
                    continue;
                }
                /* v1.4.0.12: held fingers re-report only on movement or every
                   5th frame (~20 ms at the 4 ms poll). The old every-frame
                   push ran ~250 reports/s per finger and saturated the HID
                   read pipeline (2026-12-29 log tail: 6 ms READ_REPORT
                   churn). Releases below always push. v1.4.0.29: threshold
                   5 -> 20 frames to keep the same ~20 ms cadence at the 1 ms
                   poll. */
                BOOLEAN moved = (nowX[s] != E->PushX[s]) || (nowY[s] != E->PushY[s]);
                BOOLEAN refresh = (loopIter - E->PushFrame[s]) >= 20u;
                if (!fresh && !moved && !refresh) continue;
                if (!fresh && !moved) {
                    /* No-move refresh push: phantom-suspect stats, so the
                       next boot can tell held fingers from systematic noise. */
                    E->HoldRefresh++;
                     if (E->HoldRefreshLog < 64u) {
                        E->HoldRefreshLog++;
                        LogAppendTime(E);
                        LogAppendStr(E, " T1 hold-refresh #"); LogAppendHex(E, E->HoldRefresh, 4);
                        LogAppendStr(E, " id="); LogAppendHex(E, (UCHAR)(s + 1u), 1);
                        LogAppendStr(E, " x="); LogAppendHex(E, nowX[s], 4);
                        LogAppendStr(E, " y="); LogAppendHex(E, nowY[s], 4);
                        LogAppendStr(E, " b5="); LogAppendHex(E, pt[1u + 6u * s + 5u], 2);
                        LogAppendStr(E, "\r\n"); LogFlushToFile(E);
                    }
                }
                E->PushX[s] = nowX[s];
                E->PushY[s] = nowY[s];
                E->PushFrame[s] = loopIter;
                ev[evCnt].tip = 1u;
                ev[evCnt].id  = (UCHAR)s;
                ev[evCnt].x   = nowX[s];
                ev[evCnt].y   = nowY[s];
                evCnt++;
            } else if (E->Confirmed[s]) {
                E->AbsentRun[s]++;
                if (E->AbsentRun[s] >= 2u) {
                    ev[evCnt].tip = 0u;
                    ev[evCnt].id  = (UCHAR)s;
                    ev[evCnt].x   = prevX[s];
                    ev[evCnt].y   = prevY[s];
                    evCnt++;
                    E->Confirmed[s] = FALSE;
                    E->CandRun[s] = 0u;
                    E->AbsentRun[s] = 0u;
                    E->SameCoordRun[s] = 0u;
                }
            } else if (E->CandRun[s] != 0u) {
                E->CandRun[s] = 0u; /* single-frame noise: dropped, never pushed */
                E->PhantomDrop++;
                E->SameCoordRun[s] = 0u;
            }
        }

        /* v1.4.0.12: multi-contact proof - rate-limited dump of frames that
           carry 2+ events, so multi-touch behavior is verifiable from the
           ESP log without flooding it. */
        if (evCnt >= 2u && E->MultiLogCount < 32u) {
            E->MultiLogCount++;
            LogAppendTime(E);
            LogAppendStr(E, " multi evCnt="); LogAppendHex(E, evCnt, 1);
            for (ULONG k = 0; k < evCnt && k < TOUCH_MAX_FINGERS; k++) {
                LogAppendStr(E, " [");
                LogAppendHex(E, ev[k].tip, 1);
                LogAppendHex(E, ev[k].id, 1);
                LogAppendHex(E, ev[k].x, 4);
                LogAppendHex(E, ev[k].y, 4);
                LogAppendStr(E, "]");
            }
            LogAppendStr(E, "\r\n"); LogFlushToFile(E);
        }

        if (evCnt > 0u) {
            idleTicks = 0;
            LARGE_INTEGER now = KeQueryPerformanceCounter(NULL);
            USHORT scanTime = (USHORT)(((ULONGLONG)now.QuadPart * 10000ULL) / (ULONGLONG)freq.QuadPart);
            for (ULONG k = 0; k < evCnt; k++) {
                UCHAR rpt[HID_MAX_REPORT_LEN];
                rpt[0] = HID_REPORT_ID_TOUCH;
                rpt[1] = ev[k].tip;
                rpt[2] = ev[k].id;
                rpt[3] = (UCHAR)(ev[k].x & 0xFFu);
                rpt[4] = (UCHAR)((ev[k].x >> 8) & 0xFFu);
                rpt[5] = (UCHAR)(ev[k].y & 0xFFu);
                rpt[6] = (UCHAR)((ev[k].y >> 8) & 0xFFu);
                rpt[7] = (UCHAR)(scanTime & 0xFFu);
                rpt[8] = (UCHAR)((scanTime >> 8) & 0xFFu);
                rpt[9] = (k == 0u) ? (UCHAR)evCnt : 0u;
                if (TOUCH_VERBOSE_LOG && k == 0u && loggedEvents < 192u) {
                    LogAppendStr(E, "T1 push begin\r\n");
                    LogFlushToFile(E);
                }
                TouchPushHidReport(E, rpt, HID_TOUCH_REPORT_LEN);
                if (TOUCH_VERBOSE_LOG && k == 0u && loggedEvents < 192u) {
                    LogAppendStr(E, "T1 push done\r\n");
                    LogFlushToFile(E);
                }
            }
            if (loggedEvents < 192u) {
                loggedEvents++;
                LogAppendStr(E, "EV tip="); LogAppendHex(E, ev[0].tip, 1);
                LogAppendStr(E, " x=0x"); LogAppendHex(E, ev[0].x, 4);
                LogAppendStr(E, " y=0x"); LogAppendHex(E, ev[0].y, 4);
                LogAppendStr(E, "\r\n");
                LogFlushToFile(E);
            }
            memcpy(prevDown, nowDown, sizeof(prevDown));
            memcpy(prevX, nowX, sizeof(prevX));
            memcpy(prevY, nowY, sizeof(prevY));
        } else {
            /* Periodic health check while idle (matches Linux nvt_fw_health_work):
             * ~5s at the 4ms bring-up poll, ~60s once idle-slowed to 50ms */
            idleTicks++;
            if (idleTicks >= 1250u) {
                idleTicks = 0;
                if (!NvtGetFwInfo(E)) {
                    TLOG("NT36532 idle health check failed, reflashing\n");
                    SeReinit(E, E->SclkDiv);
                    NvtBootAndFlash(E);
                } else {
                    NvtSetPage(E, NVT_EVENT_BUF_ADDR);
                }
            }
        }

#if TOUCH_T1_PEN
        /* Passive pen block (hypothesis shape until T1 capture; dual-source:
           reference ntinternal.c #if-0 pen block + erhai NT36536 live pen -
           both place a 14-byte block at frame byte 65 = pt[66] here, format
           id 0x01 = pen coordinates / 0xFF = no pen. Coordinates are PANEL
           units (x10 -> super-res logical at push time, matching the finger
           frame's x10 space); NOT Y-flipped (flip = macOS orientation only).
           The pen block is NOT covered by the touch checksum (it lives in
           the frame tail). Pen-scan ENABLE commands (0xBF 0x7F sub-command
           per erhai/reference) are NOT sent here - the HUAXING fw factory
           config already streams pen frames (Linux touchpanel_pen/event8
           evidence); enabling = post-capture item. */
        {
            UCHAR pf = pt[NVT_PEN_BLK_OFF];
            if (pf == NVT_PEN_FMT_COORD) {
                USHORT px = (USHORT)(pt[NVT_PEN_BLK_OFF + 1u] | (pt[NVT_PEN_BLK_OFF + 2u] << 8));
                USHORT py = (USHORT)(pt[NVT_PEN_BLK_OFF + 3u] | (pt[NVT_PEN_BLK_OFF + 4u] << 8));
                USHORT pp = (USHORT)(pt[NVT_PEN_BLK_OFF + 5u] | (pt[NVT_PEN_BLK_OFF + 6u] << 8));
                CHAR   ptxl = (CHAR)pt[NVT_PEN_BLK_OFF + 7u];
                CHAR   ptyl = (CHAR)pt[NVT_PEN_BLK_OFF + 8u];
                UCHAR  pbtn = (UCHAR)(pt[NVT_PEN_BLK_OFF + 9u] & 0x01u);
                E->PenFrames++;
                if (px <= 3000u && py <= 2120u) { /* panel units; x10 = super-res logical space */
                    UCHAR prpt[HID_MAX_REPORT_LEN];
                    ULONG j;
                    if (pp > 16384u) pp = 16384u; /* descriptor logical max */
                    for (j = 0; j < sizeof(prpt); j++) prpt[j] = 0u;
                    prpt[0] = HID_REPORT_ID_STYLUS;
                    prpt[1] = (UCHAR)(0x01u /* Tip: pressure-derived (reference ReportPen shape) */
                                      | 0x10u /* InRange */
                                      | (pbtn ? 0x02u : 0x00u)); /* Barrel (btn1; eraser/invert = capture items) */
                    prpt[2] = (UCHAR)((px * 10u) & 0xFFu);
                    prpt[3] = (UCHAR)(((px * 10u) >> 8) & 0xFFu);
                    prpt[4] = (UCHAR)((py * 10u) & 0xFFu);
                    prpt[5] = (UCHAR)(((py * 10u) >> 8) & 0xFFu);
                    prpt[6] = (UCHAR)(pp & 0xFFu);
                    prpt[7] = (UCHAR)((pp >> 8) & 0xFFu);
                    prpt[8] = (UCHAR)ptxl;
                    prpt[9] = (UCHAR)ptyl;
                    TouchPushHidReport(E, prpt, HID_PEN_REPORT_LEN);
                    E->PenSamples++;
                    E->PenDown = TRUE;
                    if (E->PenSamples <= 3u) { /* T1 capture aid: first 3 pen samples */
                        LogAppendStr(E, "T1 pen sample x="); LogAppendHex(E, px, 4);
                        LogAppendStr(E, " y="); LogAppendHex(E, py, 4);
                        LogAppendStr(E, " p="); LogAppendHex(E, pp, 4);
                        LogAppendStr(E, "\r\n"); LogFlushToFile(E);
                    }
                }
            } else if (pf == NVT_PEN_FMT_NONE) {
                if (E->PenDown) { /* all-zero flags body = pen out of range */
                    UCHAR prpt[HID_MAX_REPORT_LEN];
                    ULONG j;
                    for (j = 0; j < sizeof(prpt); j++) prpt[j] = 0u;
                    prpt[0] = HID_REPORT_ID_STYLUS;
                    TouchPushHidReport(E, prpt, HID_PEN_REPORT_LEN);
                    E->PenDown = FALSE;
                }
            }
        }
#endif
#if TOUCH_T1_DOZE
        /* Light doze (sheng hardware-verified behavior: resend the doze host
           command 3s after the last finger, and re-check after every wake
           whatever frame type was announced). Command id dialect for the
           HUAXING fw = T1 capture item: the 0xBF {0x01,0x02} vendor form is
           the sheng/reference shape; the direct 0x11 form is the
           Linux-authoritative DEEP sleep (a different, stronger state - see
           TOUCH_T1_SLEEP). Wake-on-touch trade-off of deep sleep is why
           light doze is the default candidate. */
        {
            ULONGLONG nowK = (ULONGLONG)KeQueryPerformanceCounter(NULL).QuadPart;
            if (anyDown) {
                if (E->DozeSent) { (VOID)NvtCustomCmd(E, NVT_CMD_DOZE, 0x02u); } /* wake check */
                E->LastDownKpc = nowK;
                E->DozeSent = FALSE;
            } else if (!E->DozeSent &&
                       (nowK - E->LastDownKpc) >= (ULONGLONG)freq.QuadPart * NVT_LIGHT_DOZE_RESEND_MS / 1000u) {
                if (NvtCustomCmd(E, NVT_CMD_DOZE, 0x02u)) {
                    E->DozeSent = TRUE;
                    E->DozeResends++;
                    LogAppendStr(E, "T1 doze resend\r\n"); LogFlushToFile(E);
                }
            }
        }
#endif
        /* Adaptive-poll idle accounting + health line. v1.4.0.20: the counter
         * moved to every read-back frame at a 2500-frame gate (~23s at the
         * bring-up poll) - 15000 valid-decode frames was unreachable in
         * crash-heavy sessions (fill/FD frames skip this block), so pd/hr
         * never landed in the log. */
        if (anyDown) { E->IdleFrames = 0; E->FastIdleRun = 0; } else E->IdleFrames++;
        E->LastAnyDown = anyDown; /* v1.4.0.27 window-transition tracker */
        if (E->HealthTicks >= 12000u) { /* v1.4.0.35: quieter health cadence */
            E->HealthTicks = 0;
            LogAppendStr(E, "T1 health: skip="); LogAppendHex(E, E->FrameSkipCount, 4);
            LogAppendStr(E, " rpt="); LogAppendHex(E, E->ReportsSent, 4);
            LogAppendStr(E, " csum="); LogAppendHex(E, E->CsumErrors, 4);
            LogAppendStr(E, " spi="); LogAppendHex(E, E->SpiErrors, 4);
            LogAppendStr(E, " fw="); LogAppendHex(E, E->FlashOkCount, 2);
            LogAppendStr(E, "/"); LogAppendHex(E, E->FlashFailCount, 2);
            LogAppendStr(E, " idle="); LogAppendHex(E, E->IdleFrames, 4);
            LogAppendStr(E, " ac="); LogAppendHex(E, E->OnAc ? 1u : 0u, 1);
            LogAppendStr(E, " pd="); LogAppendHex(E, E->PhantomDrop, 4);
            LogAppendStr(E, " hr="); LogAppendHex(E, E->HoldRefresh, 4);
            LogAppendStr(E, " int="); LogAppendHex(E, E->IntDataIters, 4);
            LogAppendStr(E, " le="); LogAppendHex(E, E->IntLatchEdges, 4);
            LogAppendStr(E, " lv="); LogAppendHex(E, E->IntLatchLevels, 3);
            LogAppendStr(E, " fb="); LogAppendHex(E, E->FallbackReads, 4);
            LogAppendStr(E, " stuck="); LogAppendHex(E, E->StuckReleases, 4);
            LogAppendStr(E, " qovr="); LogAppendHex(E, E->QueueOverflow, 4);
            LogAppendStr(E, " qpeak="); LogAppendHex(E, E->QueuePeak, 4);
            LogAppendStr(E, " nod="); LogAppendHex(E, E->IntNoData, 4);
            LogAppendStr(E, " bk="); LogAppendHex(E, E->IntBackoffs, 2);
            LogAppendStr(E, " rs="); LogAppendHex(E, E->IntResyncTry, 3);
            LogAppendStr(E, "/"); LogAppendHex(E, E->IntResyncOk, 3);
            LogAppendStr(E, " ng="); LogAppendHex(E, E->NoDataGraceReads, 4);
            LogAppendStr(E, "/"); LogAppendHex(E, E->NoDataGraceHits, 3);
            LogAppendStr(E, " oor="); LogAppendHex(E, E->OorDrop, 4);
            LogAppendStr(E, " evt="); LogAppendHex(E, E->EvtSkip, 4);
#if TOUCH_T1_PEN
            LogAppendStr(E, " pen="); LogAppendHex(E, E->PenFrames, 4);
            LogAppendStr(E, "/"); LogAppendHex(E, E->PenSamples, 4);
#endif
#if TOUCH_T1_DOZE
            LogAppendStr(E, " doze="); LogAppendHex(E, E->DozeResends, 4);
#endif
            LogAppendStr(E, "\r\n"); LogFlushToFile(E);
        }
        if (diagIter) {
            LogAppendStr(E, "T1 iter="); LogAppendHex(E, loopIter, 4);
            LogAppendStr(E, " end down="); LogAppendHex(E, anyDown ? 1u : 0u, 1);
            LogAppendStr(E, " ev="); LogAppendHex(E, evCnt, 2);
            LogAppendStr(E, " hid="); LogAppendHex(E, (ULONG)E->HidEntered, 4);
            LogAppendStr(E, " last="); LogAppendHex(E, (ULONG)E->HidLastCode, 8);
            LogAppendStr(E, " pend="); LogAppendHex(E, E->PendingIrpCount, 2);
            LogAppendStr(E, " max="); LogAppendHex(E, (ULONG)E->HidPendingMax, 2);
            LogAppendStr(E, "\r\n");
            LogFlushToFile(E);
        }
    }

    LogAppendStr(E, "T1 loop exit\r\n");
    LogFlushToFile(E);
    E->Running = 0;
    LogAppendStr(E, "T1 exit running=0\r\n");
    LogFlushToFile(E);
    KeSetEvent(&E->ThreadDone, IO_NO_INCREMENT, FALSE);
    LogAppendStr(E, "T1 exit threaddone signaled\r\n");
    LogFlushToFile(E);
    LogAppendStr(E, "T1 exit terminate begin\r\n");
    LogFlushToFile(E);
    PsTerminateSystemThread(STATUS_SUCCESS);
}

/* ---- debug status in the service key (survives even if the log file cannot be written) ---- */
static ULONG WStrLen(const WCHAR *s) { ULONG n = 0; while (s[n]) n++; return n; }

static VOID TouchRegKeyOpen(HANDLE *hk) {
    UNICODE_STRING kpath;
    OBJECT_ATTRIBUTES oa;
    *hk = NULL;
    RtlInitUnicodeString(&kpath, L"\\Registry\\Machine\\System\\CurrentControlSet\\Services\\caihongtouch");
    InitObjAttr(&oa, &kpath, OBJ_CASE_INSENSITIVE | OBJ_KERNEL_HANDLE);
    (VOID)ZwOpenKey(hk, 0x20006u /* KEY_WRITE */, &oa);
}

static VOID TouchRegStr(const WCHAR *name, const WCHAR *val) {
    UNICODE_STRING vn;
    HANDLE hk = NULL;
    TouchRegKeyOpen(&hk);
    if (hk == NULL) return;
    RtlInitUnicodeString(&vn, name);
    (VOID)ZwSetValueKey(hk, &vn, 0u, 1u /* REG_SZ */, (PVOID)val, (WStrLen(val) + 1u) * (ULONG)sizeof(WCHAR));
    ZwClose(hk);
}

static VOID TouchRegDw(const WCHAR *name, ULONG val) {
    UNICODE_STRING vn;
    HANDLE hk = NULL;
    TouchRegKeyOpen(&hk);
    if (hk == NULL) return;
    RtlInitUnicodeString(&vn, name);
    (VOID)ZwSetValueKey(hk, &vn, 0u, 4u /* REG_DWORD */, &val, 4u);
    ZwClose(hk);
}

/* ============================================================================
 * T0 (Goal-1): prove the driver runs, the log/registry channels work, and the
 * TLMM bit-bang pins can be configured + clocked - WITHOUT touching GCC, SE4,
 * SMMU or downloading firmware. Only reads the Novatek chip-id block.
 * ========================================================================== */
/* ---- T1 bring-up thread (v1.3.0.0; enabled in v1.4.0.2 after T0 proof) ------
 * T0/T0' are probe-only by design. TOUCH_T1_LAUNCH=1 arms full bring-up: after
 * a successful chip-id read, TouchStartHw launches TouchThread, which runs
 * NvtBootAndFlash (firmware download gate) and then the 4ms coordinate polling
 * loop. v1.4.0.1 device-proved T0' transport on 2026-12-28 (bb t9 readback +
 * non-FF raw id + T0 chipid ok=1), so v1.4.0.2 turns the gate on. */
#ifndef TOUCH_T1_LAUNCH
#define TOUCH_T1_LAUNCH 1u
#endif

/* TOUCH_T1_NOISE gate: defined up with the register constants (before its
   first use in the power callback + thread). */

static NTSTATUS TouchLaunchThread(PTOUCH_DEV_EXT E) {
    OBJECT_ATTRIBUTES oa;
    HANDLE hThread = NULL;
    NTSTATUS st;

    InitObjAttr(&oa, NULL, OBJ_KERNEL_HANDLE);
    KeClearEvent(&E->ThreadDone);
    E->Running = 1;
    st = PsCreateSystemThread(&hThread, THREAD_ALL_ACCESS, &oa, NULL, NULL,
                              (PKSTART_ROUTINE)TouchThread, E);
    if (!NT_SUCCESS(st)) {
        E->Running = 0;
        KeSetEvent(&E->ThreadDone, IO_NO_INCREMENT, FALSE);
        return st;
    }
    /* Keep the dispatcher-object pointer (not the handle) for the
       KeWaitForSingleObject / ObfDereferenceObject pair in TouchStopHw. */
    st = ObReferenceObjectByHandle(hThread, THREAD_ALL_ACCESS, *PsThreadType,
                                   KernelMode, &E->ThreadObj, NULL);
    ZwClose(hThread);
    if (!NT_SUCCESS(st)) {
        /* The worker already exists even though no thread object was captured.
           Stop it and wait for its final event before returning to the caller,
           so MMIO teardown cannot race an active thread. */
        E->StopFlag = 1;
        KeSetEvent(&E->WakeEvent, IO_NO_INCREMENT, FALSE);
        KeWaitForSingleObject(&E->ThreadDone, Executive, KernelMode, FALSE, NULL);
        E->ThreadObj = NULL;
        E->Running = 0;
        return st;
    }
    return STATUS_SUCCESS;
}

static NTSTATUS TouchStartHw(PTOUCH_DEV_EXT E) {
    PHYSICAL_ADDRESS pa;
    KIRQL oldIrql;

    if (E->Running) return STATUS_SUCCESS;

    oldIrql = KeAcquireSpinLockRaiseToDpc(&E->Lock);
    if (E->Removing == 2) {
        KeReleaseSpinLock(&E->Lock, oldIrql);
        return STATUS_NO_SUCH_DEVICE;
    }
    E->Removing = 0;
    E->StopFlag = 0;
    E->PendingIrpCount = 0u;
    KeReleaseSpinLock(&E->Lock, oldIrql);
    KeClearEvent(&E->PendingIrpsDrained);

    TouchRegLoadLogPath(E);
    LogAppendStr(E, "T1 build v1.4.0.39-edgelatch live-package enabled direct-recover persist-slot stuck-net notick int-gate pullup nofallback gate-rearm nowndump quietlog oeminit densint fastpoll intconfirm intresync nbarm nodatagrace fastarm log512k log=");
    LogAppendStr(E, E->LogPathReady ? "esp" : "ram");
    LogAppendStr(E, " map="); LogAppendHex(E, E->MapMode, 1);
    LogAppendStr(E, "\r\n");
    LogFlushToFile(E);
    TouchRegStr(L"Phase", L"t0-enter");
    LogAppendStr(E, "T0 enter (TLMM bitbang; no GCC/SE/SMMU access)\r\n");
    LogFlushToFile(E);
    TouchRegDw(L"LogCreateSt", (ULONG)E->LogCreateSt);
    TouchRegDw(L"LogWriteSt", (ULONG)E->LogWriteSt);

    if (E->Gpio161Base == NULL) {
        pa.QuadPart = (LONGLONG)TLMM_GPIO161_PHYS;
        E->Gpio161Base = (PUCHAR)MmMapIoSpaceEx(pa, 0x1000, PAGE_READWRITE | PAGE_NOCACHE);
    }
    if (E->Gpio162Base == NULL) {
        pa.QuadPart = (LONGLONG)TLMM_GPIO162_PHYS;
        E->Gpio162Base = (PUCHAR)MmMapIoSpaceEx(pa, 0x1000, PAGE_READWRITE | PAGE_NOCACHE);
    }
    LogAppendStr(E, "T0 g161="); LogAppendHex(E, (E->Gpio161Base != NULL) ? 1u : 0u, 1);
    LogAppendStr(E, " g162="); LogAppendHex(E, (E->Gpio162Base != NULL) ? 1u : 0u, 1);
    LogAppendStr(E, "\r\n");
    LogFlushToFile(E);

    if (!TouchBbPrepare(E)) {
        TouchRegStr(L"Phase", L"t0-tlmm-map-fail");
        LogAppendStr(E, "T0 TLMM map FAIL\r\n");
        LogFlushToFile(E);
        return STATUS_SUCCESS;
    }
    TouchRegStr(L"Phase", L"t0-pins-cfg");
    LogAppendStr(E, "T0 pins cfg48=0x"); LogAppendHex(E, BbRd(E, BB_PAGE(0) + BB_CFG), 3);
    LogAppendStr(E, " cfg49=0x"); LogAppendHex(E, BbRd(E, BB_PAGE(1) + BB_CFG), 3);
    LogAppendStr(E, " cfg50=0x"); LogAppendHex(E, BbRd(E, BB_PAGE(2) + BB_CFG), 3);
    LogAppendStr(E, " cfg51=0x"); LogAppendHex(E, BbRd(E, BB_PAGE(3) + BB_CFG), 3);
    LogAppendStr(E, " io48=0x"); LogAppendHex(E, BbRd(E, BB_PAGE(0) + BB_IO), 2);
    LogAppendStr(E, " io51=0x"); LogAppendHex(E, BbRd(E, BB_PAGE(3) + BB_IO), 2);
    LogAppendStr(E, "\r\n");
    LogFlushToFile(E);

    /* reset pulse via GPIO161, then a raw bit-bang read of the Novatek id block */
    NvtSetResetPin(E, FALSE);
    DelayMs(10);
    NvtSetResetPin(E, TRUE);
    DelayMs(60);
    LogAppendStr(E, "bb t10: rst pulse done\r\n"); LogFlushToFile(E);
    TouchRegStr(L"Phase", L"t0-read-id");
    {
        UCHAR rb[8];
        ULONG k;
        NvtSetPage(E, NVT_CHIP_VER_TRIM_ADDR);
        memset(rb, 0, sizeof(rb));
        rb[0] = (UCHAR)(NVT_CHIP_VER_TRIM_ADDR & 0x7Fu);
        (VOID)NvtSpiRead(E, rb, 7u);
        LogAppendStr(E, "T0 raw:");
        for (k = 0; k < 7u; k++) { LogAppendStr(E, " "); LogAppendHex(E, rb[k], 2); }
        LogAppendStr(E, "\r\n");
        LogFlushToFile(E);
    }
    {
        BOOLEAN idOk = NvtCheckChipId(E);
        ULONG k;
        LogAppendStr(E, "T0 chipid ok="); LogAppendHex(E, idOk ? 1u : 0u, 1);
        LogAppendStr(E, " id=");
        for (k = 0; k < 6u; k++) { LogAppendStr(E, " "); LogAppendHex(E, E->ChipId[k], 2); LogAppendStr(E, " "); }
        LogAppendStr(E, " casc="); LogAppendHex(E, E->IsCascade, 1);
        LogAppendStr(E, " spiErr="); LogAppendHex(E, E->SpiErrors, 4);
        LogAppendStr(E, "\r\n");
        LogFlushToFile(E);
#if TOUCH_T1_LAUNCH
        if (idOk) {
            LogAppendStr(E, "T1 thread launch begin\r\n");
            LogFlushToFile(E);
            NTSTATUS lst = TouchLaunchThread(E);
            TouchRegStr(L"Phase", L"t1-thread");
            LogAppendStr(E, "T1 thread launch=0x"); LogAppendHex(E, (ULONG)lst, 8);
            LogAppendStr(E, "\r\n");
            LogFlushToFile(E);
        } else {
            LogAppendStr(E, "T1 skipped: chipid fail\r\n");
            LogFlushToFile(E);
        }
#endif
    }
#if TOUCH_T1_LAUNCH
    /* Power-management wiring (R3/PW-9): the display-off + ACDC callbacks were
       ported but never registered - the thread's DisplayOff wait branch was dead.
       Registered here so the T1 thread suspends polling with the display and
       tracks AC/DC for the patch-9 charge commands. Registration failure is
       logged but does not fail START_DEVICE (polling loop still works). */
    {
        LogAppendStr(E, "T1 pw-reg display begin\r\n"); LogFlushToFile(E);
        NTSTATUS pst = PoRegisterPowerSettingCallback(E->Self, &GUID_CONSOLE_DISPLAY_STATE, TouchPowerSettingCb, E, &E->PowerCbReg);
        LogAppendStr(E, "T1 pw-reg display=0x"); LogAppendHex(E, (ULONG)pst, 8); LogAppendStr(E, "\r\n");
        LogFlushToFile(E);
        LogAppendStr(E, "T1 pw-reg acdc begin\r\n"); LogFlushToFile(E);
        pst = PoRegisterPowerSettingCallback(E->Self, &GUID_ACDC_POWER_SOURCE, TouchPowerSettingCb, E, &E->PowerCbReg2);
        LogAppendStr(E, "T1 pw-reg acdc=0x"); LogAppendHex(E, (ULONG)pst, 8); LogAppendStr(E, "\r\n");
        LogFlushToFile(E);
    }
#endif
    TouchRegStr(L"Phase", L"t0-done");
#if TOUCH_T1_LAUNCH
    LogAppendStr(E, "T0 done (T1 thread armed)\r\n");
#else
    LogAppendStr(E, "T0 done (firmware download disabled in T0)\r\n");
#endif
    LogFlushToFile(E);
    return STATUS_SUCCESS;
}


static VOID TouchStopHw(PTOUCH_DEV_EXT E, BOOLEAN finalRemove) {
    NTSTATUS ust;
    ULONG pending;

    LogAppendStr(E, "STOP begin final="); LogAppendHex(E, finalRemove ? 1u : 0u, 1);
    LogAppendStr(E, " rem="); LogAppendHex(E, (ULONG)E->Removing, 1);
    LogAppendStr(E, " stop="); LogAppendHex(E, (ULONG)E->StopFlag, 1);
    LogAppendStr(E, " throbj="); LogAppendHex(E, (E->ThreadObj != NULL) ? 1u : 0u, 1);
    LogAppendStr(E, " cb1="); LogAppendHex(E, (E->PowerCbReg != NULL) ? 1u : 0u, 1);
    LogAppendStr(E, " cb2="); LogAppendHex(E, (E->PowerCbReg2 != NULL) ? 1u : 0u, 1);
    LogAppendStr(E, " pend="); LogAppendHex(E, E->PendingIrpCount, 2);
    LogAppendStr(E, "\r\n"); LogFlushToFile(E);

    KIRQL oldIrql = KeAcquireSpinLockRaiseToDpc(&E->Lock);
    E->Removing = finalRemove ? 2 : 1;
    E->StopFlag = 1;
    KeReleaseSpinLock(&E->Lock, oldIrql);
    LogAppendStr(E, "STOP flags set\r\n"); LogFlushToFile(E);
    KeClearEvent(&E->PendingIrpsDrained);
    LogAppendStr(E, "STOP drain event cleared\r\n"); LogFlushToFile(E);

    if (E->PowerCbReg != NULL) {
        LogAppendStr(E, "STOP cb1 begin\r\n"); LogFlushToFile(E);
        ust = PoUnregisterPowerSettingCallback(E->PowerCbReg);
        LogAppendStr(E, "STOP cb1 rc=0x"); LogAppendHex(E, (ULONG)ust, 8);
        LogAppendStr(E, "\r\n"); LogFlushToFile(E);
        E->PowerCbReg = NULL;
    }
    if (E->PowerCbReg2 != NULL) {
        LogAppendStr(E, "STOP cb2 begin\r\n"); LogFlushToFile(E);
        ust = PoUnregisterPowerSettingCallback(E->PowerCbReg2);
        LogAppendStr(E, "STOP cb2 rc=0x"); LogAppendHex(E, (ULONG)ust, 8);
        LogAppendStr(E, "\r\n"); LogFlushToFile(E);
        E->PowerCbReg2 = NULL;
    }
    E->StopFlag = 1;
    LogAppendStr(E, "STOP wake set begin\r\n"); LogFlushToFile(E);
    KeSetEvent(&E->WakeEvent, IO_NO_INCREMENT, FALSE);
    LogAppendStr(E, "STOP threaddone wait begin\r\n"); LogFlushToFile(E);
    KeWaitForSingleObject(&E->ThreadDone, Executive, KernelMode, FALSE, NULL);
    LogAppendStr(E, "STOP threaddone wait done\r\n"); LogFlushToFile(E);
    if (E->ThreadObj != NULL) {
        LogAppendStr(E, "STOP threadobj wait begin\r\n"); LogFlushToFile(E);
        KeWaitForSingleObject(E->ThreadObj, Executive, KernelMode, FALSE, NULL);
        LogAppendStr(E, "STOP threadobj wait done\r\n"); LogFlushToFile(E);
        LogAppendStr(E, "STOP threadobj deref begin\r\n"); LogFlushToFile(E);
        ObfDereferenceObject(E->ThreadObj);
        LogAppendStr(E, "STOP threadobj deref done\r\n"); LogFlushToFile(E);
        E->ThreadObj = NULL;
    } else {
        LogAppendStr(E, "STOP threadobj null\r\n"); LogFlushToFile(E);
    }
    pending = E->PendingIrpCount;
    LogAppendStr(E, "STOP cancel begin pend="); LogAppendHex(E, pending, 2);
    LogAppendStr(E, "\r\n"); LogFlushToFile(E);
    TouchCancelAllPendingIrps(E);
    LogAppendStr(E, "STOP cancel done pend="); LogAppendHex(E, E->PendingIrpCount, 2);
    LogAppendStr(E, "\r\n"); LogFlushToFile(E);
    LogAppendStr(E, "STOP drain signal begin\r\n"); LogFlushToFile(E);
    TouchSignalIfPendingIrpsDrained(E);
    LogAppendStr(E, "STOP drain wait begin\r\n"); LogFlushToFile(E);
    KeWaitForSingleObject(&E->PendingIrpsDrained, Executive, KernelMode, FALSE, NULL);
    LogAppendStr(E, "STOP drain wait done\r\n"); LogFlushToFile(E);
    if (E->TimerResSet) {
        LogAppendStr(E, "STOP timer off begin\r\n"); LogFlushToFile(E);
        ExSetTimerResolution(10000u, FALSE);
        E->TimerResSet = FALSE;
        LogAppendStr(E, "STOP timer off done\r\n"); LogFlushToFile(E);
    }
    if (E->Gpio161Base != NULL) {
        LogAppendStr(E, "STOP unmap g161 begin\r\n"); LogFlushToFile(E);
        MmUnmapIoSpace(E->Gpio161Base, 0x1000);
        E->Gpio161Base = NULL;
        LogAppendStr(E, "STOP unmap g161 done\r\n"); LogFlushToFile(E);
    }
    if (E->Gpio162Base != NULL) {
        LogAppendStr(E, "STOP unmap g162 begin\r\n"); LogFlushToFile(E);
        MmUnmapIoSpace(E->Gpio162Base, 0x1000);
        E->Gpio162Base = NULL;
        LogAppendStr(E, "STOP unmap g162 done\r\n"); LogFlushToFile(E);
    }
    if (E->TlmmSpiBase != NULL) {
        LogAppendStr(E, "STOP unmap spi begin\r\n"); LogFlushToFile(E);
        MmUnmapIoSpace(E->TlmmSpiBase, 0x4000u);
        E->TlmmSpiBase = NULL;
        LogAppendStr(E, "STOP unmap spi done\r\n"); LogFlushToFile(E);
    }
    LogAppendStr(E, "STOP exit\r\n"); LogFlushToFile(E);
}

/* ---- WDM HID Minidriver Dispatch Routines ---- */
static NTSTATUS SyncCompletion(PDEVICE_OBJECT DevObj, PIRP Irp, PVOID Ctx) {
    (VOID)DevObj;
    (VOID)Irp;
    KeSetEvent((PKEVENT)Ctx, IO_NO_INCREMENT, FALSE);
    return STATUS_MORE_PROCESSING_REQUIRED;
}

/* v1.4.0.9: passive observer on stop-family PnP pass-downs. The lower stack
   completes the IRP; this only records the final status so a crash that lands
   after completion still leaves a breadcrumb. Returns STATUS_SUCCESS so the
   IRP continues its normal completion to the caller (HIDCLASS). */
static NTSTATUS PnpPassDownDone(PDEVICE_OBJECT DevObj, PIRP Irp, PVOID Ctx) {
    (VOID)Ctx;
    PTOUCH_DEV_EXT E = GetMiniExt(DevObj);
    /* Do not touch the stack location here: inside a completion routine the
       current location belongs to the caller. IoStatus.Status is final once
       the completion chain has run, so it is safe to read. */
    LogAppendTime(E);
    LogAppendStr(E, " PNP passdown complete st=0x"); LogAppendHex(E, (ULONG)Irp->IoStatus.Status, 8);
    LogAppendStr(E, "\r\n"); LogFlushToFile(E);
    return STATUS_SUCCESS;
}

static NTSTATUS TouchAddDevice(PDRIVER_OBJECT DrvObj, PDEVICE_OBJECT FunctionalDevObj) {
    (VOID)DrvObj;
    PTOUCH_DEV_EXT E = GetMiniExt(FunctionalDevObj);
    memset(E, 0, sizeof(*E));
    E->Self = FunctionalDevObj;
    KeInitializeSpinLock(&E->Lock);
    KeInitializeEvent(&E->WakeEvent, NotificationEvent, FALSE);
    KeInitializeEvent(&E->ThreadDone, NotificationEvent, TRUE);
    KeInitializeEvent(&E->LogLock, SynchronizationEvent, TRUE);
    KeInitializeEvent(&E->PendingIrpsDrained, NotificationEvent, TRUE);
    /* v1.4.0.18: load LogPath/MapMode here so even the first PnP-enter lines
     * land on the ESP; previously they hit the RAM-disk fallback because the
     * path was only read later inside TouchStartHw. */
    TouchRegLoadLogPath(E);
    TLOG("AddDevice FDO=%p\n", FunctionalDevObj);
    return STATUS_SUCCESS;
}

static NTSTATUS TouchCreateClose(PDEVICE_OBJECT DevObj, PIRP Irp) {
    (VOID)DevObj;
    Irp->IoStatus.Status = STATUS_SUCCESS;
    Irp->IoStatus.Information = 0;
    IofCompleteRequest(Irp, IO_NO_INCREMENT);
    return STATUS_SUCCESS;
}

static NTSTATUS TouchInternalIoctlInner(PDEVICE_OBJECT DevObj, PIRP Irp) {
    PTOUCH_DEV_EXT E = GetMiniExt(DevObj);
    PIO_STACK_LOCATION sp = IoGetCurrentIrpStackLocation(Irp);
    ULONG code   = sp->Parameters.DeviceIoControl.IoControlCode;
    ULONG outLen = sp->Parameters.DeviceIoControl.OutputBufferLength;
    NTSTATUS st  = STATUS_NOT_SUPPORTED;
    ULONG_PTR info = 0;

    switch (code) {
    case IOCTL_HID_GET_DEVICE_DESCRIPTOR:
        if (Irp->UserBuffer == NULL || outLen < sizeof(HID_DESCRIPTOR)) {
            st = STATUS_BUFFER_TOO_SMALL;
        } else {
            PHID_DESCRIPTOR desc = (PHID_DESCRIPTOR)Irp->UserBuffer;
            desc->bLength = sizeof(HID_DESCRIPTOR);
            desc->bDescriptorType = 0x21u; /* HID_HID_DESCRIPTOR_TYPE */
            desc->bcdHID = 0x0111u;
            desc->bCountry = 0x00u;
            desc->bNumDescriptors = 1u;
            desc->DescriptorList[0].bReportType = 0x22u; /* HID_REPORT_DESCRIPTOR_TYPE */
            desc->DescriptorList[0].wReportLength = (USHORT)sizeof(g_HidReportDesc);
            info = sizeof(HID_DESCRIPTOR);
            st = STATUS_SUCCESS;
        }
        break;

    case IOCTL_HID_GET_REPORT_DESCRIPTOR:
        if (Irp->UserBuffer == NULL || outLen < sizeof(g_HidReportDesc)) {
            st = STATUS_BUFFER_TOO_SMALL;
        } else {
            memcpy(Irp->UserBuffer, g_HidReportDesc, sizeof(g_HidReportDesc));
            info = sizeof(g_HidReportDesc);
            st = STATUS_SUCCESS;
        }
        break;

    case IOCTL_HID_GET_DEVICE_ATTRIBUTES:
        if (Irp->UserBuffer == NULL || outLen < sizeof(HID_DEVICE_ATTRIBUTES)) {
            st = STATUS_BUFFER_TOO_SMALL;
        } else {
            PHID_DEVICE_ATTRIBUTES attr = (PHID_DEVICE_ATTRIBUTES)Irp->UserBuffer;
            memset(attr, 0, sizeof(*attr));
            attr->Size          = sizeof(HID_DEVICE_ATTRIBUTES);
            attr->VendorID      = 0x2A70u; /* OnePlus */
            attr->ProductID     = 0x3653u; /* caihong NT36532 */
            attr->VersionNumber = 0x0100u;
            info = sizeof(HID_DEVICE_ATTRIBUTES);
            st = STATUS_SUCCESS;
        }
        break;

    case IOCTL_HID_READ_REPORT: {
        /* touch-enrich: reports are variable-length by collection (touch 10B /
           pen 10B / keypad 5B); the stack sizes its read buffer per the
           collection being drained, so copy and return the actual length. */
        UCHAR rptLen;
        if (Irp->UserBuffer == NULL || outLen < 2u) {
            st = STATUS_BUFFER_TOO_SMALL;
            break;
        }
        KIRQL oldIrql = KeAcquireSpinLockRaiseToDpc(&E->Lock);
        if (E->Removing != 0) {
            KeReleaseSpinLock(&E->Lock, oldIrql);
            st = STATUS_DELETE_PENDING;
            break;
        }
        if (E->QueueCount > 0u) {
            rptLen = E->ReportLen[E->QueueHead];
            if (rptLen == 0u || rptLen > HID_MAX_REPORT_LEN) rptLen = HID_TOUCH_REPORT_LEN;
            if (outLen < (ULONG)rptLen) {
                KeReleaseSpinLock(&E->Lock, oldIrql);
                st = STATUS_BUFFER_TOO_SMALL;
                break;
            }
            memcpy(Irp->UserBuffer, E->ReportQueue[E->QueueHead], rptLen);
            E->QueueHead = (E->QueueHead + 1u) % REPORT_QUEUE_CAP;
            E->QueueCount--;
            E->ReportsSent++;
            KeReleaseSpinLock(&E->Lock, oldIrql);
            Irp->IoStatus.Status = STATUS_SUCCESS;
            Irp->IoStatus.Information = rptLen;
            IofCompleteRequest(Irp, IO_NO_INCREMENT);
            return STATUS_SUCCESS;
        }
        KeReleaseSpinLock(&E->Lock, oldIrql);

        /* Lock order is I/O cancel lock -> device lock. The cancel routine
           releases the cancel lock before taking the device lock, so this
           pair cannot deadlock. Registering under both locks guarantees the
           pending slot exists before cancellation can run. */
        KIRQL cancelIrql;
        IoAcquireCancelSpinLock(&cancelIrql);
        KeAcquireSpinLockAtDpcLevel(&E->Lock);
        if (E->Removing != 0) {
            KeReleaseSpinLockFromDpcLevel(&E->Lock);
            IoReleaseCancelSpinLock(cancelIrql);
            st = STATUS_DELETE_PENDING;
            break;
        }
        if (E->QueueCount > 0u) {
            rptLen = E->ReportLen[E->QueueHead];
            if (rptLen == 0u || rptLen > HID_MAX_REPORT_LEN) rptLen = HID_TOUCH_REPORT_LEN;
            if (outLen < (ULONG)rptLen) {
                KeReleaseSpinLockFromDpcLevel(&E->Lock);
                IoReleaseCancelSpinLock(cancelIrql);
                st = STATUS_BUFFER_TOO_SMALL;
                break;
            }
            memcpy(Irp->UserBuffer, E->ReportQueue[E->QueueHead], rptLen);
            E->QueueHead = (E->QueueHead + 1u) % REPORT_QUEUE_CAP;
            E->QueueCount--;
            E->ReportsSent++;
            KeReleaseSpinLockFromDpcLevel(&E->Lock);
            IoReleaseCancelSpinLock(cancelIrql);
            Irp->IoStatus.Status = STATUS_SUCCESS;
            Irp->IoStatus.Information = rptLen;
            IofCompleteRequest(Irp, IO_NO_INCREMENT);
            return STATUS_SUCCESS;
        }
        if (Irp->Cancel) {
            KeReleaseSpinLockFromDpcLevel(&E->Lock);
            IoReleaseCancelSpinLock(cancelIrql);
            Irp->IoStatus.Status = STATUS_CANCELLED;
            Irp->IoStatus.Information = 0;
            IofCompleteRequest(Irp, IO_NO_INCREMENT);
            return STATUS_CANCELLED;
        }
        ULONG slot = MAX_PENDING_IRPS;
        for (ULONG i = 0; i < MAX_PENDING_IRPS; i++) {
            if (E->PendingIrps[i] == NULL) { slot = i; break; }
        }
        if (slot == MAX_PENDING_IRPS) {
            KeReleaseSpinLockFromDpcLevel(&E->Lock);
            IoReleaseCancelSpinLock(cancelIrql);
            st = STATUS_INSUFFICIENT_RESOURCES;
            break;
        }

        IoMarkIrpPending(Irp);
        IoSetCancelRoutine(Irp, TouchCancelReadIrp);
        E->PendingIrps[slot] = Irp;
        E->PendingIrpCount++;
        {
            LONG mx = __atomic_load_n(&E->HidPendingMax, __ATOMIC_RELAXED);
            if ((LONG)E->PendingIrpCount > mx) {
                __atomic_store_n(&E->HidPendingMax, (LONG)E->PendingIrpCount, __ATOMIC_RELAXED);
            }
        }
        KeReleaseSpinLockFromDpcLevel(&E->Lock);
        IoReleaseCancelSpinLock(cancelIrql);
        return STATUS_PENDING;
    }

    case IOCTL_HID_GET_FEATURE: {
        PHID_XFER_PACKET pkt = (PHID_XFER_PACKET)Irp->UserBuffer;
        if (pkt == NULL || pkt->reportBuffer == NULL) {
            st = STATUS_INVALID_PARAMETER;
        } else if (pkt->reportId == HID_REPORT_ID_MAXCOUNT) {
            if (pkt->reportBufferLen < 2u) {
                st = STATUS_BUFFER_TOO_SMALL;
            } else {
                pkt->reportBuffer[0] = HID_REPORT_ID_MAXCOUNT;
                pkt->reportBuffer[1] = TOUCH_MAX_FINGERS;
                info = 2u;
                st = STATUS_SUCCESS;
            }
        } else if (pkt->reportId == HID_REPORT_ID_THQA) {
            if (pkt->reportBufferLen < 257u) {
                st = STATUS_BUFFER_TOO_SMALL;
            } else {
                pkt->reportBuffer[0] = HID_REPORT_ID_THQA;
                memcpy(pkt->reportBuffer + 1, g_ThqaBlob, 256u);
                info = 257u;
                st = STATUS_SUCCESS;
            }
        } else {
            st = STATUS_INVALID_DEVICE_REQUEST;
        }
        break;
    }

    case IOCTL_HID_ACTIVATE_DEVICE:
        st = STATUS_SUCCESS;
        info = 0;
        break;

    case IOCTL_HID_DEACTIVATE_DEVICE:
        /* HIDCLASS uses DEACTIVATE as a quiesce boundary; outstanding reads
           must not survive it and later become unload-time pending IRPs. */
        TouchCancelAllPendingIrps(E);
        st = STATUS_SUCCESS;
        info = 0;
        break;

    default:
        st = STATUS_NOT_SUPPORTED;
        info = 0;
        break;
    }

    Irp->IoStatus.Status = st;
    Irp->IoStatus.Information = info;
    IofCompleteRequest(Irp, IO_NO_INCREMENT);
    return st;
}

static NTSTATUS TouchInternalIoctl(PDEVICE_OBJECT DevObj, PIRP Irp) {
    PTOUCH_DEV_EXT E = GetMiniExt(DevObj);
    PIO_STACK_LOCATION sp = IoGetCurrentIrpStackLocation(Irp);
    ULONG code = sp->Parameters.DeviceIoControl.IoControlCode;
    ULONG outLen = sp->Parameters.DeviceIoControl.OutputBufferLength;
    ULONG inLen = sp->Parameters.DeviceIoControl.InputBufferLength;

    __atomic_add_fetch(&E->HidEntered, 1, __ATOMIC_RELAXED);
    __atomic_store_n(&E->HidLastCode, (LONG)code, __ATOMIC_RELAXED);
    __atomic_store_n(&E->HidLastOutLen, (LONG)outLen, __ATOMIC_RELAXED);
    /* v1.4.0.9: HIDCLASS/mshidkmdf traffic was previously invisible; the
       crash window sits between START and an unexplained REMOVE, so log
       every internal IOCTL entry and dispatch return. */
    if (TOUCH_VERBOSE_LOG) {
        LogAppendTime(E);
        LogAppendStr(E, " IOCTL 0x"); LogAppendHex(E, code, 8);
        LogAppendStr(E, " in="); LogAppendHex(E, inLen, 4);
        LogAppendStr(E, " out="); LogAppendHex(E, outLen, 4);
        LogAppendStr(E, "\r\n"); TouchIoctlLogFlush(E);
    }
    NTSTATUS st = TouchInternalIoctlInner(DevObj, Irp);
    if (TOUCH_VERBOSE_LOG && st != STATUS_PENDING) {
        LogAppendTime(E);
        LogAppendStr(E, " IOCTL 0x"); LogAppendHex(E, code, 8);
        LogAppendStr(E, " ret st=0x"); LogAppendHex(E, (ULONG)st, 8);
        LogAppendStr(E, "\r\n"); TouchIoctlLogFlush(E);
    }
    return st;
}

static NTSTATUS TouchPnP(PDEVICE_OBJECT DevObj, PIRP Irp) {
    PTOUCH_DEV_EXT E = GetMiniExt(DevObj);
    PDEVICE_OBJECT nextDev = GetNextDev(DevObj);
    PIO_STACK_LOCATION sp = IoGetCurrentIrpStackLocation(Irp);
    UCHAR minor = sp->MinorFunction;

    LogAppendTime(E);
    LogAppendStr(E, " PNP enter minor=0x"); LogAppendHex(E, minor, 2);
    LogAppendStr(E, " rem="); LogAppendHex(E, (ULONG)E->Removing, 1);
    LogAppendStr(E, " stop="); LogAppendHex(E, (ULONG)E->StopFlag, 1);
    LogAppendStr(E, "\r\n"); LogFlushToFile(E);

    if (minor == IRP_MN_START_DEVICE) {
        KEVENT ev;
        KeInitializeEvent(&ev, NotificationEvent, FALSE);
        IoCopyCurrentIrpStackLocationToNext(Irp);
        IoSetCompletionRoutine(Irp, SyncCompletion, &ev);
        NTSTATUS st = IofCallDriver(nextDev, Irp);
        if (st == STATUS_PENDING) {
            KeWaitForSingleObject(&ev, Executive, KernelMode, FALSE, NULL);
            st = Irp->IoStatus.Status;
        }
        if (NT_SUCCESS(st)) {
            st = TouchStartHw(E);
        }
        LogAppendTime(E);
        LogAppendStr(E, " PNP start complete st=0x"); LogAppendHex(E, (ULONG)st, 8);
        LogAppendStr(E, "\r\n"); LogFlushToFile(E);
        Irp->IoStatus.Status = st;
        IofCompleteRequest(Irp, IO_NO_INCREMENT);
        return st;
    }

    if (minor == IRP_MN_STOP_DEVICE ||
        minor == IRP_MN_REMOVE_DEVICE ||
        minor == IRP_MN_SURPRISE_REMOVAL) {
        LogAppendTime(E);
        LogAppendStr(E, " PNP stop dispatch\r\n"); LogFlushToFile(E);
        TouchStopHw(E, (minor == IRP_MN_STOP_DEVICE) ? FALSE : TRUE);
        LogAppendTime(E);
        LogAppendStr(E, " PNP stop return\r\n"); LogFlushToFile(E);
    }

    IoCopyCurrentIrpStackLocationToNext(Irp);
    if (minor == IRP_MN_STOP_DEVICE ||
        minor == IRP_MN_REMOVE_DEVICE ||
        minor == IRP_MN_SURPRISE_REMOVAL) {
        /* vendored wdm_arm64.h sets SL_INVOKE_ON_SUCCESS|ERROR|CANCEL itself */
        IoSetCompletionRoutine(Irp, PnpPassDownDone, E);
    }
    /* v1.4.0.9: record the FDO being passed to and the synchronous return so
       a crash after pass-down still shows which target accepted the IRP.
       nd is logged hi/lo because LogAppendHex only formats ULONG. */
    ULONG_PTR ndv = (ULONG_PTR)nextDev;
    LogAppendTime(E);
    LogAppendStr(E, " PNP pass down nd=");
    LogAppendHex(E, (ULONG)(ndv >> 32), 8);
    LogAppendHex(E, (ULONG)(ndv & 0xFFFFFFFFu), 8);
    LogAppendStr(E, "\r\n"); LogFlushToFile(E);
    NTSTATUS st = IofCallDriver(nextDev, Irp);
    if (st != STATUS_PENDING) {
        LogAppendTime(E);
        LogAppendStr(E, " PNP pass down ret st=0x"); LogAppendHex(E, (ULONG)st, 8);
        LogAppendStr(E, "\r\n"); LogFlushToFile(E);
    }
    return st;
}

static NTSTATUS TouchPower(PDEVICE_OBJECT DevObj, PIRP Irp) {
    PoStartNextPowerIrp(Irp);
    IoCopyCurrentIrpStackLocationToNext(Irp);
    return PoCallDriver(GetNextDev(DevObj), Irp);
}

static NTSTATUS TouchSystemControl(PDEVICE_OBJECT DevObj, PIRP Irp) {
    IoCopyCurrentIrpStackLocationToNext(Irp);
    return IofCallDriver(GetNextDev(DevObj), Irp);
}

NTSTATUS DriverEntry(PDRIVER_OBJECT DriverObject, PUNICODE_STRING RegistryPath) {
    HID_MINIDRIVER_REGISTRATION reg;

    DriverObject->DriverExtension->AddDevice                  = TouchAddDevice;
    DriverObject->MajorFunction[IRP_MJ_CREATE]                = TouchCreateClose;
    DriverObject->MajorFunction[IRP_MJ_CLOSE]                 = TouchCreateClose;
    DriverObject->MajorFunction[IRP_MJ_INTERNAL_DEVICE_CONTROL] = TouchInternalIoctl;
    DriverObject->MajorFunction[IRP_MJ_PNP]                   = TouchPnP;
    DriverObject->MajorFunction[IRP_MJ_POWER]                 = TouchPower;
    DriverObject->MajorFunction[IRP_MJ_SYSTEM_CONTROL]        = TouchSystemControl;

    memset(&reg, 0, sizeof(reg));
    reg.Revision            = HID_REVISION;
    reg.DriverObject        = DriverObject;
    reg.RegistryPath        = RegistryPath;
    reg.DeviceExtensionSize = sizeof(TOUCH_DEV_EXT);
    reg.DevicesArePolled    = FALSE;

    NTSTATUS st = HidRegisterMinidriver(&reg);
    TLOG("DriverEntry HidRegisterMinidriver -> 0x%08X\n", (ULONG)st);
    return st;
}

/* v1.4.0.39: keep .text size 8-byte aligned for the -O0 lld link
 * (PsThreadType import thunk sits right after .text, loaded with an 8-byte ldr). */
__asm__(".balign 8\n");
