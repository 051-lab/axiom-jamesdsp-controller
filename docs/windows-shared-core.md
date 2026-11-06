# Shared core Windows build candidate

The AxiomConsoleHarness build pins JamesDSPManager at
1c349d36733d696649793f98885f3103bef18b89, a descendant of Android-qualified
107045b. Initialize `third_party/JamesDSPManager` before configuring. The
candidate revision is local; remote availability is not implied. Missing, dirty
or different revisions fail configuration.

MSVC19.51, C11 atomics and `/fp:strict` are the validated boundary. The build
compiles89 canonical shared C sources and one interpreter; eel2/cpthread.c is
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

Eight native CTest cases pass in Debug and Release. Dragon1.0.2 from EELVault
9b3be2f0e6c9ae003f8dcdaa1601ceadba15fcdc supplies actual four-section control
signal tests. Original1.0.1 is separately tested for explicit reload-required
outcomes. Original failed legacy signal sweeps remain in historical evidence;
the source is never rewritten on load. Both fixtures are explicit CMake inputs:
`JDSP_DRAGON_SCRIPT` and `JDSP_LEGACY_DRAGON_SCRIPT`; missing inputs return77.

This is a development candidate. Per-engine bounded script-output delivery,
remaining ASRC/concurrent-compiler lifecycle qualification, controller correlated
status/protocol, migration, final review and packaging are pending. Existing
native health logging still writes from WASAPI. Do not claim all audio-thread
output is bounded yet. No Windows package has been archived; installed0.2.0 and
live routes are unchanged.
