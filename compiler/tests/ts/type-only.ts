// Importing the types below must never evaluate this module.
const unavailable=[{value:1}][5].value;
export interface Counter { read(step:number):number }
class Dormant {
    get value(){return unavailable;}
    touch(){}
    measure(n:number):number|null{return unavailable+n;}
    asCounter():Counter{return this;}
    read(n:number){return n+unavailable;}
}
export default Dormant;
