// The desktop client uses the same catalogs. A complete variant takes
// precedence over the parent skill, including effects with separate artwork.
function iconId(skills, school, name) {
    const entries = skills[school];
    if (!entries) return;
    name = name.replace(/\((持续伤害|Dot)\)/g, "(DOT)");
    if (entries[name]) return entries[name].Icon;
    const parts = name.replaceAll("(DOT)", "").split("·");
    while (parts.length) {
        const key = parts.join("·");
        const entry = entries[key] ?? skills.common[key];
        if (entry) return entry.Icon;
        parts.pop();
    }
}

const images = new Map();
function loadImage(url) {
    if (!images.has(url)) {
        const image = new Image();
        image.src = url;
        images.set(url, image.decode().then(() => image));
    }
    return images.get(url);
}

async function catalog(name) {
    const response = await fetch("./" + name + ".json");
    if (!response.ok) throw new Error(name);
    return response.json();
}

export async function loadSkillIcons() {
    const [skills, legacy, season, equipment] = await Promise.all(
        ["skill_icons50", "icons", "season50_icons", "equipment50_icons"].map(catalog),
    );
    skills.tx = { ...legacy[0], ...skills.tx };
    skills.mw = { ...legacy[1], ...skills.mw };

    return (school, name) => {
        const id = iconId(skills, school, name);
        if (!id) return null;
        const cell = season[id] ?? equipment[id];
        const url = cell === undefined ? "./icons/" + id + ".png"
            : season[id] !== undefined ? "./season50_icons.png" : "./equipment50_icons.png";
        const canvas = document.createElement("canvas");
        canvas.width = canvas.height = 48;
        canvas.setAttribute("aria-hidden", "true");
        loadImage(url).then((image) => {
            // Match IconArtwork's inset for both 48px atlas cells and loose PNGs.
            const size = cell === undefined ? image.naturalWidth : 48;
            const columns = image.naturalWidth / size;
            const x = ((cell ?? 0) % columns) * size;
            const y = Math.floor((cell ?? 0) / columns) * size;
            const inset = Math.round(size * 0.105);
            const side = size - inset * 2;
            canvas.getContext("2d").drawImage(image, x + inset, y + inset, side, side, 0, 0, 48, 48);
        }).catch(() => canvas.remove());
        return canvas;
    };
}
