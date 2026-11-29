# Performance work — 2026-11-18

This measurement covers the checked internal-memory adapter and a synthetic six-weapon `ItemPropertyManager` scan. It does not measure CS2 FPS, GPU cost, native material rebuilds, or a remote match. The two source versions ran on the same host in separate nine-round runs after one warmup; the median is reported. Timing variation remains possible.

## Before and after

| Case | Operations | Original median | Optimized median | Change |
|---|---:|---:|---:|---:|
| Same region, uncached | 100,000 reads | 41,384.3 us | 41,488.6 us | +0.3% (noise) |
| Same region, guarded cache | 100,000 reads | 971.7 us | 970.8 us | -0.1% (noise) |
| 16 regions, 16 consecutive fields per region | 100,000 reads | 1,750.8 us | 1,143.3 us | -34.7% |
| 32 regions, grouped fields | 100,000 reads | 2,637.0 us | 1,206.5 us | -54.2% |
| 48 regions, grouped fields | 100,000 reads | 17,127.2 us | 1,266.0 us | -92.6% |
| Six unchanged weapons, synthetic scans | 10,000 scans | 42,509.9 us | 40,037.3 us | -5.8% |
| Six changed weapons, synthetic scans | 10,000 scans | 48,272.8 us | 43,514.1 us | -9.9% |

The original 32-entry cache never added regions after filling. The 48-region case therefore made 33,312 VirtualQuery calls per 100,000 reads. The optimized bounded 64-entry cache uses a most-recent-region fast path and replaces old entries when full: the same 48-region case makes 48 queries. A separate 96-region overflow case makes 6,250 queries for 100,000 grouped reads, confirming it keeps learning instead of querying every field in newly visited regions.

All page checks, full-range validation, guard/no-access rejection, and SEH-protected copies remain in place. The cache is cleared at every scan boundary. No entity ownership, handle serial, build, session, or update-phase validation was changed. The cache consumes roughly another 1.5 KiB per participating thread, with no scan-time allocation.

## Verification

- Targeted Release `memory_benchmark` and `core_tests` built successfully.
- `core_tests` passed, including a new 96-region overflow regression. It also checks that an overflow region changed to read-only is readable but not writable in the next scan.
- Existing partial-write rollback, readback, page boundary, guard-page, schema, serial, and lifecycle checks passed.
- `tools/benchmark_runtime.ps1` parsed successfully. No game was started or controlled by the performance agent; runtime sampling remains to be performed on a loaded session.

## Reproduce

```powershell
cmake --build build-remote --config Release --target memory_benchmark core_tests -- /m:1 /nr:false
.\build-remote\bin\Release\memory_benchmark.exe
.\build-remote\bin\Release\core_tests.exe
```

To sample a session already loaded by the user or coordinating agent:

```powershell
.\tools\benchmark_runtime.ps1 -DurationSeconds 30 -OutputCsv .\runtime-menu.csv
```

Repeat comparable menu-hidden, menu-visible, and active-map scenarios. The sampler only invokes the existing status command and reads process counters. It reports sampled scan CPU time, process CPU, memory, and refresh/caching counter changes. Its sampled p95 is not a per-frame or per-scan distribution, and reported lifetime maxima may predate the capture. CPU core percent uses 100% for one logical core. Use a separate controlled frame-time capture for any FPS/GPU claim.
