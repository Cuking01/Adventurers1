class Base {
    constructor(public value:number) {}
    score(){return this.value;}
}
class Bonus extends Base {
    constructor(value:number,public extra:number){super(value);}
    override score(){return this.value+this.extra;}
}
class Special extends Bonus {}
interface Stat { value:number }

function viaBase(x:Base) {
    if (x instanceof Bonus) return x.extra;
    return x.score();
}
function viaView(x:Stat) {
    if (x instanceof Bonus) return x.score();
    return x.value;
}
function viaUnion(x:Stat | number | null) {
    if (x instanceof Special) return x.extra;
    return 0;
}
function array(x:number[]|Base) {
    if (x instanceof Array) return x.length;
    return x.score();
}

export function decide() {
    const a:Base=new Special(40,2);
    const b=new Base(3);
    if (viaBase(a)!==2 || viaBase(b)!==3 || viaView(a)!==42) return -1;
    if (viaView({value:1})!==1 || viaUnion(null)!==0 || viaUnion(7)!==0) return -2;
    if (array([1,2])!==2 || array(a)!==42) return -3;
    return viaUnion(a)+a.value;
}
