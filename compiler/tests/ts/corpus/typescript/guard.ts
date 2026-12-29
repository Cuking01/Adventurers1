// Adapted and modified from Microsoft TypeScript compiler tests.
// See README.md for source paths.
// SPDX-License-Identifier: Apache-2.0

type Basic = number | string | boolean | undefined;
function numberValue(x:number) { return x; }
function booleanValue(x:boolean) { return x ? 1 : 0; }
function stringValue(x:string) { return x.length; }

function testUnion(x:Basic):number {
    switch(typeof x) {
        case "number": return numberValue(x);
        case "string": return stringValue(x);
        case "boolean": return booleanValue(x);
        default: return 0;
    }
}

interface Operation { type:"operation"; idlType:{origin:string} }
interface Constant { type:"const"; idlType:string }
type Member = Operation | Constant;

function sizes(members:Member[]) {
    let total = 0;
    for (const member of members) {
        if (member.type === "const") total += member.idlType.length;
        else if (member.type === "operation") total += member.idlType.origin.length;
    }
    return total;
}

export function decide() {
    const values:Basic[] = [];
    values.push(5);
    values.push("hello");
    values.push(true);
    values.push(undefined);
    const result=values.reduce<number>((n,x)=>n+testUnion(x),0);
    if (result !== 11) return -1;
    return sizes([{type:"const",idlType:"x"}, {type:"operation",idlType:{origin:"y"}}])+40;
}
