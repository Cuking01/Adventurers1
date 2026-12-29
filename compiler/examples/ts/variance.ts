class Base {
    constructor(public n:number) {}
    score(){return this.n;}
}
class Child extends Base {
    bonus=2;
    override score(){return this.n+this.bonus;}
}

class Factory {
    make(input:Child):Base{return input;}
}
class Queue extends Factory {
    constructor(public first:Child,public next:Child,public rows:Child[]){super();}
    override make(input:Base):Child{
        gc.collect();
        return new Child(input.score());
    }
}
interface View {
    readonly first:Base;
    readonly next:Base|null;
    readonly rows:readonly Base[];
    make(input:Child):Base;
}
function copy(value:Base):Child {
    gc.collect();
    return new Child(value.score());
}
function measure(box:View,f:(v:Child)=>Base) {
    const a=box.first.score();
    const b=box.next?.score()??0;
    const c=box.rows[0].score();
    const d=box.make(new Child(3)).score();
    const e=f(new Child(4)).score();
    return a+b+c+d+e;
}
export function decide() {
    const pair:[Child,Child]=[new Child(10),new Child(5)];
    const alias:readonly [Base,Base]=pair;
    if(alias[1].score()!==7)return -1;
    const source=new Queue(pair[0],pair[1],[new Child(6)]);
    const factory:Factory=source;
    if(factory.make(new Child(3)).score()!==7)return -2;
    return measure(source,copy);
}
