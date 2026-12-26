# Decisions

## P01 â€” Preserve the legacy baseline before rewrite preparation

Date: 26 December 2026. The reviewed implementation was `ffe6ed5` and still
matched GitHub after fetching. The only pending file was the untracked local
v1.4 specification. It was committed unchanged as `8806a06` and pushed to
`origin/main`. That documentation-only successor is the preparation baseline,
identified by local tag `pre-whdfetch-rewrite` and local branch `legacy/tlv`.
The abandoned branch remains intact. Alternative: baseline the older commit and
copy the untracked draft later. Saving the draft first gives it a remote backup
and makes worktree creation include it. Revisit only if another historical
implementation is needed for comparison; do not move these preservation refs.

## P02 â€” Use WHDFetch-database as the rewrite worktree

`C:/Amiga/Programming/WHDFetch` already contains another project, including its
own `.git`, source and instructions. Creating a worktree there would collide
with existing work. Use `C:/Amiga/Programming/WHDFetch-database` on
`rewrite/whdfetch`. Leave the original repository on `main` and the existing
WHDFetch project untouched. No repository rename or move is needed. Revisit the
folder name only after an explicit user decision about the existing project.

## P03 â€” Separate generated outputs from historical evidence

Reviewed all 175 tracked paths under build, output and amiga_tlv_bundle, plus
four generated root paths. Removed objects and executables from this rewrite
branch. Verified assembled assets are identical to their canonical assets_raw
copies. Preserved all reports, CSV results and catalogue snapshots under
`docs/legacy-evidence/`, with original paths and hashes in LEGACY_ARTIFACTS.md.
The baseline and original checkout retain all generated files. Explicit CRLF checkout rules preserve the local DAT bytes while retaining their existing Git-normalised content; evidence snapshots disable text conversion. Alternative:
remove everything or leave generated outputs tracked. Snapshots preserve useful
evidence without mixing them with future builds. Revisit individual fixtures as
new regression cases are derived from the specification, not legacy behaviour.

## P04 â€” Prepare documents before C implementation

The user authorised repository preparation and explicitly deferred C work.
Draft 1.5 retains the v1.4 contracts, Appendix A T01â€“T34 and open format choices,
and adds the handover's memory, documentation, acceptance and milestone detail.
New source directories, build skeleton and executable tests remain deferred;
BUILD_PLAN.md describes the intended boundaries and commands without claiming
that they work. The next implementation session must establish host/68000
builds and the memory API before the parser. Revisit when the user requests C
implementation. Binary layouts and performance claims remain provisional.

## P05 â€” Publication scope

The pending v1.4 backup was pushed to main as authorised. Rewrite preparation
commits, legacy/tlv and pre-whdfetch-rewrite remain local. No merge or remote
rewrite publication has been performed. This follows the handover's separate
publication boundary; publish the prepared branch and preservation refs when
requested. No force-push is needed.
