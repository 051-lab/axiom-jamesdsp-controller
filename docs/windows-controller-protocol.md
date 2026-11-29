# Windows controller protocol checkpoint

Task4 is in progress. Native processing and the WinForms controller now exchange
schema1 JSON-line events prefixed `[JDSP] `. A liveprog result owns its processor
session, PID, request ID, event sequence, generation, path, exact source SHA256,
active program identity, original diagnostic/line/section and parameter outcomes.
Queue acceptance is distinct from publication; source publication is distinct
from successful live parameter edits. Missing reads have unknown source hash and
retain the active program identity.

The controller generates a new request ID only after an atomic settings-file
commit. Failed replacement preserves previous bytes and does not fall back to
in-place truncation. The UI reader captures its processor instance and session;
old process callbacks, old requests and out-of-order results cannot update the
current status. Legacy logs do not imply application. Restart clears results.
Malformed/duplicate JSON fields and unsupported schema/states/hashes are rejected.

Native BUSY retries emit a later terminal result. Script output uses a different
kind with JSON-escaped text; embedded newlines/control-like text cannot create
extra control events. Stderr is displayed without treating it as protocol or
health data. Native compile diagnostics are copied, not reconstructed from logs.

Qualification currently covers13 native cases plus4 isolated failure cases per
mode,21 managed cases per mode (including actual native-to-managed fixtures),
and both WinForms builds. The product UI itself has not been launched against
live audio in this checkpoint. Prior failure logs and intermediate builds remain.

Managed integration tests require `JDSP_NATIVE_PROTOCOL_FIXTURE` pointing to the
`native-protocol-events.jsonl` produced by native `controller_protocol` CTest.
Run native tests first using the validated Windows Job supervisor. For a
managed-only unit run, filter `Category!=NativeProtocolIntegration` and record
cross-language execution as unexecuted. The GitHub workflow wires the fixture
and recursive submodule checkout; remote CI has not been executed or certified.
Qualified core commits remain local until coordinated promotion.

Remaining Task4 gates: suspended Job ownership of the actual GUI-launched
processor and descendants; bounded UI log delivery; health stdout moved off
WASAPI and coordinated with protocol output; data/path migration and installer
compatibility from0.2.0. Current Start/Stop code still has legacy global process
termination behavior. Existing migration can silently skip/fail and retains
absolute legacy data paths. These are open work, not qualified behavior.
Task5 final review, package/archive, and physical audio acceptance follow.
Installed applications, data and routing remain unchanged by this checkpoint.
