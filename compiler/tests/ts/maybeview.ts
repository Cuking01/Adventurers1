interface Value {score:number}
interface Ranked extends Value {rank:number}
class First {rank=1; constructor(public score:number){}}
class Second {constructor(public score:number){} rank=2;}
type Maybe=Value|null|undefined;

function widen(items:readonly Value[]):readonly Maybe[]{return items;}
function read(items:readonly (Ranked|null|undefined)[]):readonly Maybe[]{return items;}
function sum(items:readonly Maybe[]){
    return items.reduce<number>((acc,item)=>acc+(item?.score??0),0);
}

export function decide(){
    // Same view type, but one backing store has a single pointer per
    // element while the heterogeneous one also stores a layout table.
    const concrete=[new First(2),new First(4)];
    const plain=widen(concrete);
    const sparse:(Second|null|undefined)[]=[new Second(8),undefined,null];
    const nullable=read(sparse);
    const pairs:(Ranked|null|undefined)[]=[new First(10),undefined,new Second(12),null];
    const mixed=read(pairs);
    if(mixed[1]!==undefined||mixed[3]!==null||nullable[2]!==null)return -1;
    if(plain[1]!==concrete[1]||mixed[2]!==pairs[2])return -2;
    const copy=mixed.slice();
    const active=mixed.filter(x=>x!=null);
    concrete[0]=new First(6);
    sparse[1]=new Second(2);
    pairs[0]=null;
    gc.collect();
    if(sum(mixed)!==12||sum(active)!==22||sum(copy)!==22)return -3;
    return sum(plain)+sum(nullable)+sum(copy);
}
