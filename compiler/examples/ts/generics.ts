import { Box, Holder, Pair, identity, apply, choose, capture } from './generic-library';

interface Hero { hp:number }
class Special<T> extends Box<T> {
    constructor(item:T){ super(item); }
}

export function decide() {
    const box = new Box(10);
    const unit: Holder<Hero> = new Special<Hero>({hp:8});
    const pair:Pair<number>={first:identity(box.read()), second:identity<number>(4)};
    const squad:Hero[] = [unit.read(), { hp:12 }];
    const best=choose(squad);
    const map=apply(best,h=>h.hp*2);
    const later=capture<Hero>(unit.read());
    return pair.first + pair.second + map + later().hp;
}
