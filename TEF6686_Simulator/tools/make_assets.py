"""Haalt lettertypes, pictogrammen, kleuren en teksten uit de firmware voor het virtuele display. Zie setup.py."""
import base64, json, re
from pathlib import Path


def make(firmware: Path, target: Path):
    read = lambda name: (firmware / "src" / name).read_text(encoding="utf-8")

    def array(text, name):
        body = re.search(r"\b" + name + r"\[\] PROGMEM = \{(.*?)\};", text, re.S)[1]
        return bytes(int(x, 16) for x in re.findall(r"0x([0-9A-Fa-f]{1,2})\b", re.sub(r"//.*", "", body)))

    b64 = lambda data: base64.b64encode(data).decode()
    fonts = {"16": ("FONT16.h", "FONT16"), "28": ("FONT28.h", "FONT28"), "48": ("FONT48DEC.h", "FONT48"), "freq": ("FREQFONT.h", "FREQFONT3")}
    icons = {m[1]: [int(m[2]), int(m[3])] for m in re.finditer(r"(\w+)\[\];\s*// (\d+) x (\d+)", read("icons.h"))}
    source = read("icons.cpp")
    for name, (w, h) in icons.items():
        data = array(source, name)
        assert len(data) == w * h, name
        icons[name] = [w, h, b64(data)]

    # Kleuren van het standaardthema
    constants = read("constants.h")
    named = {n: int(v, 16) for n, v in re.findall(r"#define (\w+)\s+0x([0-9A-F]{4})\b", constants)}
    theme, colors = read("gui.cpp"), {}
    first = theme[theme.index("PrimaryColor = Yellow;"):]
    for name, value in re.findall(r"(\w+Color\w*) = (\w+);", first[:first.index("break;")]):
        rgb = named.get(value)
        if rgb is None:
            colors[name] = colors[value]
        else:
            r, g, b = rgb >> 11, rgb >> 5 & 63, rgb & 31
            colors[name] = f"rgb({r * 255 // 31},{g * 255 // 63},{b * 255 // 31})"

    # Programmatypes, Engels en Nederlands: tekst 228 is type 0
    pty = re.findall(r'"([^"]*)", // (\d+)', read("language.h"))
    def types(first):
        start = next(i for i, (text, n) in enumerate(pty) if text == first and n == "228")
        return [text for text, _ in pty[start:start + 32]]
    data = {"fonts": {k: b64(array(read(f), n)) for k, (f, n) in fonts.items()}, "icons": icons, "colors": colors, "pty": types("None"), "ptyNl": types("Niet gedefinieerd")}
    target.write_text("// Gemaakt door tools/make_assets.py uit de firmware (GPL-3.0), niet met de hand wijzigen\nconst ASSETS = "
                      + json.dumps(data, ensure_ascii=False) + ";\n", encoding="utf-8")


if __name__ == "__main__":
    root = Path(__file__).resolve().parent.parent
    make(root / "../Arduino/TEF6686_ESP32", root / "public/display-assets.js")
