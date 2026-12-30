// Module helpers preserve the exact numeric interpretation of each argument.
// Strings travel as inline Unicode scalars, never as guest pointers.
export class LogValue {
    constructor(public readonly tag: u64, public readonly value: u64,
                public readonly message: string = "") {}
}
export function text(s: string): LogValue { return new LogValue(0, u64(s.length), s); }
export function signed(n: i64): LogValue { return new LogValue(1, u64(n)); }
export function unsignedValue(n: u64): LogValue { return new LogValue(2, n); }
export function floatValue(n: number): LogValue { return new LogValue(3, __bits(n)); }

export function debug(...parts: LogValue[]): u64 {
    const header = 1 + Math.floor((parts.length + 31) / 32);
    let size = header + parts.length;
    for (const part of parts) size += part.message.length;
    if (size > 4096) return 1;
    const data = new Array<u64>(size);
    data[0] = u64(parts.length);
    let pos = header;
    for (let i = 0; i < parts.length; ++i) {
        const part = parts[i];
        data[1 + Math.floor(i / 32)] |= part.tag << u64(2 * (i % 32));
        data[pos++] = part.value;
        for (let j = 0; j < part.message.length; ++j)
            data[pos++] = u64(part.message.charCodeAt(j));
    }
    return __builtin_sys(6, data);
}
