# Test262 array and collection cases

These cases adapt the ordinary dense, synchronous Map and Set operations from
tc39/test262. Upstream paths are relative to https://github.com/tc39/test262.
The table records the exact Git blob IDs of the inputs. Retained notices are
in the corresponding .ts files. LICENSE contains the upstream license with
trailing spaces removed. Its upstream blob is a56b038f0e01b05b004d92097d4601ba629afdf3.

| Upstream path | Git blob |
| --- | --- |
| test/built-ins/Map/prototype/forEach/iterates-values-added-after-foreach-begins.js | dabb10728f8373bc0a2655848496d5d2b49aa05b |
| test/built-ins/Map/prototype/forEach/iterates-values-deleted-then-readded.js | db2a294aed996df17d90d619f1488de9b4597c34 |
| test/built-ins/Set/prototype/forEach/iterates-values-added-after-foreach-begins.js | 4d91034b5c7b37263474a3cf1369723d2b32f8e8 |
| test/built-ins/Set/prototype/forEach/iterates-values-revisits-after-delete-re-add.js | a1f48d380fd7678ff43852fd61e10f7d3453d373 |
| test/built-ins/Map/prototype/set/replaces-a-value.js | 637cc73dec337008371b3704eb9d123b777e9d47 |
| test/built-ins/Map/prototype/set/nan-keys-are-equivalent.js | 3d4930461cd1eeae330bf7d9f9822a0dfcc9871b |
| test/built-ins/Map/prototype/set/append-new-values-return-map.js | 9d1e02c8b7486d30f3e8df7a3b8ba78fad645bd7 |
| test/built-ins/Set/prototype/add/will-not-add-duplicate-entry-normalizes-zero.js | 5f953386859361c56c3615aaae70dcbe9b2dc814 |
| test/built-ins/Set/prototype/add/will-not-add-duplicate-entry.js | 46f8f76edc93595470b17f98229434abc7e643c6 |
| test/built-ins/Set/prototype/add/returns-this-when-ignoring-duplicate.js | 545815e525a7feb0f12b99bd457e98588f5c20c0 |
| test/built-ins/Set/prototype/add/will-not-add-duplicate-entry-initial-iterable.js | 52699077143c62810c863f8969a93558aabdfbc9 |

map.ts combines insertion and replacement, appending or deleting and readding
during traversal, chaining, and equivalent NaN keys. set.ts covers duplicate
values, chaining, zero normalization and iteration under mutation. Adaptations
use typed variables, arrow functions, indexed expectations, and a numeric
decision result in place of the test harness. Chaining tests exclude .call
with a substituted receiver. NaNs are produced by VM arithmetic. An additional
sign check uses the reciprocal of the zero delivered to a callback.

Run compiler/tests/ts/check.py with advtsc for fixed expected results.
compiler/tests/ts/differential.py also compiles these cases under strict tsc
and checks all three VM optimization levels against Node.

## Dense array operations

copy.ts adapts return identity and source, destination, overlap and end
boundaries. Four-element results are compared as decimal digits. lookup.ts
checks at and includes with relative positions, signed zero, NaN, infinities,
reference identity and empty arrays. Explicit undefined values replace holes.
Receiver substitution, coercion hooks and implicit key conversions are outside
the subset.

| Upstream path | Git blob |
| --- | --- |
| test/built-ins/Array/prototype/copyWithin/return-this.js | d60fd1bbf6fa34a21a6034fc2a1876d24177e0ff |
| test/built-ins/Array/prototype/copyWithin/negative-end.js | 98de32cd861987ce83aa380a40048c0e4413d086 |
| test/built-ins/Array/prototype/copyWithin/negative-start.js | 8f3d862e3d2a9fe90f75362ef1da933ee2befd9c |
| test/built-ins/Array/prototype/copyWithin/negative-target.js | 5ae4a18f035e7ba7313437b2a1f206924de62a2c |
| test/built-ins/Array/prototype/copyWithin/negative-out-of-bounds-start.js | 4afbbcc4024d905a23341086b3c67f1bca9c6be0 |
| test/built-ins/Array/prototype/copyWithin/negative-out-of-bounds-end.js | c832f864e32bb46d47c20e1201925fee78a2ff1b |
| test/built-ins/Array/prototype/copyWithin/negative-out-of-bounds-target.js | 021f196f58c013d6494e0c612bbfb3b3e5741a13 |
| test/built-ins/Array/prototype/copyWithin/non-negative-target-and-start.js | 41b3f8e4b1a6691f804d4fd1caa97fbb33937a31 |
| test/built-ins/Array/prototype/copyWithin/non-negative-out-of-bounds-end.js | ae13ec2dd6f57218a0afd8791fdb32a4d9424f4c |
| test/built-ins/Array/prototype/copyWithin/non-negative-target-start-and-end.js | 2d1d6aa93c141d0110e9389f0f4062f76a478f63 |
| test/built-ins/Array/prototype/at/returns-item.js | 6c5acfb9c20b00be0ca326f49d739b30ab5f6c9b |
| test/built-ins/Array/prototype/at/returns-item-relative-index.js | 06151ffe667bbdc75a3044a2e625fa96a8543138 |
| test/built-ins/Array/prototype/at/returns-undefined-for-out-of-range-index.js | 983f82131bf8d9bec0ea6664057a9cf53a2de236 |
| test/built-ins/Array/prototype/includes/samevaluezero.js | 557da5b7b1b8e864ecbba1d4766869c5977cac7e |
| test/built-ins/Array/prototype/includes/using-fromindex.js | 472ab2ccc8921d0fee2a1ce8f3a8e5c2d856f52b |
| test/built-ins/Array/prototype/includes/fromIndex-infinity.js | 86d0c76595ead9860f4a64aeb4894a226d8e2041 |
| test/built-ins/Array/prototype/includes/fromIndex-minus-zero.js | 9751a40759f45a6c29d4217b6365681438acc5e8 |
| test/built-ins/Array/prototype/includes/length-zero-returns-false.js | 098fe454771246714dcb45adc2a4d6372d946068 |
| test/built-ins/Array/prototype/includes/search-found-returns-true.js | 8239b9076b5a41af84a024c11f07a58d8e503f0f |
| test/built-ins/Array/prototype/includes/search-not-found-returns-false.js | 79c0ec0abe2a91a552cc46b06e4a1527a036a324 |
| test/built-ins/Array/prototype/includes/fromIndex-equal-or-greater-length-returns-false.js | fbb10381b1bd9844f89a754b4402f9bb0c0109a7 |

