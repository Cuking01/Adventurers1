// Adapted and modified from Microsoft TypeScript compiler tests.
// See README.md for source paths.
// SPDX-License-Identifier: Apache-2.0

class Match { range(){return 21;} }
class FileMatch { resource(){return {path:"ok"};} }
type Item = Match | FileMatch;

function sum(a:Item,b:Item) {
    if (a instanceof FileMatch && b instanceof FileMatch)
        return a.resource().path.length+b.resource().path.length;
    else if (a instanceof Match && b instanceof Match)
        return a.range()+b.range();
    return 0;
}

function update(s:Set<string>|Set<number>) {
    s=new Set<number>();
    if (s instanceof Set) s.add(42);
    s.add(3);
    return s.has(42) && s.has(3);
}

export function decide(){
    if (!update(new Set<string>())) return -1;
    if (sum(new FileMatch(),new FileMatch())!==4) return -2;
    if (sum(new Match(),new FileMatch())!==0) return -3;
    return sum(new Match(),new Match());
}
