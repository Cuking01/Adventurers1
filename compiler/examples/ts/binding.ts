interface Entry { n:number; tag:string; bonus?:number }

function score({n:value,bonus=2,...rest}:Entry, next:number=value+bonus) {
    return next+rest.tag.length;
}

function sum([head,...tail]:number[]) {
    return tail.reduce((a,b)=>a+b,head);
}

function withDefault({value=20}:{value?:number}={}) {
    return value;
}

export function decide() {
    const input:Entry[]=[{n:10,tag:'abc'}, {n:24,tag:'x'}];
    const values=input.map(({n,tag},index)=>n+tag.length+index);
    if(sum(values)!==39 || withDefault()!==20 || withDefault({value:0})!==0) return -1;
    const [a,b]=input;
    return score(a)+score(b);
}
