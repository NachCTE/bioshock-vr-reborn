# 2026-07-29 - crash dumps carry heap-adjacent memory, and the crash log carries registers

**2026-07-29 (session 23): crash dumps carry heap-adjacent memory, and the crash log
carries registers.** `MiniDumpNormal` gave stacks and a module list only - enough to
see THAT a worker thread jumped into game heap, not enough to see what smashed the
slot. Now `MiniDumpWithIndirectlyReferencedMemory | MiniDumpWithDataSegs |
MiniDumpWithProcessThreadData | MiniDumpWithHandleData | MiniDumpWithThreadInfo |
MiniDumpWithUnloadedModules`, plus a re-entrancy guard (a fault inside
`MiniDumpWriteDump` used to recurse), the integer registers, a symbolized
return-address chain, and an explicit read/write/DEP-execute classification of the
access violation. `BVR_FULLDUMP=1` escalates to full memory when asking a reporter
for one. Cost accepted: dumps grow from ~150 KB to a few MB.
