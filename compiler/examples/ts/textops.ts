export function decide() {
    const x="\uFEFF\u00A0  ab\u3000\n";
    if(x.trim()!=="ab" || x.trimStart()!=="ab\u3000\n" ||
       x.trimEnd()!=="\uFEFF\u00A0  ab") return -1;
    if("ababa".lastIndexOf("ba")!==3 || "abc".lastIndexOf("",NaN)!==3) return -2;
    if("hi".at(-1)!=="i" || "hi".at(-3)!==undefined ||
       "a".codePointAt(1)!==undefined) return -3;
    const words:(string|null|undefined)[]=["A",null,undefined,"B"];
    if(words.join("-")!=="A---B" || words.join()!=="A,,,B") return -4;
    return "ab".repeat(21).length;
}
