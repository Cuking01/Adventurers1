# Test262 collection cases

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
