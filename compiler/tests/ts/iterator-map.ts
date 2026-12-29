interface View { value:number; }
class Box { constructor(public value:number){} }
function update<T>(items: Set<T>, fn: (x:T,i:number)=>View) {
    return Array.from(items, fn);
}
function mapperFor(table: Set<number>) {
    table.delete(2);
    table.add(5);
    return (x:number,i:number)=>new Box(x+i);
}
export function decide() {
    const xs = new Set([1,2,3]);
    const out = update<number>(xs, (x,i)=>{
        if (x === 1) {
            xs.delete(2);
            xs.add(4).add(5).add(6);
        }
        gc.collect();
        return new Box(x+i);
    });
    if (out.length !== 5 || out[4].value !== 10) return -1;
    const table = new Map<number, View>();
    table.set(1,out[0]).set(2,out[2]).set(5,out[4]);
    const shifted = Array.from(table, ([k,v],i)=>{
        const old = v.value;
        v.value += k;
        if (k===1) table.clear();
        gc.collect();
        return {old:old,n:k+i};
    });
    if (shifted.length !== 1 || shifted[0].old !== 1 || out[0].value !== 2) return -2;
    const source = new Set([1,2,3]);
    // Evaluating the mapper argument changes the source before iteration starts.
    const order = Array.from(source,mapperFor(source));
    if (order[1].value !== 4 || order[2].value !== 7) return -3;
    const small = new Set([1,2]);
    const nested = Array.from(small,(k,i)=>{
        const copy = Array.from(small,(n,j)=>k+n+i+j);
        return copy[1];
    });
    if (nested[0] !== 4 || nested[1] !== 6) return -4;
    return 42;
}
