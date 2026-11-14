# Shared core Windows build candidate

The AxiomConsoleHarness build pins JamesDSPManager at
4cfbcb0dadfece8613618ab6719ca255eb70a992, a descendant of Android-qualified
107045b. Initialize `third_party/JamesDSPManager` before configuring. The
candidate revision is local; remote availability is not implied. Missing, dirty
or different revisions fail configuration.

MSVC19.51, C11 atomics and `/fp:strict` are the validated boundary. The build
compiles89 canonical shared C sources and one interpreter, plus the Windows output sink; eel2/cpthread.c is
excluded. The shared packedPCM test is an explicit auxiliary C source.
`tools/qualify_windows_adoption.py --help` describes the verifier. Run native
commands through `tools/Invoke-OwnedWindowsProcess.ps1`, build outside the
source tree and retain failed logs.

`LiveprogSession` owns one attached runtime and candidates. A serialized control
owner prepares exact source bytes, hashes them, preserves last-valid programs,
retries BUSY, rejects stale generations and distinguishes applied/rejected/
reload-required parameters. A stale submitted request cannot cancel newer
pending work. Freeze remains independent across reload. Source assignment wins
over initial seeds. Stop producers and drain processing before destroying the
session; close reports BUSY while a borrowed processing lease remains held.

`DspControlWorker` owns config/source I/O, compilation, publication retries and
retirement. The WASAPI loop queues reload/status requests without waiting for
control. The controller takes one nonblocking engine lock; unavailable state
bypasses the block. Large submissions split at preallocated capacity. Darwin
crossfade storage is preallocated, and retired engines are freed by control.

Twelve ordinary native CTest cases pass in Debug and Release. Four isolated failure-probe cases also pass in each mode. Dragon1.0.2 from EELVault
9b3be2f0e6c9ae003f8dcdaa1601ceadba15fcdc supplies actual four-section control
signal tests. Original1.0.1 is separately tested for explicit reload-required
outcomes. Original failed legacy signal sweeps remain in historical evidence;
the source is never rewritten on load. Both fixtures are explicit CMake inputs:
`JDSP_DRAGON_SCRIPT` and `JDSP_LEGACY_DRAGON_SCRIPT`; missing inputs return77.

The Windows CUSTOM_CMD callback writes to a scoped per-engine64-record queue,
with511 payload bytes per record. One nonblocking attempt drops full/contended
writes with a counter; long records report truncation. Control drains before
stream delivery. Unowned output is discarded. Script generation is sampled only
after audio admission; publication changes identity under the same bridge gate.
Tests cover real init/sample output, separate engines, nested ownership, reload,
truncation and two-producer contention with exact drop accounting.

The canonical4cfbcb0 core stages checked ASRC filters/history/scratch before
committing runtime/native format. Allocation failure preserves last-valid rate,
buffers, history and processing. Partial startup is cleaned and rejected by the
host. All resampler allocation sites are swept on three rate-change routes and
two startup routes in Linux fatal ASan/UBSan/leak and actual Windows tests.
The original malloc-failure null-store reproducer is retained and now passes.
Core sanitizer suites pass41 cases each in Debug/Release; original Android and
Linux pins remain preserved and need coordinated requalification before promotion.

Actual compiler-gate contention is exercised on a different processing thread.
Steady processing at22.05k/96k/48k and overflow silence preserve canaries.
Debug CRT heap monitoring sees zero events on those processing paths; Release
C++ new/delete monitoring sees zero events. Release CRT allocations are not
instrumented, and arbitrary EEL builtin resource guarantees are not inferred.
Test-hook libraries exist only in the separate lifecycle_probes build. The
ordinary qualifier rejects their compile flags and symbols.

This is a development candidate. Task4 correlated controller results, owned
processor lifecycle, migration and structured output remain; existing native
health logging still writes from WASAPI and must move before a full I/O guarantee.
Task5 final whole-branch review and packaging remain. No Windows package has been
archived; installed0.2.0 and live routes are unchanged.
