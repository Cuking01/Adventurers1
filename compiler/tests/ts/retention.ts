// VM-only assertions: collect() reports the cells actually reclaimed.
const [first] = new Array<number>(384);

function unpack({data:[v]}:{data:number[]}={data:new Array<number>(384)}) {
    if (gc.collect()<384) return -8;
    return v;
}

export function decide() {
    if (gc.collect()<384 || first!==0) return -1;
    {
        const x=new Array<number>(384);
        x[0]=42;
        gc.collect();
        if (x[0]!==42) return -2;
    }
    if (gc.collect()<384) return -3;
    for(let i=0;i<3;i++) {
        const x=new Array<number>(384);
        x[0]=i;
        gc.collect();
        if (i===0) continue;
        if (x[0]===1) break;
    }
    if (gc.collect()<384) return -4;
    switch(first) {
        case 0: {
            const y=new Array<number>(384);
            y[0]=1;
            gc.collect();
            if (y[0]===1) break;
        }
        default:return -5;
    }
    if (gc.collect()<384) return -6;
    const {data:[v]=[1]}:{data?:number[]}={data:new Array<number>(384)};
    if (gc.collect()<384 || v!==0) return -7;
    escaped: {
        outer:for(const i of [0,1]) {
            if(i===1 && gc.collect()<384)return -9;
            for(;;) {
                const temp=new Array<number>(384);
                temp[0]=i;
                gc.collect();
                switch(temp[0]) {
                    case 0:continue outer;
                    default:break escaped;
                }
            }
        }
    }
    if(gc.collect()<384)return -10;
    return unpack()+42;
}
