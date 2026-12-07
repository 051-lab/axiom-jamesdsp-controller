# JamesDSP Controller for Windows

A Windows controller and WASAPI host for JamesDSP. LiveProg is script-driven:
select an EEL2 file and the controller builds its parameter UI from the script's
metadata instead of assuming a particular Axiom program.

## Current capabilities

- Loads arbitrary LiveProg EEL2 scripts containing `@sample` and any optional
  combination of `@init`, `@slider`, and `@block`.
- Reads RJDSP-style metadata declarations and creates range
  slider/numeric controls or option-list controls dynamically.
- Sends parameter changes through `LiveProgSetVariable`; it never rewrites the
  selected EEL source file.
- Remembers parameter values separately for each script.
- Preserves legacy Axiom profiles, settings, and environment overrides.
- Includes the optional Darwin filter module: validated filter packages,
  256-tap Q31 normalization, optional harmonic processing, automatic headroom,
  and a dedicated secondary JamesDSP engine with a short transition between
  filters.
- Manages WASAPI routing, profiles, host effects, diagnostics, startup, and
  processor recovery.

Fresh installations start with LiveProg and Darwin disabled and no file
selected. The bundled Axiom script remains available as an optional
compatibility/example program.

## Run from source

Build the native processor:

```bat
build_axiom_console.bat
```

Run the WinForms controller:

```bat
run_axiom_controller.bat
```

The source directory and legacy script names retain their existing names to
avoid breaking development workflows. User-facing binaries are
`JamesDSPController.exe` and `JamesDSPConsole.exe`.

## LiveProg metadata

The controller recognizes RJDSP-style declarations such as:

```eel
// @section Dynamics
// @slider gain "Input gain (dB)" -12 12 0.5 0
// @slider mode "Mode" 0 2 1 0 "Clean|Warm|Dense"

@slider
input_gain = gain;

@sample
spl0 *= 10^(input_gain / 20);
spl1 *= 10^(input_gain / 20);
```

Rules enforced by the parser:

- parameter identifiers must be valid EEL identifiers;
- ranges must be finite and have a positive step;
- defaults must be inside the declared range;
- option lists use zero-based, unit-step indexes whose range exactly matches
  the option count;
- a literal assignment can provide the initial value when the declaration
  omits one.

Unsupported or malformed declarations are skipped and reported in the
LiveProg tab. Selecting a bad script does not alter its source.

## Darwin filter packages

The Darwin tab accepts `.zip` or `.darwin` packages containing:

- `filter.json` with a non-empty `list`;
- one or more root-level `.flt` files named by the manifest;
- exactly 256 little-endian signed Q31 coefficients per filter.

The package reader rejects path traversal, duplicate entries, invalid sizes,
unsafe normalization, and non-finite output. The selected filter is exported
as a private float WAV under the controller runtime directory. The native host
loads it into a dedicated JamesDSP engine; the ordinary convolver, tube,
limiter, and post-gain stages are not duplicated while Darwin owns the output.
If a replacement is invalid, the last working Darwin filter remains active.

## Runtime paths and migration

Packaged builds store mutable data under:

```text
%LOCALAPPDATA%\JamesDSP\Controller
```

On first use, an existing
`%LOCALAPPDATA%\Axiom\JamesDSPController` directory is copied forward when the
new location does not yet exist. Legacy profile `AxiomValues` are promoted to
LiveProg parameters.

Preferred development overrides:

- `JAMESDSP_HARNESS_ROOT`
- `JAMESDSP_DATA_ROOT`
- `JAMESDSP_CONSOLE_EXE`
- `JAMESDSP_BUNDLED_EEL`

The legacy `AXIOM_*` equivalents remain accepted.

## Package and installer

Create a self-contained package and optional zip:

```bat
publish_axiom_app.bat -Zip
```

Outputs:

```text
dist\JamesDSPController-win-x64\
dist\JamesDSPController-win-x64.zip
```

Create the installer:

```bat
build_installer.bat
```

The installer upgrades the existing product in place, installs under
`Program Files\JamesDSP Controller`, and preserves Local AppData on uninstall.
An upgrade can retain the prior Program Files directory chosen by the existing
installation; validation scripts detect either location.
Release signing remains a separate step documented in
[`SIGNING.md`](SIGNING.md).

## Verification

Managed parser/package tests (run native tests first to generate the protocol fixture; execute native commands through `tools/Invoke-OwnedWindowsProcess.ps1`):

```bat
dotnet build tests\ProcessProbe\ProcessProbe.csproj -c Release --artifacts-path ..\process-probe-artifacts
set JDSP_PROCESS_PROBE_EXE=%CD%\..\process-probe-artifacts\bin\ProcessProbe\release\ProcessProbe.exe
set JDSP_NATIVE_PROTOCOL_FIXTURE=%CD%\..\build-axiom-console\native-protocol-events.jsonl
dotnet test AxiomJamesDSPController.Tests\AxiomJamesDSPController.Tests.csproj -c Release
```

Native build and tests:

```bat
build_axiom_console.bat
ctest --test-dir ..\build-axiom-console --output-on-failure -C Release
```

Windows package smoke tests:

```bat
tests\run_smoke_tests.bat
```

Long-running routing and recovery checks are described in
[`SOAK-TESTING.md`](SOAK-TESTING.md).

## Audio route

The intended system-wide route is:

```text
Windows applications
  -> virtual playback endpoint (normally VB-CABLE)
  -> JamesDSPConsole WASAPI loopback capture
  -> JamesDSP processing
  -> selected physical listening device
```

The capture and output endpoints must be different. VB-CABLE is external and
is not redistributed with this project.


## Upgrade data compatibility

The0.2 Local AppData tree is copied through a sibling staging directory into
`LocalAppData\JamesDSP\Controller`. Whole internal absolute paths in INI/JSON
(including saved parameter dictionary keys) point to the copied files; external
paths remain unchanged. The original tree is preserved. The copied legacy INI
seeds `jamesdsp-controller.ini` before the new tree becomes visible.

An existing destination is authoritative and is never merged or overwritten.
Migration failure stops startup with an error instead of creating fresh settings.
Linked folders/files, invalid JSON and colliding rebased keys are rejected.
Explicit `JAMESDSP_DATA_ROOT`/`AXIOM_DATA_ROOT` and development layouts bypass the
default migration. Installer cleanup retains the old app-local INI. Local temp-data
and installer-source tests do not certify an executed upgrade or live audio.

### Keep a studio listening route

In Routing, select **Keep selected route**, choose VB-CABLE as the source, and
select your audio interface or DAC as the processed output. If a saved endpoint
disconnects, the selection waits for that endpoint to return. Choose another
device explicitly if you want to switch. Loading an effects profile keeps the
selected route. Stop and start the processor after changing a running route.

With this option selected, use **Set Windows Source Default** only when you
want to change the Windows default. You can also direct individual playback
apps to VB-CABLE from Windows. Keep FL Studio on the interface's native ASIO
driver for direct recording and monitoring. The controller's processed path
uses shared Windows playback. Pair this controller build with its matching
processor, which accepts endpoint IDs at launch.
