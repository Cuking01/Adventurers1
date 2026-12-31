"""Shared executable corpus for strict tsc/Node and native VM target runners."""

from pathlib import Path
from typing import List, NamedTuple, Optional, Tuple

COPY_BOUNDS = Path(__file__).resolve().with_name("copy-bounds.ts")
INVALID_INDICES = tuple(range(8))


class Case(NamedTuple):
    path: Path
    args: List[str]
    results: List[int]
    budget: Optional[int] = None
    stack: Tuple[int, int, int] = (0, 0, 0)  # O0, O1, O2. Zero selects the VM default.
    words: Optional[int] = None


def cases():
    examples = Path(__file__).resolve().parents[2] / 'examples/ts'
    tests = Path(__file__).resolve().parent
    debug = (1536, 0, 0)
    large = (1536, 1536, 1536)
    return [
        Case(examples / 'lineup.ts', ['25'], [17, 18, 19]),
        Case(examples / 'combat.ts', [], [141, 132, 123]),
        Case(examples / 'live.ts', [], [42, 43, 44]),
        Case(examples / 'forward.ts', [], [42, 43, 44]),
        Case(examples / 'patterns.ts', [], [42, 42, 42]),
        Case(examples / 'binding.ts', [], [42, 42, 42]),
        Case(examples / 'utility.ts', [], [42, 42, 42]),
        Case(examples / 'defaults.ts', [], [42, 42, 42]),
        Case(tests / 'direct-defaults.ts', [], [42, 42, 42], stack=debug),
        Case(examples / 'inheritance.ts', [], [66, 66, 66]),
        Case(examples / 'dispatch.ts', [], [42, 42, 42], stack=debug),
        Case(examples / 'access.ts', [], [42, 42, 42], stack=debug),
        Case(examples / 'variance.ts', [], [42, 42, 42], stack=debug),
        Case(examples / 'classguard.ts', [], [42, 42, 42]),
        Case(examples / 'labels.ts', [], [49, 49]),
        Case(examples / 'callbacks.ts', [], [22, 44, 66]),
        Case(examples / 'functions.ts', [], [42, 42, 42], stack=debug),
        Case(examples / 'predicates.ts', [], [42, 42, 42]),
        Case(examples / 'filter.ts', [], [42, 42, 42], stack=debug),
        Case(examples / 'target-guards.ts', [], [42, 42, 42], budget=100000, stack=debug),
        Case(tests / 'guard-parameters.ts', [], [42, 42, 42], budget=500000, stack=debug),
        Case(examples / 'immediate.ts', [], [42, 42, 42]),
        Case(examples / 'captures.ts', [], [36, 72, 108]),
        Case(examples / 'views.ts', [], [47, 47, 47]),
        Case(examples / 'uniform.ts', [], [850, 850, 850]),
        Case(examples / 'invariant.ts', [], [194, 194, 194]),
        Case(examples / 'nullable.ts', [], [35, 35, 35]),
        Case(examples / 'logical.ts', [], [42, 42, 42]),
        Case(examples / 'chain.ts', [], [42, 42, 42]),
        Case(examples / 'union.ts', [], [9, 9, 9]),
        Case(examples / 'switch.ts', [], [26, 26, 26]),
        Case(examples / 'generics.ts', [], [46, 46, 46]),
        Case(examples / 'collections.ts', [], [42, 42], stack=debug),
        Case(examples / 'arrays.ts', [], [42, 42, 42], stack=debug),
        Case(examples / 'spread.ts', [], [42, 42, 42], budget=500000, stack=debug),
        Case(examples / 'textops.ts', [], [42, 42, 42], budget=500000, stack=debug),
        Case(examples / 'rest.ts', [], [42, 42, 42], budget=500000, stack=debug),
        Case(examples / 'varargs.ts', [], [42, 42, 42], budget=500000, stack=debug),
        Case(examples / 'from.ts', [], [42, 42, 42], budget=500000, stack=debug),
        Case(examples / 'literals.ts', [], [42, 42, 42]),
        Case(examples / 'ordering.ts', [], [42, 42, 42], budget=500000, stack=debug),
        Case(tests / 'roots.ts', [], [42, 43, 44], budget=3000000, stack=large, words=4096),
        Case(tests / 'escape.ts', [], [42, 43, 44], budget=1000000, stack=large, words=4096),
        Case(tests / 'graph.ts', [], [914087953, 386381318, 83865656], budget=2000000, stack=large, words=4096),
        Case(tests / 'aliasing.ts', [], [104309156, 91028620, 583070527, 585610080, 76656384, 60663441],
             budget=4000000, stack=large, words=3072),
        Case(tests / 'sequence.ts', [], [278906802, 821295129, 279281006], budget=2000000, stack=large),
        Case(tests / 'copy-views.ts', [], [42, 42], budget=500000, stack=large, words=4096),
        Case(tests / 'optional-index.ts', [], [42, 42], budget=500000, stack=large),
        Case(tests / 'copy-sequence.ts', [], [778873272, 227654962, 958977469],
             budget=2500000, stack=large, words=4096),
        Case(tests / 'bitmath.ts', [], [601464047, 601464047], budget=1000000, stack=large),
        Case(tests / 'text-edit.ts', [], [42, 42, 42], budget=2000000, stack=large, words=4096),
        Case(tests / 'specialize.ts', [], [42, 42, 42], budget=500000, stack=large, words=2000),
        Case(tests / 'volley.ts', [], [943895, 943895, 943895]),
        Case(tests / 'numbers.ts', [], [238462871, 238462871], budget=500000, stack=large),
        Case(tests / 'remainder.ts', [], [42, 42], budget=5000),
        Case(tests / 'paths.ts', [], [42, 42, 42], budget=500000, stack=large),
        Case(tests / 'maybeview.ts', [], [42, 42, 42], budget=500000, stack=large),
        Case(tests / 'recheck.ts', [], [42, 42, 42], budget=500000, stack=large),
        Case(tests / 'declarations.ts', [], [42, 43, 44], budget=500000, stack=large, words=4096),
        Case(tests / 'iteration.ts', [], [42, 42, 42], budget=500000, stack=large, words=4096),
        Case(tests / 'iterator-map.ts', [], [42, 42, 42], budget=500000, stack=large, words=4096),
        Case(tests / 'iterator-exit.ts', [], [42, 42], budget=1500000, stack=large, words=1900),
        Case(tests / 'iterator-sequence.ts', [], [1431525305, 1486672495, 80336601],
             budget=5000000, stack=large, words=4096),
        *(Case(path, [], [42, 42], budget=500000, stack=large)
          for path in sorted((tests / 'corpus').glob('*/*.ts'))),
    ]


CASES = cases()
