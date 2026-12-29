# LLVM control-flow and arithmetic adaptations

These files adapt LLVM regression cases from llvmorg-18.1.8 in llvm/llvm-project.
Original paths are relative to llvm/test/Transforms. See ../llvm/LICENSE.TXT for
the Apache-2.0 WITH LLVM-exception license and notices. The scalar C++ tests use
the language intersection shared by advcc, GCC and Clang. Each returns zero or
the source line of the first incorrect observation. Run differential.py with
--suite llvm_opt. The VM code quality checks live in ../../codegen.py.

| File | Upstream test | Coverage and changes |
| --- | --- | --- |
| branch.cpp | SimplifyCFG/branch-fold.ll | Translate test, test2 and common_pred. Check a guarded store, 48/15-bit slices and call counts. Omit unreachable and undef paths. |
| stores.cpp | SimplifyCFG/merge-cond-stores.ll | Sweep condition combinations in test_recursive and both alias cases in test_aliasing2. Add a null destination where all writes are skipped. |
| hoist.cpp | SimplifyCFG/hoist-common-code.ll | Track the number and arguments of calls in a switch. Preserve the no-store case and partial comparison variant. |
| division.cpp | InstCombine/div.ll | Widen unsigned scalar tests to 64 bits. Constrain the small division inputs to eight bits where required. Exercise the last representable quotient and multiplication overflow boundaries. Omit poison and signed overflow. |
| rotate.cpp | InstCombine/rotate.ll | Use 64-bit scalar shifts and all defined nonzero counts. Include constant and reversed operands, compare with a one-bit recurrence and guard against matching distinct values. |
