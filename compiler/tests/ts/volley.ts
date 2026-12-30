// Two teams can share the damage loop despite different field order,
// virtual slots and state changes. The helper takes the actor last.
interface Defender {
    health:number;
    guard:number;
    take(power:number, split:number):number;
}
class Bronze {
    constructor(public health:number, public guard:number, public armor:number) {}
    take(power:number, split:number) {
        const n=Math.max(1,power-this.armor-this.guard*0.25);
        this.guard+=split;
        if (this.guard>=12) this.guard-=12;
        return n;
    }
}
class Frost {
    constructor(public guard:number, public energy:number, public health:number) {}
    reset(){this.guard=0;this.energy+=20;}
    take(power:number, split:number) {
        const n=Math.max(1,power*0.75-this.guard);
        this.energy-=split;
        if (this.energy<=0) this.reset();
        return n;
    }
}

function volley(turns:number, unit:Defender) {
    let total=0;
    for (let i=0;i<turns && unit.health>0;++i) {
        const lost=unit.take(22+i,2);
        unit.health-=lost;
        total+=unit.health*2+unit.guard;
    }
    return total;
}

export function decide() {
    const a=new Bronze(2400,4,5), b=new Frost(5,20,2200);
    return 4*(volley(30,a)+volley(30,b)+a.health+b.health);
}
