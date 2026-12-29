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
| map_erase.cpp | libcxx/test/std/containers/associative/map/map.modifiers/erase_iter.pass.cpp | Erase const positions from a map of eight keys. Verify the successor, size and complete remaining order against a compact array model. |
| map_assign.cpp | libcxx/test/std/containers/associative/map/map.modifiers/insert_or_assign.pass.cpp | Use unique_ptr for the move-only mapped object, shorten the initial run of even keys, and check replacements plus three insertion positions. Exclude allocator and hint variants. |
| hash_erase.cpp | libcxx/test/std/containers/unord/unord.map/unord.map.modifiers/erase_key.pass.cpp | Use integer values for a four-key table with duplicates. Repeat each erase and check the remaining keys without assuming bucket order. |
| string_append.cpp | libcxx/test/std/strings/basic.string/string.modifiers/string_append/pointer_size.pass.cpp | Sweep pointer/count lengths, then self-append through three doublings and validate each character. Omit allocator and sanitizer hooks. |
| make_unique.cpp | libcxx/test/std/utilities/smartptr/unique.ptr/unique.ptr.create/make_unique.single.pass.cpp | Replace scalar and string owners through value, default and repeated-character construction. |
| function_ctor.cpp | libcxx/test/std/utilities/function.objects/func.wrap/func.wrap.func/func.wrap.func.con/F.pass.cpp | Count live functors and exercise null functions, ignored results, const member pointers and ref-qualified constructibility. Omit target introspection. |
| deque_front.cpp | libcxx/test/std/containers/sequences/deque/deque.modifiers/push_front.pass.cpp | Vary starting offsets and lengths near the VM block width, then verify distance and order after prepending. |
| deque_erase.cpp | libcxx/test/std/containers/sequences/deque/deque.modifiers/erase_iter_iter.pass.cpp | Select empty, inner, edge and whole ranges on an offset deque, checking the return position and surviving sequence. Exclude exceptions. |
| priority_push.cpp | libcxx/test/std/containers/container.adaptors/priority.queue/priqueue.members/push.pass.cpp | Track the top after each of three pushes and after a pop. |
| rotate_copy.cpp | libcxx/test/std/algorithms/alg.modifying.operations/alg.rotate/rotate_copy.pass.cpp | Sweep all cuts for zero through four inputs with pointer iterators. Check the returned position, contents and adjacent guard. |
| unique_copy.cpp | libcxx/test/std/algorithms/alg.modifying.operations/alg.unique/unique_copy.pass.cpp | Check the output end and adjacent run collapse on an input with repeated values, plus empty and short prefixes. |
| search_n.cpp | libcxx/test/std/algorithms/alg.nonmodifying/alg.search/ranges.search_n.pass.cpp | Use raw and whole ranges for empty patterns and ranges, oversized matches, multiple hits, a custom relation, and a projection. |
| copy_if.cpp | libcxx/test/std/algorithms/alg.modifying.operations/alg.copy/ranges.copy_if.pass.cpp | Check projection and predicate counts, member projection and both end positions. Omit the full iterator and concept matrix. |
| sort_runs.cpp | libcxx/test/std/algorithms/alg.sorting/alg.sort/sort/sort.pass.cpp | Use a fixed permutation with three distinct values. Check the exact expected multiset after sorting, sorting again, reversing and exchanging halves. |
| stable_sort_runs.cpp | libcxx/test/std/algorithms/alg.sorting/alg.sort/stable.sort/stable_sort.pass.cpp | Use 34 values in 17 tied pairs. Test the sorted, reversed, half-exchanged and reverse-then-exchanged patterns with a fixed array. |
| owner_cmp.cpp | libcxx/test/std/utilities/smartptr/unique.ptr/unique.ptr.special/cmp.pass.cpp | Use scalar and array pointers into one buffer, including cv-qualified pointees. Check null ordering and pointer hash agreement. Omit three-way comparison. |
| owner_swap.cpp | libcxx/test/std/utilities/smartptr/unique.ptr/unique.ptr.special/swap.pass.cpp | Use two live entries and stateful deleters. Verify both ownership and deletion state after the swap and after scope exit. |
| string_insert_list.cpp | libcxx/test/std/strings/basic.string/string.modifiers/string_insert/iter_initializer_list.pass.cpp | Insert small and large lists at interior positions. Check returned positions and the shifted suffix. |
| string_insert_range.cpp | libcxx/test/std/strings/basic.string/string.modifiers/string_insert/iter_iter_iter.pass.cpp | Use a raw character source, empty and nonempty inputs, short and long ranges, and beginning, end and interior positions. |
| string_replace_range.cpp | libcxx/test/std/strings/basic.string/string.modifiers/string_replace/iter_iter_pointer_size.pass.cpp | Use a compact matrix of empty, growing and shrinking replacements. Check the returned reference, resulting size and embedded zeros. |

Use compiler/tests/differential.py --suite llvm to compare each case with native implementations. The original LLVM IR tests check a particular rewrite. These translations check values in C++, without assuming a target-specific IR spelling.
