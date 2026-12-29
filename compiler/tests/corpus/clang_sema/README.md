# Clang semantic regression cases

These programs adapt LLVM's Clang tests at https://github.com/llvm/llvm-project/tree/llvmorg-18.1.8/clang/test/SemaCXX (Apache-2.0 WITH LLVM-exception). The SemaTemplate cases below come from https://github.com/llvm/llvm-project/tree/llvmorg-18.1.8/clang/test/SemaTemplate at the same revision. The full Clang notice is in compiler/tests/corpus/llvm/clang-notice. The directory compiler/tests/corpus/llvm also contains the project's license.

Each case replaces the original diagnostic harness with a standalone program. It uses executable operations and returns the same checksum on the script VM and the native compilers. The adaptations omit exception handling, unsupported host integer widths, GNU-only syntax and diagnostic wording. Run compiler/tests/differential.py --suite clang_sema to compare GCC or Clang with all three advcc optimization levels. Tests in sibling suites use their own standard, modern for C++20 and cpp23 for C++23. Use a host compiler supporting explicit object parameters for cpp23, such as Clang 18.

| Fixture | Upstream file and test | Coverage |
|---|---|---|
| array_reference.cpp | overload-call.cpp, rdar9173984 | Direct array binding against array decay and pointee qualification |
| derived_rank.cpp | overload-call.cpp, DerivedToBaseVsVoid and DerivedToBase | Base conversion distance, pointer conversion to void |
| reference_collapse.cpp | rval-references.cpp | Reference aliases, named rvalues, function references, no dangling returns |
| aggregate_overload.cpp | cxx0x-initializer-aggregates.cpp, aggregate::overloaded_call | Missing trailing field with a deleted default construction path |
| braces.cpp | cxx0x-initializer-aggregates.cpp, aggregate::bracing | Flat, mixed and explicit initializers across arrays and records |
| list_overload.cpp | cxx0x-initializer-stdinitializerlist.cpp, overloaded_call and RefVersusInitList | Ranking lists by their worst conversion, list versus const reference |
| nested_lists.cpp | cxx0x-initializer-stdinitializerlist.cpp, PR12119 and Decay | Deduction with nested lists, mixed explicit and braced rows, string literal decay |
| arrow_temp.cpp | operator-arrow-temporary.cpp, PR9615 | A proxy returned by operator-> stays alive through the member call and is destroyed once |
| default_temp.cpp | default-argument-temporaries.cpp | Defaulted class arguments, deleted copy constructor and temporary lifetime |
| list_packs.cpp | cxx0x-initializer-stdinitializerlist.cpp, ParameterPackNestedInitializerLists_PR23904c3 | Nested braced lists, trailing pack and partially empty rows |
| pointer_cv.cpp | overload-call.cpp, PR7224 | Overload ranking after derived-to-base conversion with pointer qualifiers |
| default_ctor.cpp | cxx0x-deleted-default-ctor.cpp | Implicit default constructors with const or reference members |
| ctor_deduction.cpp | cxx1z-class-template-argument-deduction.cpp, default_args_from_ctor and PR32673 | Constructor templates with defaults, empty and nonempty parameter packs |
| union_special.cpp | cxx0x-deleted-default-ctor.cpp, bad_union and bad_union2 | Separate availability of union default construction, destruction, copy and assignment through arrays |
| variant_init.cpp | cxx0x-nontrivial-union.cpp, GH48416 | Select one default member initializer while other alternatives remain inactive |
| bind_reference.cpp | cxx1z-decomposition.cpp | Bind a template argument by reference and decompose a temporary during constant evaluation |
| capture_array.cpp | cxx1z-constexpr-lambdas.cpp, test_capture_array | Capture local arrays by reference for a local call and by value for a returned closure |
| capture_nested.cpp | cxx1z-constexpr-lambdas.cpp, test_captures_1::ns2 and ns3 | Distinguish a reference to a mutable closure member from an independent copy |
| capture_object.cpp | cxx1z-lambda-star-this.cpp, test_star_this | Capture *this by value and modify the captured object through an inner lambda |
| init_template.cpp | cxx1z-init-statement-template.cpp | Check if and switch initializers in a function template, including evaluation count |
| member_elision.cpp | cxx1z-copy-omission.cpp, AsMember | Construct a non-copyable member or parameter from a prvalue and check destruction |
| qualification_array.cpp | qualification-conversion.cpp, test_quals and test_aquals | Preserve all intermediate qualifiers through pointer-to-array conversions |
| reference_lists.cpp | cxx0x-initializer-references.cpp, reference::overloading | Rank scalar and aggregate reference overloads from a braced list |
| ../modern/nttp_aggregate.cpp | ctad.cpp, GH64347 | Deduce a structural template argument from a parenthesized or braced aggregate |
| ../modern/nttp_unnamed.cpp | SemaTemplate/temp_arg_nontype_cxx20.cpp, UnnamedBitfield | Compare and take the address of parameter objects whose class has only an unnamed bit-field |
| ../modern/pack_capture_ref.cpp | lambda-pack-expansion.cpp, GH49266 | C++20 reference init-capture of empty and nonempty packs of non-copyable objects |
| ../modern/three_way_overload.cpp | cxx2a-three-way-comparison.cpp | C++20 free and member spaceship operators with an integer result and relational rewrites |
| ../cpp23/explicit_operators.cpp | cxx2b-deducing-this-constexpr.cpp, test | Explicit object calls with subscripts, arithmetic, comparisons and parameter packs |
| ../cpp23/explicit_lambda.cpp | cxx2b-deducing-this-constexpr.cpp, GH68070 | Constexpr capture access through an explicitly named closure, extended with recursion |


The comparison fixture ../modern/rewrite_lookup.cpp adapts the P2468R2
example, template_tests and using_decls groups from
[Clang 18.1.8 over.match.oper/p3-2a.cpp](https://github.com/llvm/llvm-project/blob/llvmorg-18.1.8/clang/test/CXX/over/over.match/over.match.funcs/over.match.oper/p3-2a.cpp)
(blob d757d28860a40e8dd7d9df5a0e8af38286ee39af), under the same LLVM license.
It replaces diagnostic annotations with dependent checks and exercises
both early calls and post-declaration lookup at runtime.
