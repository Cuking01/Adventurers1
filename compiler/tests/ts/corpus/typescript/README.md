# Adapted TypeScript compiler tests

Upstream TypeScript v5.9.3, copyright Microsoft Corporation and contributors,
is licensed under Apache-2.0. LICENSE reproduces LICENSE.txt (Git blob
8746124b277914d0f0fd9cf4aef2ed3b587143d9) with normalized whitespace.
The selected compiler tests contain no separate third-party notices.
Source names are relative to
https://github.com/microsoft/TypeScript/tree/v5.9.3/tests/cases/compiler.

| Adaptation | Source | Git blob |
| --- | --- | --- |
| refine.ts | arrayFilter.ts | d13dc0dc9faecdb37db1ede318bede00d89ef030 |
| refine.ts | arrayFind.ts | 90883974766b71c0891c9efeafb66651d520a6b0 |
| refine.ts, rejected.py | inferTypePredicates.ts | 960022e3e7cb31ce78bc717db5ee3d1be6657b9d |
| refine.ts | covariance1.ts | b2f5698cee20b664b4b6f09d5072e413d2b05b30 |
| check.py | readonlyPropertySubtypeRelationDirected.ts | aadd4bec5a0fd7f0d83bdd6ec6b04fd53e215078 |
| loops.ts | capturedLetConstInLoop1.ts | 4919429eec706027ec12a3f4dcdb713755be94e2 |
| loops.ts | capturedLetConstInLoop7.ts | 12805411f969f4224dc59cc4663c1d01750ff8ca |
| loops.ts | capturedLetConstInLoop10.ts | 47eee6d6a7d479c5095e8bbad70f8a8867bd388f |
| loops.ts | continueInLoopsWithCapturedBlockScopedBindings1.ts | 8a17435edd648c008ca9c520ba376b7787b3733c |
| loops.ts | nestedLoopWithOnlyInnerLetCaptured.ts | 210465b13dadf1948940a074ea35467e09a2a8e4 |
| loops.ts | parameterPropertyInitializerInInitializers.ts | 70ab7c0a3a8b1b6786c8c07d9f0141f052de6e17 |
| rejected.py | controlFlowForStatementContinueIntoIncrementor1.ts | 2b791d271d0860c3c27f348d87e704e16e4f04f8 |
| instance.ts | narrowTypeByInstanceof.ts | 6fe6693dd96d817ab6cd3c6fb928836564c92530 |
| instance.ts | controlFlowInstanceof.ts | b032fb708dc584db9b4d05a23ccad7569a0f7369 |
| flow.ts | controlFlowNullTypeAndLiteral.ts | ee66f441f14271d36c19351878cebf15a76d5daa |
| flow.ts | narrowingOfQualifiedNames.ts | e74da83c954a3ea77b3e7ac949147f1d5ee32bc9 |
| flow.ts | narrowingTypeofParenthesized1.ts | abdc5b4bc685143588aad6c4e5ff75feb3f3a834 |
| flow.ts | narrowingTypeofFunction.ts | 987dc80876b7d3ebe39cf5beb8ee1557138eb04b |
| flow.ts | narrowingTruthyObject.ts | edc72686c40a1553002f743d0513737085748943 |
| guard.ts | narrowingByTypeofInSwitch.ts | 8f6e23e1b1f9b0269ce3d703daec8aadb64555ad |
| guard.ts | narrowingByDiscriminantInLoop.ts | f394018d2ce2c58d432577475a18e67390cf6c1a |
| guard.ts | controlFlowArrays.ts | 786b61aea211bd83da8a1d8b3e9eedbbe43a1674 |
| params.ts | controlFlowDestructuringParameters.ts | 3efcd8c48140e23ce4933b2eef59de1eb3b30ffc |
| params.ts | restParameterTypeInstantiation.ts | 177576af57c268582aa01297b007c7321729274c |
| params.ts | restParameterWithBindingPattern2.ts | d7057885040c5ef2cdce7929e5bca101a9ad0d35 |
| params.ts | restParameters.ts | be6f9fd710b98390b04b2d3393a6a55e7362f64b |
| params.ts | restParamsWithNonRestParams.ts | 0ad87d4edd62ea7ec0c93a65797be4bb9949eef6 |
| keys.ts | arrayOfSubtypeIsAssignableToReadonlyArray.ts | d621cf460bcb1c6831f0190d360e17ec54a64329 |
| keys.ts | spreadTypeRemovesReadonly.ts | bfadf23857cb97268581c8a25a2be7c337c45285 |
| keys.ts | keyofIsLiteralContexualType.ts | dd14de9228947fea099a7b437bda204b464249d4 |
| defaults.ts | defaultParameterAddsUndefinedWithStrictNullChecks.ts | d2e167c83a350fb3fe3f3e6632b1feabc2874076 |
| defaults.ts | controlFlowInitializedDestructuringVariables.ts | d87dba83a0f42eedb5e1661d0482bede3a28d11b |
| defaults.ts | optionalParameterRetainsNull.ts | a3b50a82d2cddf4c2638acd02b1ae3b8a4e1e363 |
| defaults.ts | genericArray1.ts | dfea2abd2a8608a897a99eb72ba32f30c14b3588 |
| defaults.ts | genericClassInheritsConstructorFromNonGenericClass.ts | d0fc533b75c4f71fbbeec8c7cf0a69ff2ca5611f |
| rejected.py | genericCallWithObjectLiteralArguments1.ts | 6ff5a088df06ebdb19c920b47b6145fb499623d5 |
| rejected.py | optionalParameterProperty.ts | 1f547d4af26a72fc8e00a6135af893391495e0fc |
| rejected.py | controlFlowNullTypeAndLiteral.ts | ee66f441f14271d36c19351878cebf15a76d5daa |

