// An interface argument and its alias share one mutable object. Each hit
// crosses the ABI as a pair. Only the returned closure keeps the actor alive.
interface Hit { value:number }
interface Unit {
    hp:number;
    last:Hit|null;
    take(power:number):Hit;
}
class Guard {
    armor=2;
    last:Hit|null=null;
    constructor(public hp:number) {}
    take(power:number):Hit {
        const hit={value:power-this.armor};
        this.last=hit;
        return hit;
    }
}
class Mage {
    last:Hit|null=null;
    constructor(public hp:number) {}
    bonus(){return 2;}
    take(power:number):Hit {
        const hit={raw:power, value:power*this.bonus()};
        this.last=hit;
        gc.collect();
        return hit;
    }
}

function volley(unit:Unit, alias:Unit) {
    const read=()=>unit.hp;
    for (let i=0;i<8;++i) {
        const hit=unit.take(3);
        if (hit!==alias.last) return ()=>-1000;
        ++alias.hp;
        unit.hp-=hit.value;
        gc.collect();
    }
    return read;
}
function first() {
    const unit=new Guard(20);
    return volley(unit,unit);
}
function second() {
    const unit=new Mage(28);
    unit.hp-=unit.take(3).value;
    return ()=>unit.hp;
}
// The first argument must stay alive after evaluating the second. The
// old Guard and each new hit survive allocation on a small heap. Keep the
// two-cell interface return even though the method target is known.
let active=new Guard(0);
function replace() {
    active=new Guard(77);
    gc.collect();
    return 100;
}
function fire(unit:Unit,count:number):Unit {
    for (let i=0;i<count;++i) unit.hp-=unit.take(3).value;
    return unit;
}
export function decide() {
    active=new Guard(102);
    const old=fire(active,replace());
    if (old===active || old.hp!==2 || active.hp!==77) return -1;
    const a=first(), b=second();
    gc.collect();
    return a()+b();
}
