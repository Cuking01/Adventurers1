// Both the stable array handle and the nested object end up above 0xffff.
const data = new Array<number>(65536);
const high = { tail: [41], data: data };

function main() {
    high.data[65535] = 1;
    gc.collect();
    return high.tail[0] + high.data[65535];
}
