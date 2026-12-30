import {turn,first,left,right,offset,delta,extra,advance} from "./declarations-state";

function ordered() {
    let trace=0, take=(n:number)=>{trace=trace*10+n;return n;};
    const a=take(1), {x:b}:{x:number}={x:take(2)},
          [c,{d}]:[number,{d:number}]=[take(3),{d:take(4)}],
          input:{v?:number}={}, {v=take(5)}=input, sum=a+b+c+d+v;
    if (trace!==12345 || sum!==15) return false;
    let text="turn".slice(1), patterns=["u","r"], key=patterns[text.length-2];
    {
        const key:number=1, later=key+sum;
        if (later!==16) return false;
    }
    return text==="urn" && key==="r";
}

function counters() {
    const saved:(()=>number)[]=[];
    // The closure created in the initializer sees the original bindings.
    // The body and the updates use a new pair for each iteration.
    for (let i=1, j:number=10, first=()=>i*10+j; i<4; ++i, j-=i) {
        if (i===1) ++j;
        saved.push(()=>i*100+j, first);
        if (i===2) continue;
        gc.collect();
    }
    gc.collect();
    return saved[0]()===111 && saved[1]()===20 && saved[2]()===209
        && saved[3]()===20 && saved[4]()===306 && saved[5]()===20;
}

function updates() {
    const saved:(()=>number)[]=[];
    let visits=0, hits=0;
    for (let i=0, j=0; i<2; saved.push(()=>i*10+j), i++, j++, i!==1 && ++hits) {
        if (i===0) continue;
        ++visits;
    }
    for (const start=1, end=start+1; visits<end; ++visits) {
        if (visits===1) break;
    }
    gc.collect();
    return visits===1 && hits===1 && saved[0]()===11 && saved[1]()===22;
}

interface Box { value:number }
function managed() {
    const saved:(()=>number)[]=[];
    for (let state:Box={value:10}, [i,end]=[0,3], initial=()=>state.value;
         i<end; ++i, gc.collect(), state={value:10+i}) {
        if (i===0) state={value:100};
        saved.push(()=>state.value, initial);
    }
    gc.collect();
    return saved[0]()===100 && saved[1]()===10 && saved[2]()===11
        && saved[3]()===10 && saved[4]()===12 && saved[5]()===10;
}

function reverse<T>(items:T[]) {
    const copy=items.slice(), size:number=items.length;
    for (let i=0,j=size-1; i<j; i++,j--) {
        const save:T=copy[i], next:T=copy[j];
        copy[i]=next;
        copy[j]=save;
    }
    return copy;
}

export function decide() {
    if (!ordered() || !counters() || !managed() || !updates()) return -1;
    const numbers=reverse([1,2,3,4]), words=reverse(["a","b"]);
    if (numbers[0]!==4 || numbers[2]!==2 || words[0]!=="b") return -2;
    if (first!==0 || left!==2 || right!==3 || offset!==5 || delta!==3 || extra!==7) return -3;
    const old=turn, now=advance();
    if (turn!==now || now!==old+1) return -4;
    return 41+now;
}
