let order = 0;
function text(step: number, s: string): string {
    order = order * 10 + step;
    gc.collect();
    return s + "";
}
function limit(n?: number): string {
    return "a::b::::c::".split("::", n).join("|");
}
function pad(s?: string): string {
    return "7".padStart(4.9, s).padEnd(6, s);
}
export function decide(): number {
    if (pad() !== "   7  " || pad("") !== "7" || pad("ab") !== "aba7ab") return -1;
    if ("x".padStart(-Infinity) !== "x" || "x".padEnd(NaN) !== "x" ||
        "x".padStart(Infinity, "") !== "x" || "a".padEnd(3, "中文加") !== "a中文") return -2;
    if (limit() !== "a|b||c|" || limit(-1) !== limit() || limit(2.7) !== "a|b" ||
        limit(4294967299) !== "a|b|" || limit(NaN) !== "" || limit(Infinity) !== "") return -3;
    if ("".split(":").length !== 1 || "".split("").length !== 0 || "::".split(":").length !== 3 ||
        "abc".split("", 2).join("-") !== "a-b" || "xyz".split("x", 0).length !== 0) return -4;
    if ("aaabaa".split("aa").join(":") !== ":ab:" || "ab".split("abc")[0] !== "ab") return -5;
    if ("aaa".replace("a", "x") !== "xaa" || "aaa".replaceAll("aa", "x") !== "xa" ||
        "aaa".replaceAll("", "-") !== "-a-a-a-" || "".replace("", "x") !== "x") return -6;
    if ("abc".replace("b", "[$`][$&][$']") !== "a[a][b][c]c" ||
        "xy".replaceAll("", "($`:$')") !== "(:xy)x(x:y)y(xy:)" ||
        "a".replace("a", "$$&$$$&$1$<n>$") !== "$&$a$1$<n>$") return -7;
    order = 0;
    const result = text(1, "abc".repeat(4)).replaceAll(text(2, "b"), text(3, "x"));
    if (order !== 123 || result !== "axc".repeat(4)) return -8;
    // Force collections during the second split while fields of the first
    // result remain reachable through an array of string references.
    const source = "ab,c,".repeat(40);
    const kept = source.split(",");
    for (let i = 0; i < 4; ++i) {
        const pieces = source.split(",");
        if (pieces.length !== 81 || pieces.join(",") !== source) return -9;
    }
    gc.collect();
    kept[1] = "X";
    return kept[0] === "ab" && kept[1] === "X" && kept[79] === "c" && kept[80] === "" ? 42 : -10;
}
