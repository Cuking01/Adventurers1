interface Entry { points?:number; label?:string }

function score(entry:Entry, fallback:()=>number) {
    entry.points ??= fallback();
    entry.points ||= 2;
    entry.label ||= "ok";
    return entry.points+entry.label.length;
}

function maybe(entry:Entry|undefined) {
    const points=entry && entry.points;
    return points ?? 0;
}

function choose(value:number|null) {
    const x=value ?? 'none';
    return typeof x==="string" ? x.length : x;
}

export function decide(){
    let calls=0;
    const fallback=()=>{++calls;return 38;};
    if(score({points:0},fallback)!==4 || calls!==0) return -1;
    let result=score({},fallback);
    result &&= result+2;
    if(maybe(undefined)!==0 || maybe({points:2})!==2) return -2;
    if(choose(null)!==4 || choose(0)!==0) return -3;
    return result;
}
