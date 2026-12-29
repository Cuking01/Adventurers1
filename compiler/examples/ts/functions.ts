function counter(base:number) {
    return function count(n:number):number {
        if(n<=0)return base;
        return count(n-1)+1;
    };
}

function capture<T>(item:T) {
    return (function(value:T){return ()=>value;})(item);
}

export function decide() {
    const f=counter(20);
    if(f(3)!==23 || capture(42)()!==42)return -1;
    const scores=[1,2,3].map(function(x,i){return x+i;});
    if(scores[2]!==5)return -2;
    const compute=function walk(n:number):number{
        if(n===0)return 40;
        return [n].map(function(x){return walk(x-1)+1;})[0];
    };
    return compute(2);
}
