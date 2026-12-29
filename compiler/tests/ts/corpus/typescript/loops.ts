// Adapted from Microsoft TypeScript v5.9.3 (Apache-2.0).
// Retained notices, upstream inputs and changes are in this directory.
class Captures {
    constructor(public x:number,public y:number=x){}
    collect(){
        const saved:(()=>number)[]=[];
        for (let i=0;i<3;++i) {
            saved.push(function(){return i;});
            saved.push(()=>i);
        }
        outer:for(const x of [0,1,2,3]) {
            if(x===0)continue;
            const a=function(){return x;};
            for(const y of [1,2,3]){
                if(y===2)continue outer;
                const b=function(){return y;};
                saved.push(()=>a()+b());
            }
        }
        stop:for(let n=0;n<3;++n){
            const current=()=>n;
            for(const q of [0,1]){
                if(q===1)break stop;
                saved.push(current);
            }
        }
        for(const row of [[2,3],[4,5]])
            for(const value of row)saved.push(()=>value);
        gc.collect();
        return saved.reduce((acc,f)=>acc+f(),0);
    }
}
export function decide(){
    const tracker=new Captures(13);
    return tracker.collect()+tracker.y;
}