These adaptations remove the upstream compiler-harness directives, replace
ambient declarations with executable inputs and check results in decide().
They cover selected examples within the language subset, including changes
to declarations and values. They do not claim parity with all cases in the
source files.

- instance.ts checks two simultaneous nominal tests and assignment to
  one arm of a generic Set union. Concrete results replace any and the
  unsupported Promise checks are omitted.
- flow.ts tests optional and nested properties, explicit null constants,
  parenthesized typeof, callable values and truthiness. It uses closed
  unions in place of intersections and unknown. It omits local type aliases.
- guard.ts tests narrowing in a switch and in a for-of loop. It selects
  supported alternatives and uses a typed array with explicit element types.
- params.ts combines generic object rest, contextual arrow bindings, typed
  array rest destructuring, optional and omitted positional arguments. It
  substitutes an ordinary generic function for the generic arrow.
- keys.ts tests keyof contextual array literals, writable copies of
  read-only fields and a read-only array view of subclass instances.
  It omits array subclassing, strings with arbitrary keys and ambient data.
- loops.ts combines loop variable captures, nested iteration, labeled
  transfers and a parameter property default. It keeps executable dense
  for-of and counting loops, checks escaped functions after collection,
  and omits property enumeration, generators and infinite loops.
- refine.ts checks nullable property truthiness, explicit and inferred
  filter and find guards, readonly arrays and a class passed in an
  interface-valued field. A closed union replaces the untyped input.
  The corresponding negative case in ../../rejected.py checks that
  numeric truthiness cannot infer a non-null predicate.
- ../../check.py checks readonly assignment after conditionals in both
  declaration orders. The VM frontend deliberately rejects both writes,
  independently of the diagnostic chosen by a specific tsc version.
- defaults.ts tests omission and explicit undefined, destructuring defaults,
  nullable optional values, typed callbacks, and forwarding a constructor
  through a generic class. A length read replaces unary numeric coercion.
- ../../rejected.py holds separately named negative cases for inconsistent
  generic arguments, an incompatible derived property, accessing a field
  after testing for null, omitted required arguments, fields excluded by
  Pick, reversing a read-only array conversion and a continue path with a
  nonnumeric loop update. These run through the
  two frontends only.

Run compiler/tests/ts/check.py for the fixed VM results. The independent
compiler/tests/ts/differential.py harness checks strict tsc diagnostics and
compares each of the three VM optimization levels against Node.
