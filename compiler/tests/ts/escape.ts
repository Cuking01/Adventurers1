// Several managed expressions are the only remaining root of their old
// receiver while another argument changes the underlying lexical binding.
interface Target {
    hp:number;
    hit(amount:number):number;
}
class Plain implements Target {
    constructor(public hp:number) {}
    hit(amount:number){return this.hp-=amount;}
}
class Shield implements Target {
    padding=77;
    constructor(public hp:number) {}
    unused(){return this.padding;}
    hit(amount:number){return this.hp-=amount*2;}
}
function target(n:number):Target {
    if(n%2===0)return new Plain(n);
    return new Shield(n);
}
function attack() {
    let victim=target(40);
    const change=()=>{
        victim=target(23);
        gc.collect();
        return target(2).hp;
    };
    if(victim.hit(change())!==38 || victim.hp!==23)return -1;
    const chain=(function save(first:Target) {
        victim=target(20);
        gc.collect();
        return ()=>{gc.collect();return first.hit(1)+victim.hp;};
    })(victim);
    victim=target(26);
    if(chain()!==47)return -2;
    let calls=0;
    const take=()=>{++calls;return victim;};
    take().hp+=change();
    if(calls!==1 || victim.hp!==23)return -3;
    return chain();
}
function snapshot() {
    const xs:(()=>number)[]=[];
    for(let [i,j]=[0,10];i<4;++i) {
        ++j;
        xs.push(()=>{gc.collect();return ++i+j;});
    }
    gc.collect();
    if(xs[0]()!==12 || xs[2]()!==16 || xs[0]()!==13)return -4;
    return xs[3]()+xs[1]();
}
let round=0;
export function decide() {
    if(attack()!==42)return -5;
    if(snapshot()!==32)return -6;
    return 42+round++;
}
