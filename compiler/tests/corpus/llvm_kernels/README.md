# Small kernels from LLVM test-suite

Selected workloads from llvm/llvm-test-suite at commit
3459fcc92182642b087a0c224654e4094fe8cc31, under SingleSource/Benchmarks/Misc.
LICENSE.TXT is the upstream project license. misc-notice preserves the
directory notices, including Tony Jiang's credit for revertBits. These
adaptations cover computation only. They omit platform timing, I/O, host
allocators, target intrinsics and iteration counts intended for throughput
measurements. Each returns zero on success or a small error code.

| Fixture | Reference | Changes and checks |
| --- | --- | --- |
| grid.cpp | mandel.c | Expand complex arithmetic into two doubles. Check escape steps on a centered 8 by 8 dyadic grid using squared magnitude. |
| lowercase.cpp | lowercase.c | Use scalar code points. Test every octet, empty input, in-place conversion and a non-ASCII scalar. |
| matrix.cpp | matmul_f64_4x4.c | Retain the unrolled 4 by 4 product. Compare all outputs to a separate integer loop for distinct output, left alias and right alias. The unoptimized frame exceeds 512 words, so this uses the large-stack fixture profile. |
| reverse.cpp | revertBits.c | Use the 64-bit path. Replace byte shifts with three more swap stages. Test every single-bit input, its complement and a serial reconstruction of mixed words. |

Run compiler/tests/differential.py --suite llvm_kernels with the native
compilers and advcc. The same suite works with --device-suites llvm_kernels
and --device-batch in tools/test-advcc-targets.py.
