# WHDFetch V2 Workbench test

Run one of these from the repository root with vbcc and GNU Make on PATH.

```
make TARGET=amiga gui-demo
make TARGET=amiga MEMDEBUG=1 gui-demo
make TARGET=amiga MEMPROFILE=1 gui-demo
```

Copy WHDFetchDemo from build/amiga/release, debug or profile into a drawer
with the existing Games.v2.cat, GamesBeta.v2.cat, Demos.v2.cat,
DemosBeta.v2.cat and Magazines.v2.cat files. Only the chosen file is needed.
The local build/e1i directory contains examples on the development PC.

On Workbench 3 use Window > Show > All Files and double-click the tool,
or run WHDFetchDemo from Shell. Use a 640x200 or larger standard Workbench
screen and a 32768-byte stack. The program requests this stack from vbcc.

Load opens Games. Cycling the pack loads the new choice immediately.
Choose a mode and press Return in Title or click Search. Clear browses
the whole pack. Show reruns the current query with the new display limit.
Select a row and use < and > to inspect archives in stored order. The
bottom string field allows sideways cursor movement for long names.
Edits there cannot change the catalogue. Version ID, language mask and
hardware ID are reader values. The filename retains its original tags.

Load includes opening the session. List includes fetching, decoding and
attaching the rows. The clock resolves 20 ms, so short operations can
read zero. Operations are synchronous. Allow time for validation and All.
Tracked builds show live requested project bytes excluding OS gadgets,
stack, runtime and allocator overhead. A nonzero live block count at
shutdown returns 20. On memory pressure choose a smaller limit and retry.
