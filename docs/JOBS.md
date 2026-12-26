# Logging and cooperative jobs

This is a parser-independent foundation. No DAT is read, and no real catalogue,
file writer, validation format or filesystem replacement has been implemented.
The deterministic byte worker in the CLI and independent synthetic test worker
exercise the engine contracts before those components are introduced.

## Ownership and lifecycle

`include/job.h` defines `whdf_job_begin`, `whdf_job_step`, `whdf_job_cancel`,
`whdf_job_summary` and `whdf_job_end`. Begin validates/copies options and allocates
one fixed job state without doing work or calling observers. On failure the
output handle is NULL and cleanup responsibility remains with the caller. On
success the job owns the cleanup obligation. Optional observer/logger descriptors
and contexts are borrowed; observer contexts must remain valid through End and
must not be freed by worker cleanup before terminal delivery.

Each Step calls at most its budget of bounded worker units. Zero budget performs
no worker calls but can process cancellation. A unit must be bounded by the
backend: neither unit counts nor these tests guarantee wall-clock latency for
future blocking I/O, sorting or large loops. There are no background threads.

Workers return MORE, DONE or ERROR. An activation barrier may also return
CANCELLED after a real request. Other worker results produce a protocol error.
Success with warnings is derived from reported warnings. Cleanup runs exactly
once on terminal transition, before the final event, closing only job-owned
resources. The job allocation and copied summary remain until End. End can also
abandon an unfinished job without scheduling more work, frees it and clears the
caller's handle. Repeated End on the cleared handle is harmless. Repeated Step
on a terminal job returns its stored result without work or extra events.

Recursive Step returns ERROR without changing the outer job. End during a
Step/callback returns zero and leaves the handle intact. Progress/status/diagnostic
reports are accepted only from the worker outside observer or activation calls.
Callbacks may request cancellation or copy a summary. Copy before End: summaries
own their name/diagnostic arrays and remain valid after disposal. Do not share
job/observer/logger mutation across threads or reconfigure callbacks mid-call.

## Events, progress and cancellation

The optional observer has an event sink and an independent cancellation query.
Events distinguish status, phase start, progress, warning, error and terminal
result. Each includes the operation, pack, phase, unit, completed/total/known
flags, optional overall estimate, processed/accepted/skipped/groups/variants
counts, warning/error counts and structured diagnostics. Event strings and
summary pointers are borrowed only through callback return; copy what is needed.

Per-phase units and known totals remain stable. Counts/completed values cannot
regress within their scope; an unknown total may become known. Phase changes
allow the phase counter to reset without resetting cumulative counts. Overall
estimates cannot regress/disappear after being made known and must remain below
1000 per mille until activation succeeds. A generic successful job without an
activation has no invented overall 100%. Empty known phases show phase 100%; an
unknown phase retains its busy/count indication. The percentage helper avoids
32-bit multiplication overflow, including near ULONG_MAX.

Cancel sets a flag. Step polls between every work unit and the activation helper
polls again just before its short action, independently of display painting.
The action must itself finish or restore any replacement before returning: this
helper is a control boundary, not an implemented filesystem transaction. Once
activation succeeds, late cancellation cannot report a false CANCELLED result.
A failed action records its platform error and stays ERROR even if cancellation
was requested during it. A worker cannot schedule later units after success.

A failed event sink is disabled; a failed cancellation-query hook is disabled
separately. Logging failure is tracked separately. Observer failures do not change
worker content, warn/error counts or successful activation. Callback code that
blocks indefinitely is outside the engine's guarantee; it must stay bounded too.

## Logging and diagnostics

`include/log.h` provides threshold-filtered structured records and an optional
sink. Logging performs no allocation or core console/file I/O. Sinks own their
formatting and streams; strings are borrowed through return. Sink failure disables
that logger until reinitialisation and increments its failure count. Recursive
writes are rejected. A NULL logger/sink is a supported silent configuration.

Job statuses/phases/diagnostics/terminal events can be logged; routine progress
is left to client display policy. Diagnostics carry stable reason/severity,
operation/pack/phase, affected item, human text and platform error. Job names
have capacity 64, diagnostic item 192 and message 256 bytes including terminator.
Oversize durable text produces TEXT_LIMIT, never silent truncation. Begin errors
are returned in caller storage. Terminal summaries hold the final diagnostic;
warning details are delivered to the event/log sink rather than accumulated in
an unbounded list. Allocation errors cannot require more diagnostic allocations.

## Thin CLI and simulated GUI

```bat
make TARGET=host
build\host\release\catalogue.exe --demo
build\host\release\catalogue.exe --demo --interactive
build\host\release\catalogue.exe --demo --quiet
build\host\release\catalogue.exe --demo --silent
build\host\release\catalogue.exe --demo --warning
build\host\release\catalogue.exe --demo --fail
build\host\release\catalogue.exe --demo --cancel-after 3
```

No arguments prints a bootstrap message. The demo prepares a candidate, generates
16 deterministic bytes, validates them in bounded units and copies them to its
in-memory active result at activation. It does not create files. `--fail` is an
intentional validation failure. Exit codes are success 0, success with warnings
5, cancelled 10 and error/invalid invocation 20.

Default redirected output is plain lines. Interactive mode explicitly uses a
carriage-return line. Routine progress is coalesced by the client to about five
CPU-clock intervals per second; phase/terminal events bypass that throttle.
Quiet suppresses routine output but keeps warnings/errors; silent removes both
routine updates and logging but retains exit status. The cancel-after counter
is read directly from worker state, independently of renderer success/throttling.

The host SIGINT handler only sets a flag. On Amiga the CLI overrides vbcc's
`__chkabort` using its required `__regargs` ABI, collecting SIGBREAKF_CTRL_C into
the same client flag so stdio cannot abort before cleanup. The observer's cancel
query drives the ordinary request path. Tests inject SIGINT or the task's Amiga
break signal without driving the desktop. Native manual keypress behaviour and
the 2 MB 68000 timing target still need their own baseline checks.

The C test suite also drives the same job through a simulated GUI loop, with
throttled paints and cancellation/close between Step calls. It is not a Workbench
window. No observer, quiet logging, warnings, broken sinks, recursive callbacks,
and late cancellation all preserve the same expected output bytes on success.
Full-disk, validation and activation/rename failures are synthetic backend faults:
they establish control/cleanup behaviour, not filesystem interruption recovery.

## Verification

`make test` runs both C suites and CLI subprocess tests for the selected host
mode. `make verify` runs release/profile/debug tests, cross-compiles both suites
and the CLI for the original 68000, preserves memory regression/elision checks,
and writes machine-readable evidence under `build/verification/`. Job tests cover
all work-unit cancellation boundaries, abandoned jobs, terminal immutability,
failed Begin ownership, every allocation in the fixture, observer failures,
progress protocol/overflow, owned diagnostics and exit-code mappings.

Native commands and target results are recorded separately in STATUS.md. The
CPU timer's resolution bounds what the maximum-Step sample can show; a zero-tick
sample is not proof of zero latency or of baseline responsiveness. The parser,
real file activation, real import faults and full-DAT equivalence remain deferred.
