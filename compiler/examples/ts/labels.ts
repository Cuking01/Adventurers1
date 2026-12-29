function score(label: string) {
    if (!label.startsWith("Inter.") || !label.endsWith("镇")) return -1;
    return label.substring(3, 6).length + label.indexOf("冰");
}

export function decide() {
    let label = "Inter.";
    const parts = ["阳光", "加", "冰", "镇"];
    for (const part of parts) label += part;
    let count = 0;
    for (const letter of label) {
        if (letter === ".") continue;
        ++count;
    }
    const weight = Math.max(1, Math.sqrt(9), Math.round(2.5));
    return Math.floor(score(label) * weight + count + label.slice(-1).length + 6.5 % 4);
}