## Array change by copy

change.ts covers ordinary dense arrays, independent results, relative offsets,
omitted versus explicitly undefined delete counts and length clamping. A
readonly view stands in for a frozen array. The tests exclude dynamic
properties, sparse indices and custom array-like receivers. copy-bounds.ts
uses a numeric selector for eight invalid indices. Node reports RangeError,
and the VM reports the usual array bounds trap (17). Both files retain the
source notices and use the same LICENSE as the rest of this directory.

| Upstream path | Git blob |
| --- | --- |
| test/built-ins/Array/prototype/toReversed/frozen-this-value.js | 0f150b23746ae4515fec5a55b4a94f5ecc39d722 |
| test/built-ins/Array/prototype/toReversed/immutable.js | 55d4baf61649aa0fb337c384101cde2558ee7cb4 |
| test/built-ins/Array/prototype/toReversed/zero-or-one-element.js | 478c4add1a4cc7e7b125b581751899133f1c8c78 |
| test/built-ins/Array/prototype/toSpliced/deleteCount-clamped-between-zero-and-remaining-count.js | 3b027add18e1cf0459c6cb1f742c1f5731133096 |
| test/built-ins/Array/prototype/toSpliced/deleteCount-missing.js | b7ebc7529c9ee30df4483f5ef1e917da00ad449e |
| test/built-ins/Array/prototype/toSpliced/deleteCount-undefined.js | 43fd32c1bf0d9e353f864f19c2710efa703c0cae |
| test/built-ins/Array/prototype/toSpliced/immutable.js | 7771bc16caed869596d29c20445e69273ab0a181 |
| test/built-ins/Array/prototype/toSpliced/start-bigger-than-length.js | bfa46d7359bbb6ca9c41f0844892c7a2957e6ec0 |
| test/built-ins/Array/prototype/toSpliced/start-neg-infinity-is-zero.js | 99cb442efc486c6bc956444b53a9b452e65e30f2 |
| test/built-ins/Array/prototype/toSpliced/start-neg-less-than-minus-length-is-zero.js | e0c2beb98a3291f548ebcf6785edf6b2384b2720 |
| test/built-ins/Array/prototype/toSpliced/start-neg-subtracted-from-length.js | e13163e02a4bc87949a18e77a621732285b3459f |
| test/built-ins/Array/prototype/toSpliced/unmodified.js | 032d3ee5a25ddbbf45b4741a4451c8f34d63b0bf |
| test/built-ins/Array/prototype/with/immutable.js | b1dae8e3c1862b9c297b64fcf96d77d32f3c7bc1 |
| test/built-ins/Array/prototype/with/index-bigger-or-eq-than-length.js | 5b05d12b205e79a27305f894e178a94a5637c9da |
| test/built-ins/Array/prototype/with/index-negative.js | f4db686c1725fed9edd70d2077c44d33ef0511bf |
| test/built-ins/Array/prototype/with/index-smaller-than-minus-length.js | a24a36fa0e3a4511fa5d03689fccb178cb26f59f |
| test/built-ins/Array/prototype/with/negative-fractional-index-truncated-to-zero.js | ab50faeb4f2da1d2fd1b2439baa80c2babc003fe |

## Live Map and Set traversal

iterator.ts adapts these cases at tc39/test262 commit
3bdf15a6e251c469fea90cc613486b84272785a7. Each test uses a typed for-of loop
and checks the visited values and their order. The Map and Set iterator
tests cover appending during traversal. The script language has no public
iterator objects, so repeated next() calls after exhaustion are excluded.
Deletion followed by reinsertion also changes the Map value to distinguish
a live read from a precomputed list.

| Upstream path | Git blob |
| --- | --- |
| test/built-ins/MapIteratorPrototype/next/iteration-mutable.js | 0dfee3241c3856bde16a0ff29996278f8c3153da |
| test/built-ins/SetIteratorPrototype/next/iteration-mutable.js | c762089063e53ef5d02728ab3047b8c955ac4ac1 |
| test/language/statements/for-of/set-contract-expand.js | 4507e1b4f6d65d42d4653a80425868e3c775d078 |
| test/language/statements/for-of/set-expand-contract.js | 9690c80de4ff8d8bb0cae843582d6e46661148e3 |
| test/language/statements/for-of/map-contract-expand.js | 2e081e0ad17e6803088c7b73606585c76f6cb660 |
| test/language/statements/for-of/map-expand-contract.js | 4e8fac3a64e3a6cb9a746427c4043b88da9c1a2e |
