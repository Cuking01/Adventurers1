// A persistent graph of heterogeneous views. An old node can stay live
// solely through a closure or another node's optional link.
interface Vertex {
    n:number;
    next?:Vertex;
    step(change:number):number;
}
class Sum implements Vertex {
    next?:Vertex;
    constructor(public n:number){}
    step(change:number){return this.n=(this.n+change)%997;}
}
class Product implements Vertex {
    padding=101;
    constructor(public n:number){}
    next?:Vertex;
    other(){return this.padding;}
    step(change:number){return this.n=(this.n*3+change)%997;}
}
let state=319;
function draw(bound:number){
    state=(state*48271)%2147483647;
    return state%bound;
}
function create(n:number):Vertex{
    if(n%2===0)return new Sum(n);
    return new Product(n);
}
function defer(v:Vertex) {
    const captured=v.next;
    return ()=>v.step(captured?.n??13);
}
const rows:Vertex[]=[];
let delayed:()=>number=()=>0;
export function init() {
    for(let i=0;i<8;++i)rows.push(create(i));
    for(let i=0;i<8;++i)rows[i].next=rows[(i+1)%8];
}
export function decide(){
    let digest=0;
    for(let tick=0;tick<64;++tick){
        const i=draw(8);
        const current=rows[i];
        const other=rows[draw(8)];
        let value=0;
        switch(draw(8)){
            case 0: current.next=other;break;
            case 1: rows[i]=create(draw(500));break;
            case 2: rows.push(rows.shift()!);break;
            case 3: delayed=defer(current);break;
            case 4: value=delayed();break;
            case 5: current.next=undefined;break;
            case 6: rows.splice(i,1,...[other]);break;
            default: current.next=other;other.next=current;
        }
        if(tick%8===0)gc.collect();
        value+=current.step(other.next?.n??other.n);
        const sum=rows.reduce((a,v,j)=>a+v.n*(j+1)+(v.next?.n??777),0);
        digest=(digest*131+sum+value)%1000000007;
    }
    gc.collect();
    return digest+delayed();
}
