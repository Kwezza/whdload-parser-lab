# Legacy evidence snapshots

These reports and catalogue files were copied byte for byte from the legacy
baseline during repository preparation. See [the inventory](../LEGACY_ARTIFACTS.md)
for original paths and hashes. They preserve comparisons and possible regression
inputs, including known incorrect legacy behaviour. They are not generated
outputs of WHDFetch and must not define expected rewrite behaviour without
checking the current specification. Do not overwrite these snapshots during builds.

The legacy source, Makefile, scripts, definitions and profiles remain available
in this worktree as references. Their commands describe the legacy TLV engine.
New build rules and C implementation have not been started.
