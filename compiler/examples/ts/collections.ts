export function decide() {
    const scores = new Map<string,number>([["冰",2],["光",5]]);
    const cards = new Set([1, 2, 1]);
    scores.set("冰",4);
    let total = 0;
    scores.forEach((score, name) => {
        total += score;
        if (name === "冰") scores.set("铜",8);
    });
    for (const [key, score] of scores) total += key.length * score;
    for (const card of cards) total += card;
    cards.delete(1);
    return total + cards.size + (scores.get("土") ?? 4);
}
