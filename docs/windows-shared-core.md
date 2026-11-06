# Shared core Windows build candidate

The current AxiomConsoleHarness build uses the JamesDSPManager submodule at
1c349d36733d696649793f98885f3103bef18b89, a descendant of the Android-qualified
107045b core. Initialize `third_party/JamesDSPManager` before configuring.
The candidate revision is currently local; no remote availability is implied.
Missing, dirty, or different source revisions fail configuration.

MSVC19.51, C11 atomics and `/fp:strict` are the validated toolchain boundary.
The build compiles89 canonical shared C sources, including one EEL interpreter.
It excludes the duplicate eel2/cpthread.c wrapper. The shared packedPCM test is
an explicit auxiliary source. Ordinary library symbol inventories reject hooks.
`tools/qualify_windows_adoption.py --help` describes the evidence verifier.
Run native commands through `tools/Invoke-OwnedWindowsProcess.ps1` to own and
drain all child processes. Build outside the source tree and retain failed logs.

Both Debug and Release compile and link. PackedPCM, LiveProg and Darwin tests
pass; the intentional packedPCM failure proves checks remain effective in Release.
The external Dragon1.0.1 fixture fails its legacy parameter sweep: it has no
@slider section, and the shared core requires reload for these parameter edits.
This failure is retained. Do not replace the fixture, loosen parameter admission,
or claim that a compiled binary is a qualified application release.

Windows runtime/control adoption remains pending: existing production code still
uses legacy compilation in its audio loop and filename-based reload detection.
Controller protocol/migration, final review, packaging, Drive upload and physical
audio acceptance remain later gates. Installed0.2.0 and live routes are unchanged.
