interface Hit {kind:"hit";score:number}
interface Block {kind:"block";armor:number}
type Event = Hit | Block;

function isHit(event:Event){return event.kind==="hit";}
const present=(x:number|null|undefined)=>x!=null;
function read(event:Event){
    if(isHit(event))return event.score;
    return event.armor;
}
class Unit {hp=10;}
class Elite extends Unit {bonus=4;}

export function decide(){
    const events:Event[]=[{kind:"hit",score:12},{kind:"block",armor:7}];
    const hits:Hit[]=events.filter(isHit);
    const last=events.findLast(isHit);
    const values:(number|null|undefined)[]=[0,null,5,undefined];
    const clean:number[]=values.filter(present);
    const mixed:(number|string)[]=[31,"hi",43];
    const texts=mixed.filter(x=>typeof x==="string");
    const party:Unit[]=[new Unit(),new Elite()];
    const elite=party.find(x=>x instanceof Elite);
    gc.collect();
    if(!last||!elite||clean.length!==2||hits[0]!==last)return -1;
    return hits[0].score+read(events[1])+last.score+clean[1]+texts[0].length+elite.bonus;
}
