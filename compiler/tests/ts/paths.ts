type Item = number | string | boolean | null | undefined;
type Data = number | string;
function isData(x:Item):x is Data {
    return typeof x==="number" || typeof x==="string";
}
function isOther(x:Item){
    return !(typeof x==="number" || typeof x==="string");
}
function measure(x:Item){
    if (!isData(x)) {
        const other:boolean|null|undefined=x;
        return other?1:0;
    }
    return typeof x==="string" ? x.length : x;
}
interface Damage {kind:"hit";value:number}
interface Restore {kind:"heal";value:number}
interface Wait {kind:"wait";seconds:number}
type Action=Damage|Restore|Wait;
export function decide(){
    const raw:Item[]=[null,"go",true,undefined,19];
    const records:Data[]=raw.filter(isData);
    const others:(boolean|null|undefined)[]=raw.filter(isOther);
    const sparse:(number|null)[]=raw.filter(x=>x===null||typeof x==="number");
    const both=raw.find(x=>!(typeof x!=="number"&&typeof x!=="string"));
    const actions:Action[]=[{kind:"wait",seconds:2},{kind:"hit",value:8},{kind:"heal",value:12}];
    const effects:(Damage|Restore)[]=actions.filter(x=>x.kind==="hit"||x.kind==="heal");
    gc.collect();
    if(sparse.length!==2||sparse[0]!==null||sparse[1]!==19||both!=="go"||others.length!==3)return -1;
    return records.reduce<number>((s,x)=>s+measure(x),0)
        +effects.reduce<number>((s,a)=>s+a.value,0)+measure(others[1]);
}
