export interface Holder<T> { value:T; read():T }
export class Box<T> implements Holder<T> {
    constructor(public value:T) {}
    read():T { return this.value; }
}
export type Pair<T,U=T> = { first:T; second:U };
export function identity<T>(x:T):T { return x; }
export function apply<T,U>(value:T, f:(arg:T)=>U):U {
    return f(value);
}
export function choose<T extends {hp:number}>(xs:readonly T[]):T {
    let best = xs[0];
    for (const item of xs) if (item.hp>best.hp) best=item;
    return best;
}
export function capture<T>(x:T):()=>T { return ()=>x; }
