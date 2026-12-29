// Adapted and modified from Microsoft TypeScript compiler tests.
// See README.md for source paths.
// SPDX-License-Identifier: Apache-2.0

interface Row<T>{title:string;score:T}

function withoutTitle<T>({title,...rest}:Row<T>) {
    return rest;
}
function pair(...[left,right]:number[]) {
    return left+right;
}
function count(...xs:number[]) {
    return xs.length;
}
function measure(first?:string,second?:number,...tail:number[]){
    return (first?.length??0)+(second??0)+tail.length;
}

export function decide(){
    const values=[{x:3}].map(({x})=>x);
    if(count()!==0 || measure()!==0 || measure("a",2,3,4)!==5)return -1;
    const row=withoutTitle<number>({title:"",score:39});
    return pair(values[0],row.score);
}
