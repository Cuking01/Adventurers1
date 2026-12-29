# LLVM project regression adaptations

These C++ cases use the [llvmorg-18.1.8](https://github.com/llvm/llvm-project/tree/llvmorg-18.1.8) release. The original projects use Apache-2.0 WITH LLVM-exception. The notices here come from llvm/LICENSE.TXT, clang/LICENSE.TXT and libcxx/LICENSE.TXT at that tag. The files retain the upstream attribution and identify adaptations. All cases return zero on success or the failing source line.

| Case | Original path under llvm-project | Adaptation |
| --- | --- | --- |
| bitfield.cpp | clang/test/SemaCXX/bitfield.cpp | Use C++ decltype and is_same_v to check the type of promoted fields and mutation results. Exclude GNU typeof. Clang 18 and advcc preserve unsigned after unary + on the postfix result. GCC 13.3 instead gives int for this pair, so its branch checks that both promotions agree and the unpromoted result still has the declared type. |
| countr_zero.cpp | libcxx/test/std/numerics/bit/bitops.count/countr_zero.pass.cpp | Keep the 64-bit instantiation, test zero and powers of two at run time and in constant expressions. |
| rotl.cpp | libcxx/test/std/numerics/bit/bitops.rot/rotl.pass.cpp | Test a single cleared bit, both count signs and wrapping, with a 64-bit unsigned value. |
| push_back.cpp | libcxx/test/std/containers/sequences/vector/vector.modifiers/push_back.pass.cpp | Check sizes, values, contiguity and aliasing across growth. Exclude allocator variants, libc++ ASan internals and constexpr allocation. |
| add.cpp | llvm/test/Transforms/InstCombine/add.ll | Translate the signed/unsigned extension of i1 into 0/1 and 0/−1, checking independent inputs as well as a shared comparison. |
| and_or.cpp | llvm/test/Transforms/InstCombine/and-or.ll | Translate commuted complementary masks and a deliberate non-complement to scalar unsigned C++. |

Use compiler/tests/differential.py --suite llvm to compare each case with native implementations. The original LLVM IR tests check a particular rewrite. These translations check values in C++, without assuming a target-specific IR spelling.
