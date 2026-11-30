# Windows controller integration

Task4 local integration checks are complete; Task5 release qualification is open. Native processing and the WinForms controller now exchange
schema1 JSON-line events prefixed `[JDSP] `. A liveprog result owns its processor
session, PID, request ID, event sequence, generation, path, exact source SHA256,
active program identity, original diagnostic/line/section and parameter outcomes.
Queue acceptance is distinct from publication; source publication is distinct
from successful live parameter edits. Missing reads have unknown source hash and
retain the active program identity.

The UI expects a new request ID only after an atomic settings-file
commit; the bounded reader inbox is prepared before commit to admit fast results. Failed replacement preserves previous bytes and does not fall back to
in-place truncation. The UI reader captures its processor instance and session;
old process callbacks, old requests and out-of-order results cannot update the
current status. Legacy logs do not imply application. Restart clears results.
Malformed/duplicate JSON fields and unsupported schema/states/hashes are rejected.

Native BUSY retries emit a later terminal result. Script output uses a different
kind with JSON-escaped text; embedded newlines/control-like text cannot create
extra control events. Stderr is displayed without treating it as protocol or
health data. Native compile diagnostics are copied, not reconstructed from logs.

Latest checks:43 managed cases per mode and both WinForms builds pass with zero
warnings/errors. Native14 ordinary cases per mode and strict boundary checks are
retained from the Nov28 unchanged native source snapshot. Earlier isolated failure
and core sanitizer checks remain historical evidence, not reruns for migration.
The product UI has not been launched against live audio. Prior failures remain.

Managed integration tests require `JDSP_NATIVE_PROTOCOL_FIXTURE` pointing to the
`native-protocol-events.jsonl` produced by native `controller_protocol` CTest.
Run native tests first using the validated Windows Job supervisor. For a
managed-only unit run, filter `Category!=NativeProtocolIntegration` and record
cross-language execution as unexecuted. The GitHub workflow wires the fixture
and recursive submodule checkout; remote CI has not been executed or certified.
Qualified core commits remain local until coordinated promotion.

The processor now starts suspended, joins a kill-on-close Windows Job, and only
then resumes after session/readers are registered. Its explicit handle list
contains only stdin/stdout/stderr. Root exit drains descendants independently of
the UI. Automatic start, shutdown and route recovery stop this owned job; an
unrelated running console blocks startup. The explicit Stop All button retains
its deliberate global action. Cleanup failure blocks restart and is reported.

The ownership checkpoint adds six managed integration cases (27 total): admission
before execution, stdout/stderr/exit, stop and root-exit descendant cleanup,
missing executable, disposal while suspended, and callback failure while draining.
Set `JDSP_PROCESS_PROBE_EXE` to the built synthetic ProcessProbe.exe as well as
the native protocol fixture. Probe binaries are test tools, not app packages.
For unit-only runs exclude both NativeProtocolIntegration and
NativeProcessIntegration categories. Remote CI wiring is unexecuted.

The UI now drains a per-session bounded inbox every100ms instead of scheduling
one callback per output line. It retains128 display records of at most4096
characters each; the visible log is capped at131072 characters. Validated results
are coalesced separately after session/PID/request/sequence validation, and latest
health/capture/render formats have separate slots. Stderr cannot supply status
or health. Superseded inboxes are unreachable from the current UI session.

Pipe reading has a65536-character record limit. An oversized record is discarded
in full (including through its newline), counted and reported; truncated prefixes
are never parsed as protocol. Request admission on the inbox precedes atomic
settings replacement so a fast native response cannot be lost; failed replacement
restores the previous expected request. UI publication still follows successful
file replacement. Output-flood and oversized-record regressions cover these bounds.

The audio loop now hands a fixed POD health snapshot to a one-attempt atomic-flag
mailbox. It neither waits nor formats/writes/notifies from this handoff. Contended
updates may be skipped; pending snapshots coalesce to the latest accepted value.
The control worker formats health alongside protocol output and drains pending
health on shutdown. Main-thread startup output precedes worker construction;
shutdown output follows its join. Console Ctrl+C only signals shutdown.
Mailbox coherence/format tests and actual worker output checks run without audio.

Legacy migration copies LocalAppData/Axiom/JamesDSPController into a sibling
stage for LocalAppData/JamesDSP/Controller, rebases whole internal absolute paths
in INI and JSON values/keys, and publishes by directory rename. External paths,
relative paths, unknown JSON data and original legacy bytes are preserved. The
rebased legacy INI also seeds jamesdsp-controller.ini in the stage. An existing
destination is used without merging; its choice is logged. Explicit data roots
and development layouts bypass default migration.

Locked/unreadable data, invalid JSON, rebased-key collisions and reparse points
abort migration, remove staging when possible, and surface an error before the
UI can seed fresh settings or start processing. No source tree is modified.
Tests use synthetic temporary folders, including a junction, never installed data.
Installer source retains the0.2 AppId, explicitly reuses the prior install folder,
checks both instance mutexes, and deletes only enumerated obsolete binaries and
shortcuts. The legacy app-local INI is excluded from cleanup. Contract tests use
the actual installer source and a fixture from0.2 commit5811a31. Inno semantics:
https://jrsoftware.org/inno-setup/documentation/topic_setup_appmutex.htm
https://jrsoftware.org/inno-setup/documentation/topic_setup_usepreviousappdir.htm

Installer compilation/execution, final branch review, package/source identity,
archive receipts and physical audio acceptance remain Task5 gates. No installer
was run and no installed applications, user data or routing were changed here.
