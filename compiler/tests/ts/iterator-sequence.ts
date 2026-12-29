// Repeatable collection edits at nested loop boundaries and during mapping.
let serial = 0;
let step = 0;
function pick(n: number): number {
    step=(step*48271)%2147483647;
    return step % n;
}
let data = new Map<number,number>();
let keys = new Set<number>();
let digest = 0;
function add(x:number){
    digest = (digest * 257 + x + 77) % 2147483647;
}
function change(x:number){
    const key = pick(12);
    switch(pick(7)){
    case 0: data.clear();break;
    case 1: data.delete(key);break;
    case 2: data.delete(x);data.set(x,pick(97));break;
    case 3: keys.clear();break;
    case 4: keys.delete(key);break;
    case 5: keys.delete(x); keys.add(x);break;
    default: data.set(key,pick(30)); keys.add(key);break;
    }
    if (pick(20)===0) gc.collect();
}
export function decide(){
    step = ++serial * 179 + 32;
    for (let i = 0;i < 50;++i) {
        data.set(pick(12),pick(64));
        keys.add(pick(12));
        let inner = 0;
        outer: for(const [key,value] of data) {
            add(key);
            add(value);
            if(inner++ > 12) break;
            for(const k of keys) {
                if (inner++ > 16) break outer;
                add(k);
                change(key);
                if(pick(5)===0) continue outer;
                if(pick(5)===0) break;
                if(pick(20)===0) break outer;
            }
        }
        const result = Array.from(data, ([k,v],index) => {
            if(index<14) change(k);
            return 7*k + v - index;
        });
        for (const x of result) add(x);
        for (const key of keys) {
            add(key);
            if (inner++ > 23) break;
            change(key);
        }
        add(keys.size);
        add(data.size);
    }
    return digest;
}
