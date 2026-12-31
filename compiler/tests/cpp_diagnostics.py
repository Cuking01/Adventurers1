"""Source diagnostics shared by the desktop CLI and Android batch tests."""

from pathlib import Path
from typing import Iterator


def rejection_cases() -> Iterator[tuple[Path, int, str]]:
    corpus = Path(__file__).resolve().parent / "corpus"
    subrange = corpus / "views" / "subrange_owner.cpp"
    for case in (1, 2):
        yield subrange, case, "too many arguments"
    owner = corpus / "views" / "ranges_owner.cpp"
    for case in range(1, 7):
        message = "modifiable lvalue" if case == 6 else "no matching function"
        yield owner, case, message
    reverse = corpus / "views" / "reverse_const.cpp"
    for case in range(1, 5):
        message = "no converting constructor" if case == 2 else "modifiable lvalue"
        yield reverse, case, message
    ranges = corpus / "modern" / "ranges_lifetime.cpp"
    for case, message in enumerate((
        "std::ranges::dangling", "no matching function", "std::ranges::dangling", "modifiable lvalue",
    ), 1):
        yield ranges, case, message
    bounds = corpus / "tuple" / "bounds.cpp"
    for cases, message in (
        ((1, 2, 3, 4, 8), "index out of range"),
        ((5, 6), "requires exactly one"),
        ((7,), "modifiable lvalue"),
    ):
        for case in cases:
            yield bounds, case, message
    span = corpus / "views" / "span_constraints.cpp"
    for case in range(1, 8):
        message = "explicit constructor" if case <= 2 else "no matching"
        yield span, case, message
    narrow = corpus / "narrowing" / "reject.cpp"
    for case in range(1, 31):
        yield narrow, case, "narrowing conversion"
    literals = corpus / "user_literals" / "signatures.cpp"
    for cases, expected in (
        ((1, 2, 3), "invalid literal operator parameters"),
        ((4, 20, 31), "raw literal operator conflicts"),
        ((5, 21, 22, 23), "literal operator template requires"),
        ((6, 24), "namespace-scope functions"),
        ((7,), "default arguments"),
        ((8,), "must begin with"),
        ((9, 10, 11, 12, 15, 27, 28), "no matching literal operator"),
        ((13,), "cannot combine built-in"),
        ((14,), "conflicting string literal suffixes"),
        ((16,), "static_assert expects"),
        ((17,), "empty ordinary string"),
        ((18,), "literal operator must be a function"),
        ((19,), "attribute message string"),
        ((25, 30), "invalid 64-bit integer literal"),
        ((26, 32), "invalid double literal"),
        ((29,), "parameter pack size limit exceeded"),
    ):
        for case in cases:
            yield literals, case, expected
    bit_types = corpus / "bit" / "types.cpp"
    for case in range(1, 11):
        yield bit_types, case, "bit_cast requires a 64-bit integer or double"
    lifetime = corpus / "functional" / "lifetime.cpp"
    for case in range(1, 11):
        message = "modifiable lvalue" if case in (6, 7, 8) else "deleted function"
        yield lifetime, case, message
    declval = corpus / "sfinae" / "declval.cpp"
    for case in range(1, 4):
        yield declval, case, "std::declval is only valid in unevaluated operands"
    lists = corpus / "initializer_list" / "list_requirements.cpp"
    for cases, message in (
        ((1, 2, 3, 5, 6, 8, 13, 14), "no matching function"),
        ((4, 7), "narrowing conversion"),
        ((9,), "no matching call"),
        ((10,), "ambiguous call"),
        ((11,), "dangling pointer"),
        ((12,), "invalid array initializer"),
    ):
        for case in cases:
            yield lists, case, message
    bindings = corpus / "tuple" / "custom_requirements.cpp"
    for case, message in enumerate((
        "inaccessible tuple member get", "use of deleted function", "no matching call",
        "reference discards const", "no matching get for tuple binding", "missing tuple_element::type",
        "inaccessible tuple_element::type", "tuple binding count mismatch",
        "cannot bind const rvalue reference to lvalue",
    ), 1):
        yield bindings, case, message
    variant = corpus / "variant" / "bounds.cpp"
    for case, message in enumerate((
        "requires exactly one", "variant index out of range", "requires exactly one",
        "inconsistent deduced return types", "variant does not accept references",
        "inconsistent deduced return types", "no matching conversion",
        "invoke_r requires a compatible reference result", "invoke_r requires a compatible reference result",
        "expression does not produce a value", "no matching call", "no matching conversion",
        "invoke_r requires a compatible reference result",
        "no matching conversion",
        "no matching call to 'operator<' and no matching conversion",
        "no matching call to 'operator==' and no matching conversion",
        "inaccessible base class", "no matching function", "ambiguous base class",
        "no matching call", "no matching function",
    ), 1):
        yield variant, case, message
    optional = corpus / "optional" / "list_inputs.cpp"
    for case, message in enumerate(("no matching function", "no matching function", "no matching call"), 1):
        yield optional, case, message
    results = corpus / "expected" / "requirements.cpp"
    for case, message in enumerate((
        "and_then must return an optional", "or_else must return the same optional type",
        "same error type", "same value type",
        "no matching call", "no matching call", "no matching call",
        "no matching call", "invalid pointer operands",
    ), 1):
        yield results, case, message
