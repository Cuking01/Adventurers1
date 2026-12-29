// The closed-over party starts as a one-cell class array, then alternates
// between a nullable class array and a heterogeneous interface array. Every
// iteration replaces the binding through a later argument, invokes an old
// callback, filters, and collects before virtual calls on the saved result.
// The smallest VM memory profile also forces implicit collections in pressure.
interface Base {score:number; apply(n:number):number}
interface Unit extends Base {id:number}
class A {
    id=1; constructor(public score:number){}
    apply(n:number){this.score=(this.score+n)%613;return this.score;}
}
class B {
    constructor(public score:number){} id=2;
    other(){return 13;}
    apply(n:number){this.score=(this.score*3+n)%613;return this.score;}
}
type Maybe=Base|null|undefined;
type View=readonly Maybe[];
type Party=readonly (Unit|null|undefined)[];
function widen(rows:Party):View {return rows;}
function source(which:number,n:number):View {
    if(which===0){
        const values=[new A(n),new A(n+1),new A(n+2)];
        const direct:readonly Unit[]=values;
        return widen(direct);
    }
    if(which===1){
        const values:(B|undefined|null)[]=[new B(n),undefined,null];
        return widen(values);
    }
    const mixed:(Unit|undefined|null)[]=[new A(n),null,new B(n+2)];
    return widen(mixed);
}
function pressure(){
    for(let i=0;i<20;++i){
        const x=new Array<number>(83+i);
        x[0]=i;
    }
    return 5;
}
function score(items:View,n:number){
    gc.collect();
    return items.reduce<number>((total,v,j)=>total+(v?.apply(n+j)??11),0);
}
function hold(value:View){return (n:number)=>score(value,n);}
function revive(initial:number){
    let next=initial;
    let party=source(0,initial);
    let saved=hold(source(1,initial));
    const replace=()=>{
        party=source(next%3,next);
        gc.collect();
        return pressure();
    };
    const reread=()=>party;
    return ()=>{
        let result=0;
        for(let i=0;i<8;i++){
            next++;
            const value=score(party,replace());
            const copy=reread().slice();
            const filtered=party.filter(v=>v!=null);
            const old=saved;
            saved=hold(party);
            const sum=old(i)+score(filtered,i)+score(copy,i)+value;
            result=(result*131+sum)%1000000007;
        }
        return result;
    };
}
const act=revive(3);
export function decide(){gc.collect();return act();}
