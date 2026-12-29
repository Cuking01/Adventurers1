export function decide() {
    const slots=Array.from({length:3.9},(_,i)=>i+1);
    if(slots.length!==3 || slots[2]!==3) return -1;
    const copy=Array.from<number,number>(slots,(n,i)=>{
        if(i===0)slots.push(6);
        return n*i;
    });
    if(copy.length!==4 || copy[3]!==18) return -2;
    const text=Array.from("abc",(s,i)=>s.repeat(i));
    if(text.join("-")!=="-b-cc")return -3;
    const keys=new Set<number>([9,9,10]);
    if(Array.from(keys,(n,i)=>n-i)[1]!==9)return -4;
    const shrink=Array.from(slots,(x,i)=>{
        if(i===0)slots.splice(1);
        return x+1;
    });
    if(shrink.length!==1 || shrink[0]!==2)return -5;
    const pair:[number,string]=[20,"ab"];
    const values=Array.from(pair,x=>typeof x==="number"?x:x.length);
    return copy[3]+values[0]+values[1]+shrink[0];
}
