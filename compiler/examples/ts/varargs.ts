export function decide() {
    const items=[3,4];
    if(items.push(...items)!==4 || items[2]!==3 || items[3]!==4) return -1;
    if(items.unshift(1,...items)!==9 || items[5]!==3) return -2;
    const removed=items.splice(2,4,...items);
    if(removed.length!==4 || items.length!==14 || +items[2]!==1 || items[13]!==4) return -3;
    const zeros=[-0,0];
    if(!Object.is(Math.min(...zeros),-0) || !Object.is(Math.max(...zeros),0)) return -4;
    if(!Number.isNaN(Math.max(...items,NaN,7)) || !Number.isNaN(Math.min(...[NaN],1))) return -5;
    const empty:number[]=[];
    if(Math.min(...empty)!==Infinity || Math.max(...empty)!==-Infinity) return -6;
    const pair:readonly [number,number]=[17,18];
    const take=[20,21];
    const last=Math.max(...take,take.pop()!-1);
    return last+Math.max(...pair)+Math.min(...removed);
}
