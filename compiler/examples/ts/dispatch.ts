interface Meter {
    get score():number;
    grant(change:number):number;
    record():()=>number;
}
class Base {
    doubled:number=this.n*2;
    constructor(public n:number) {}
    get score(){return this.n;}
    grant(change:number){gc.collect();return this.n+=change;}
    record(){return ()=>this.score;}
}
class Bonus extends Base {
    extra:number=this.k+1;
    constructor(n:number,public k:number){super(n);}
    override get score(){return super.score+this.extra;}
    override grant(change:number){return super.grant(change+1);}
    override record(){
        return ()=>{
            gc.collect();
            return super.score+super.grant(1)+this.score;
        };
    }
}
class Other {
    padding=83;
    n=5;
    unused(){return this.padding;}
    record(){return ()=>this.n;}
    get score(){return this.n;}
    grant(change:number){return this.n+=change;}
}
function measure(rows:readonly Meter[]) {
    let result=0;
    for(const row of rows)result+=row.score;
    return result;
}
function save(row:Meter) {
    return row.record();
}
export function decide() {
    const team:Base[]=[new Bonus(12,3),new Base(9)];
    const mixed:Meter[]=[new Other(),team[0]];
    if(team[0].doubled!==24 || measure(team)!==25 || measure(mixed)!==21)return -1;
    const call=save(mixed[1]);
    mixed.pop();
    team[0]=new Base(8);
    gc.collect();
    return call();
}
