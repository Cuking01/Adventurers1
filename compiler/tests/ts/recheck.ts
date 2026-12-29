import type Dormant from "./type-only";
import type {Counter} from "./type-only";

class AddOne { read(step:number){return step+1;} }
function typeOnly(input:Dormant|null, active:Counter) {
    input?.touch();
    return (input?.value??16)+(input?.measure(1)??15)+(input?.asCounter().read(2)??8)
        +active.read(2);
}

// Calls and aliases may invalidate a previous refinement. Explicit tests
// must inspect the current value without using an obsolete object layout.
interface State { score:number|null }
function alias(state:State) {
    const view:Readonly<State>=state;
    if (view.score===null) return -1;
    state.score=null;
    const copy:number|null=view.score;
    if ((copy??42)!==42) return -2;
    let stored:number|null=0;
    stored=copy;
    if ((stored??42)!==42) return -3;
    return view.score??42;
}
function snapshot(state:{score:number}|null) {
    const clear=()=>{state=null;};
    if (!state) return -1;
    const before=state?.score;
    clear();
    const after=state?.score;
    const read=()=>before+(after??1);
    gc.collect();
    return read();
}
function present(x:number|null):x is number { return x!==null; }
function scalar(x:number|null):number {
    const clear=()=>{x=null;};
    const check:(v:number|null)=>boolean=v=>v!==null;
    if (!present(x)) return -1;
    clear();
    if (x || present(x) || check(x) || !Object.is(x,null)) return -2;
    return (x&&7)??42;
}
function replace(x:number|null):number {
    const install=()=>{x=42;};
    if (x!==null) return -1;
    install();
    return x??0;
}
function union(x:string|number, y:number[]|number) {
    const change=()=>{x="gone";y=3;};
    if (typeof x!=="number" || !Array.isArray(y)) return -1;
    change();
    if (typeof x==="number" || Number.isInteger(x) || Array.isArray(y)) return -2;
    return 42;
}
type Action={kind:"hit"; power:number; score?:number}|{kind:"wait"; score?:number; turns:number};
function tag(action:Action|null):number {
    const change=()=>{action={kind:"wait",turns:1};};
    if (action?.kind!=="hit") return -1;
    change();
    gc.collect();
    const repeat=action?.kind==="hit";
    // score is common to both arms but at different offsets.
    const result=action.score??42;
    switch(action.kind) { case "hit": return -3; default: return repeat?-2:result; }
}
function subset(action:Action|{kind:"end"}) {
    const finish=()=>{action={kind:"end"};};
    if (action.kind==="end") return -1;
    finish();
    return action.kind==="hit" ? -2 : 42;
}
class Unit { id=0; score:number|null=2; }
class Mage extends Unit { mp=10; }
function downcast(x:Unit|null):number|undefined {
    const clear=()=>{x=null;};
    if (!(x instanceof Mage)) return -1;
    clear();
    return x?.mp;
}
function nominal(x:Unit) {
    const reset=()=>{x=new Unit();x.score=null;};
    if (!(x instanceof Mage)) return -1;
    reset();
    const result=x.score??42;
    return x instanceof Mage ? -2 : result;
}
function shape(state:State|null) {
    const change=()=>{state={score:null};};
    if (!(state instanceof Mage) || state.score===null) return -1;
    change();
    gc.collect();
    return state?.score??42;
}
class CounterState {
    reads=0;
    get score():number|null { this.reads++;return 41; }
}
function getter(state:CounterState|null) {
    const clear=()=>{state=null;};
    if (!state) return -1;
    const result=state?.score??0;
    const count=state.reads;
    clear();
    return result+count;
}
function optional(fn:((n:number)=>number)|null) {
    let calls=0;
    const clear=()=>{fn=null;};
    const read=()=>{calls++;return fn;};
    if (!fn) return -1;
    clear();
    const a=fn?.(++calls)??20;
    const b=read()?.(++calls)??21;
    return a+b+calls;
}
export function decide() {
    if (alias({score:3})!==42 || scalar(4)!==42 || replace(null)!==42) return -1;
    if (union(1,[2])!==42 || tag({kind:"hit",power:2,score:3})!==42) return -2;
    if (downcast(new Mage())!==undefined || nominal(new Mage())!==42) return -3;
    if (snapshot({score:41})!==42 || subset({kind:"hit",power:1})!==42) return -4;
    if (typeOnly(null,new AddOne())!==42) return -5;
    if (shape(new Mage())!==42 || getter(new CounterState())!==42) return -6;
    return optional(n=>n);
}
