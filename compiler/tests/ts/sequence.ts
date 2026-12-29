// Differential state machine. Inputs use integers that remain exactly
// representable in binary64. Every step contributes to the final digest.
let seed=0;
let state=0;
function draw(bound:number) {
    state=(state*48271)%2147483647;
    return state%bound;
}

export function decide(){
    state=1+(++seed)*1009;
    let xs:number[]=[1,2,3];
    let digest=0;
    for(let i=0;i<128;++i) {
        const from=draw(33)-16;
        const to=draw(33)-16;
        const n=draw(127);
        let observed=0;
        switch(draw(13)){
            case 0: observed=xs.push(n); break;
            case 1: observed=xs.pop()??-1; break;
            case 2: observed=xs.shift()??-2; break;
            case 3: observed=xs.unshift(n); break;
            case 4: xs.reverse();break;
            case 5: observed=xs.splice(from,draw(4),n).length; break;
            case 6: xs.copyWithin(from,to,draw(33)-16);break;
            case 7: xs.fill(n,from,to);break;
            case 8: observed=xs.at(from)??-3;break;
            case 9: observed=xs.indexOf(n,from)+xs.lastIndexOf(n,to);break;
            case 10: xs=xs.concat([n]);break;
            case 11: xs=xs.slice(from,to);break;
            default: xs=[n,...xs];
        }
        if(xs.length>12) xs=xs.slice(1,10);
        const sum=xs.reduce((v,x,j)=>v+x*(j+1),0);
        digest=(digest*131+sum+observed+5)%1000000007;
    }
    return digest;
}
