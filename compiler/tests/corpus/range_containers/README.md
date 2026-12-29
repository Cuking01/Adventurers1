# Container ranges

The following cases are adapted from [LLVM 18.1.8](https://github.com/llvm/llvm-project/tree/llvmorg-18.1.8/libcxx/test/std). The license and original notices are in compiler/tests/corpus/llvm/LICENSE.TXT and compiler/tests/corpus/llvm/libcxx-notice.

| File | Source in llvmorg-18.1.8 | Adaptation |
|---|---|---|
| append.cpp | libcxx/test/std/containers/sequences/vector/vector.modifiers/append_range.pass.cpp | Exercise growth, spare capacity and a move-iterator source. Omit allocator and exception tests. |
| insert.cpp | libcxx/test/std/containers/sequences/vector/vector.modifiers/insert_range.pass.cpp | Check returned positions, insertion with and without growth, and empty input. |
| prepend.cpp | libcxx/test/std/containers/sequences/deque/deque.modifiers/prepend_range.pass.cpp | Use an array and filtered view, and check a reference to an existing element. |
| to.cpp | libcxx/test/std/ranges/range.utility/range.utility.conv/to_std_containers.pass.cpp | Convert between sequences, character storage, ordered and hashed keys and a stack. Check the element contents instead of allocator state. |

These and the independent cases use the C++23 APIs when the standard library advertises the relevant feature. On older native libraries the reference path uses ordinary iterators or loops for the same operation. Both advcc and native runs with the script headers exercise the new APIs. Tests for operations unique to the VM are marked separately.
