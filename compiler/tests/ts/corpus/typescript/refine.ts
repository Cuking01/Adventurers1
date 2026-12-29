// Adapted and modified from Microsoft TypeScript compiler tests.
// See README.md for source paths.
// SPDX-License-Identifier: Apache-2.0

type Scalar=string|number|boolean;
function isNumber(value:Scalar):value is number {
    return typeof value==="number";
}
interface Count {count:number}
class Score {constructor(public count:number){}}
interface Row {value:Count}
function read(row:Row) {return row.value.count;}
function isDefined(x:number|null) {
    const ok=x!==null;
    return ok;
}
const valid=(n:number|null)=>isDefined(n);

export function decide(){
    const mixed:Scalar[]=["string",false,0,"strung",1,true];
    const first:number|undefined=mixed.find(isNumber);
    const view:readonly Scalar[]=mixed;
    const last:number|undefined=view.findLast(isNumber);
    if(first!==0||last!==1)return -1;
    const rows:{name:string|null}[]=[{name:"bar"},{name:null},{name:"baz"}];
    const names=rows.filter(row=>row.name);
    const input:(number|null)[]=[1,2,3,4,null];
    const defined:number[]=input.filter(x=>x!==null);
    const viaAlias:number[]=input.filter(valid);
    const optional:(Count|undefined)[]=[undefined,new Score(42)];
    const kept:Count[]=optional.filter(x=>!!x);
    if(kept[0].count!==42 || viaAlias.length!==defined.length)return -2;
    const even:number[]=[1,2,3,4].map(x=>x%2===0?x*x:null)
        .filter((x):x is number=>x!==null);
    gc.collect();
    return first+last+names.length+defined.reduce((a,b)=>a+b,0)
        +even.reduce((a,b)=>a+b,0)+read({value:new Score(9)});
}
