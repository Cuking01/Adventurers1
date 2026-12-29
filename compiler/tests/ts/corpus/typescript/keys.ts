// Adapted and modified from Microsoft TypeScript compiler tests.
// See README.md for source paths.
// SPDX-License-Identifier: Apache-2.0

interface Pair{a:string;b:string}
function labels<T extends Pair>() {
    const names:(keyof T)[]=["a","b"];
    return names;
}

interface Immutable {readonly value:string}
class Parent {a=20;}
class Child extends Parent {b=1;}

export function decide(){
    const keys=labels<Pair>();
    if(keys[0]!=="a" || keys[1]!=="b")return -1;
    const source:Immutable={value:"x"};
    const clone={...source};
    clone.value="xy";
    if(source.value!=="x")return -2;
    const rows:Child[]=[new Child(),new Child()];
    const view:ReadonlyArray<Parent>=rows;
    return view[0].a+view[1].a+clone.value.length;
}
