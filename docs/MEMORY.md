# Memory interface and tests

`include/memory.h` is the project heap interface; `src/core/memory.c` is its
only runtime heap backend. The direct allocator benchmark is the documented
exception. `make source-check` detects bare runtime allocator identifiers in
other project C/header files, including function-address use. OS resources must
still be paired with their OS release functions. The manager is single-threaded.

## Common ownership contract

- `whdf_malloc`, `whdf_calloc` and `whdf_strdup` return caller-owned storage.
  Release it with `whdf_free`. A non-zero failed allocation returns NULL.
- A zero-byte malloc/calloc returns NULL without making an allocation.
  `whdf_realloc(NULL, n)` allocates; `whdf_realloc(p, 0)` frees and returns NULL.
  Freeing NULL is harmless in every configuration.
- Failed non-zero realloc leaves the original block and contents intact.
  On success use the returned pointer; previous borrowed pointers are invalid.
- Multiplication and tracked-prefix additions are checked before allocation.
  `whdf_strdup(NULL)` returns NULL; an empty string still owns a one-byte copy.
- The native Amiga backend rejects runtime requests above `LONG_MAX / 2`
  (1 GiB minus one), with tracking prefixes deducted in tracked modes. This
  defensive headroom prevents near-address-space requests reaching the legacy
  pool allocator. It is a per-allocation backend bound, not a catalogue format
  limit. Host runtime limits are unchanged.
- Prefixes use a scalar-alignment union. Whole prefixes preserve runtime malloc
  alignment for supported C99 scalar types on GCC and vbcc. Do not request
  compiler-specific over-aligned types through this interface.

Callers handle allocation failure. The allocator cannot know which caches or
packs are optional. Future operations must release optional resources, retry
once, then unwind and explain the essential shortfall as the spec requires.
This foundation does not implement caches, catalogue recovery or Amiga RAM
queries. Debug statistics include the last failed requested size.

## Build modes

| Mode | Allocation cost and available evidence |
|---|---|
| Default release | Plain runtime storage. Thin wrappers retain zero-size, overflow and portable string-copy handling; no tracking prefix, counters, registry, guards, strings or diagnostic API. |
| `MEMPROFILE=1` | One aligned size prefix per block. Counts successful allocations, releases, resizes and failures, current/peak requested bytes, largest request and current/peak bookkeeping bytes. Uses runtime realloc. |
| `MEMDEBUG=1` | Live registry embedded in aligned prefixes; file, line, ID and optional owner; front/back byte guards, checkpoints, budgets and fault injection. Deliberately moves successful non-zero resizes to expose stale pointers. |

The modes are mutually exclusive at both Make and header level. Separate output
directories prevent mode/platform object reuse. Requested bytes exclude runtime
allocator overhead, stack and OS resources. Bookkeeping counts prefixes and
guards only. Debug resize temporarily holds old and new storage; that transient
diagnostic copy is not represented in live requested-byte or bookkeeping peaks.
Use profiling/release measurements for memory and speed decisions. This session's
host per-block bookkeeping was 16 bytes in profile and 72 bytes in debug;
Amiga values must be read from the native profiling run, not inferred from these.

## Debug diagnostics and controls

`whdf_malloc_owned(n, "static-owner")` labels a block. Labels and source strings
are borrowed and must outlive the block. They are erased outside debug builds.
An unlabelled realloc retains the original owner; source attribution records the
successful resize site. IDs survive resize and are never reused, even after a
statistics reset.

`whdf_mem_check()` checks live guards. `whdf_mem_report(stream)` lists outstanding
IDs, sizes, sources and owners, returning the live-block count. NULL stream uses
stderr. Neither operation allocates through the tracked API; libc may maintain
its own untracked I/O buffers. Callers must check errors/live blocks and choose
the exit status. Guard corruption is reported on explicit check, resize and free;
corrupt resize fails without replacing the block, and free still releases it.
Repeated checks of unrepaired corruption report it again.

Free and resize locate a pointer in the live registry before reading metadata.
Unknown pointers and detectable double frees produce errors without dereferencing
the supplied pointer. Address reuse can make a stale pointer indistinguishable
from a new allocation; the manager cannot prove that case. Severe writes beyond
the guards into registry metadata are outside its detection guarantee.

`whdf_mem_snapshot(entries, capacity)` fills caller-owned identity/size entries
and returns the number required. Supply complete storage before using
`whdf_mem_matches(entries, count)`. Comparison checks exact IDs and sizes, rejects
duplicated entries, and catches equal-byte replacement allocations. It does not
allocate. Statistics reset is refused while blocks remain live and never resets
ID generation.

`whdf_mem_fail_after(n, persistent)` fails after n eligible allocation attempts.
A one-shot failure disables itself; persistent exhaustion continues until cleared.
Zero-size requests, invalid sizes and budget rejections do not consume the
countdown. `whdf_mem_set_budget(bytes)` limits final live requested bytes, including
retained allocations. Resize checks the final size, not the temporary debug copy.
Clear each control explicitly, or reset statistics after releasing all blocks.

## Repeatable checks

`make verify` runs all host configurations, eight isolated debug negatives,
source checks, fixture hashes, mixed-mode rejection, release-object symbol/string
checks, a 68000 linker map and all-mode cross-compilation. GCC warnings are errors.
Results and build logs live under `build/verification/`; release evidence lives
under `build/host/release/` and `build/amiga/release/`.

The shared C suite covers alignment, odd sizes, zeroing, string copying, overflow,
resize growth/shrink/movement/failure, counters, ownership snapshots, exact budget
boundaries, each allocation failure in a synthetic multi-resource job, one-shot
versus persistent exhaustion, caller-owned retry and cleanup. It stresses 10,000
allocation cycles and 1,000 synthetic job cancellations. Those are not search or
profile tests: real 10,000-search/1,000-profile-change checks remain deferred until
those modules exist. Negative scenarios test leaks, both guards, guard detection
at free/resize, unknown free/resize and a double free; the host runner requires
exit 20 plus the correct diagnostic, so a detector silently doing nothing fails.

On Amiga, copy one isolated mode's `catalogue`, `memory_test`, `memory_bench` and
`memory_direct` binaries to a suitable test directory. Use a 32768-byte stack for
the suite, run `memory_test`, then run debug cases individually, for example
`memory_test --negative back`. A negative test's return code 20 is intentional.
The allocator uses the selected vbcc C runtime's ordinary application heap and
does not request Chip-only memory. Native behaviour and alignment are still to be
verified on the actual baseline and expanded machines.

`make TARGET=host benchmark` compares 200,000 allocation/free iterations through
the API and direct runtime, checking identical checksums over seven runs. CPU time
has millisecond resolution here and the direct version uses volatile function
pointers to prevent dead-allocation elimination; small timing differences are
not a strict wrapper-overhead measurement. Executable-size differences also
include the other API functions linked from memory.o. Do not extrapolate Windows
results to the Amiga or claim runtime allocator overhead has disappeared.

## Native extreme-size regression

During this session the original release memory suite coincided with a restart
of the registered Amiga target. Its cause is unconfirmed. The old release API
could forward `(size_t)-1` resize requests directly to the native runtime.
A defensive native backend bound now rejects such requests (also calloc,
strdup and tracked-prefix paths) before the pool allocator can perform its own
size/header arithmetic. Three explicit maximum-size regressions were added.
The guarded memory suite and eight negative detectors subsequently passed on
the reported 68040 target. This does not establish the restart's root cause or
validate the minimum 2 MB 68000 profile. See STATUS.md for the native record.
