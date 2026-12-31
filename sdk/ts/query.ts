export const none: u64 = ~u64(0);
export const enemy: u64 = 0x100000000;

export const Success: u64 = 0;
export const BufferTooSmall: u64 = 1;
export const InvalidUnit: u64 = 2;
export const InvalidArgument: u64 = 3;
export const InvalidHandle: u64 = 4;
export const TypeMismatch: u64 = 5;
export const InvalidPhase: u64 = 6;
export const IllegalAction: u64 = 7;
export const AlreadySubmitted: u64 = 8;
export const Unsupported: u64 = 9;
export const NoProposal: u64 = 10;

// The VM runs one script at a time. Reuse the argument cells for scalar
// calls, returning the value before any subsequent call can overwrite it.
const cells: u64[] = [0, 0, 0];

export function read(op: u64, a: u64, b: u64 = 0, c: u64 = 0): u64 | undefined {
    cells[0] = a;
    cells[1] = b;
    cells[2] = c;
    if (__builtin_sys(op, cells) !== 0) return undefined;
    return cells[0];
}

export function scalar(op: u64, a: u64, b: u64 = 0): number | undefined {
    const result = read(op, a, b);
    return result === undefined ? undefined : __float(result);
}

export function operation(op: u64, actor: u64, skill: u64 = 0, aim: u64 = 0): u64 {
    cells[0] = actor;
    cells[1] = skill;
    cells[2] = aim;
    return __builtin_sys(op, cells);
}
