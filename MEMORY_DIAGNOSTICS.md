# PSP memory diagnostics and briefing image lifetime

`bb-diagnostics.log` is truncated at startup. The snapshots use newlib `mallinfo()`
plus the existing per-image and decoded-surface byte counters.

## Why the partition probe was removed

The previous implementation attempted to measure all free user-partition memory by
allocating blocks until the partition was nearly exhausted. That is an active
starvation test, not passive instrumentation. It ran while SDL/audio and other game
threads were alive, including after a surface-allocation failure. It has been removed.

The current log explicitly reports `user_partition_total=NOT_PASSIVELY_AVAILABLE`
and `user_partition_largest=NOT_PASSIVELY_AVAILABLE`: an ordinary user-mode process
cannot obtain these user-partition totals through `mallinfo()`. The log does not label
kernel-partition free memory as user RAM. The `libc_*` fields describe newlib's heap
only; per-image diagnostics describe known SDL pixel-buffer allocation sizes.

## Briefing image lifetime

`showBriefing()` copies the decoded briefing image to the persistent `backSurface`,
flips that frame, then releases the decoded `pbk_briefing` image bank before the first
level's graphics are loaded. The post-loading prompt is drawn over the retained back
buffer instead of dereferencing the released image.


## Passive PSP-1000 user-memory map measurement

The PSP build imports `sceKernelQueryMemoryInfo` from `SysMemUserForUser`. At selected checkpoints it scans page starts in the PSP-1000 user address range `0x08800000..0x0A000000` (24 MiB), without allocating test buffers or disabling interrupts. Addresses for which no SysMem block is reported are counted as unallocated at 4 KiB resolution. Query failures are counted as unknown, never as free. The logger adds this byte count to `mallinfo().fordblks` so the log includes both unallocated partition address space and free chunks inside newlib's heap. It separately logs the largest consecutive unallocated run and newlib's top free chunk.

This is passive but page-resolution: small allocations that fall entirely between sampled page starts and sub-page edges can affect accuracy. The combined value is therefore labelled `user_free_total_estimate`, not an exact kernel allocator counter. This is intended for the PSP-1000's 24 MiB user range and does not attempt to count the PSP-2000 extra-memory extension. Per-image samples report libc stats only; full address-map scans run at initialization, picture-bank, post-briefing, allocation-failure, and gameplay checkpoints to avoid thousands of syscalls for every decoded image.
