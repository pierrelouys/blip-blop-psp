# PSP memory diagnostics and briefing-load fix

`bb-diagnostics.log` is truncated at process startup. Ordinary snapshots report
newlib/libc allocator statistics. The detailed user-partition probe runs only
at startup, after the briefing image is released, and on a P8I surface-allocation
failure.

The detailed snapshot reports:

- `user_partition_allocatable_probe`: sum of successful temporary allocations
  from `PSP_MEMORY_PARTITION_USER`, trying power-of-two request sizes down to
  4 KiB. Temporary blocks are released before the call returns. This is an
  allocation-based measurement, not a passive counter; tiny regions below the
  4 KiB request granularity are not included. `user_probe_truncated=1` means
  the fixed diagnostic UID table filled before the probe was complete.
- `user_partition_largest_probe`: largest single user-partition request found
  by a binary search at 4 KiB resolution. This is direct evidence of the largest
  request accepted by the PSP partition allocator, not a libc `malloc` limit.
- `userland_free_allocatable_estimate`: the user-partition probe total plus
  `mallinfo().fordblks`, which is free space inside the already-managed libc
  heap. They are reported separately as well; the sum is an estimate because
  the partition probe has 4 KiB granularity.
- `libc_total_managed`, `libc_used`, `libc_heap_free_chunks`, and
  `libc_top_free_chunk`: newlib `mallinfo()` fields for the libc heap. The top
  free chunk is not the same thing as the largest arbitrary free chunk.

The probe uses `sceKernelAllocPartitionMemory()` and
`sceKernelFreePartitionMemory()` against the user partition. It does not call
`pspSdkTotalFreeUserMemSize()` and does not disable interrupts, but it temporarily
reserves available user-partition blocks while measuring; it is deliberately
run only at the listed checkpoints, not per image.

## Briefing lifetime fix

`showBriefing()` blits the briefing into the persistent `backSurface`, calls
`DDFlip()`, then clears the decoded `pbk_briefing` image bank before level asset
loading begins. The prompt after loading is drawn over the already-rendered
back buffer, rather than dereferencing the released picture. This releases the
briefing's decoded source surface before the first level background allocation.
