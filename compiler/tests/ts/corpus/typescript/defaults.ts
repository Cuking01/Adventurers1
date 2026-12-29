// Adapted and modified from Microsoft TypeScript compiler tests.
// See README.md for source paths.
// SPDX-License-Identifier: Apache-2.0

function f(first="A", second?:number) {
    return first.length + (second || 0);
}
function g(first="A", second:number) { return first.length + second; }
function optional(value?:number|null) { return value === null ? 42 : value ?? 0; }

function extract(obj:{a?:string,b?:number}) {
    const {a="abc", b=a.length}=obj;
    return b;
}

class C { constructor(public text:string) {} }
class B<T> extends C {}
class A extends B<string> {}

export function decide() {
    if (f()+f("a",1)+f("b")+f(undefined,2)!==7) return -1;
    if (g("c",3)+g(undefined,4)!==9) return -2;
    if (optional(null)!==42 || optional()!==0) return -3;
    if (extract({})!==3 || extract({a:"xy"})!==2 || extract({b:0})!==0) return -4;
    const lengths=["a","b","c"].map(x=>x.length);
    return new A("ab").text.length + lengths.reduce((a,b)=>a+b,37);
}
