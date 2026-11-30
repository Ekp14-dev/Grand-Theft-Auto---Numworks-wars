#!/usr/bin/env python3
"""
Convertit la VRAIE carte officielle de GTA Chinatown Wars (assets/map.png)
en grille 128x128 (src/map_liberty.h) pour NumGTA CW !
"""
import pathlib
import sys
from PIL import Image

MAP_W, MAP_H = 128, 128


def classify_pixel(r: int, g: int, b: int, x: int, y: int) -> int:
    # Masque le logo (haut-droite) et la legende (bas-droite) -> eau
    if x > 84 and y < 44:
        return 0
    if x > 84 and y > 86:
        return 0

    # Eau bleu-gris de la carte officielle GTA CW (b nettement superieur a r)
    if b > r + 14 and b > 120:
        return 0

    lum = (r + g + b) // 3
    # Batiments blancs / tres clairs
    if lum > 185:
        if x < 42 and y > 82:
            return 9   # Chinatown (Algonquin sud)
        if x < 42:
            return 10  # Gratte-ciel Algonquin
        return 8       # Batiments Broker / Dukes / Bohan

    # Routes et ponts (gris moyen)
    if 95 <= lum <= 185:
        return 5

    # Parcs, terrains, pistes (gris fonce)
    return 1


def main():
    src = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else "assets/map.png")
    if not src.exists():
        print(f"Image {src} absente.")
        return

    img = Image.open(src).convert("RGB").resize((MAP_W, MAP_H), Image.Resampling.BILINEAR)
    px = img.load()

    out = pathlib.Path("src/map_liberty.h")
    with out.open("w", encoding="utf-8") as f:
        f.write("#ifndef MAP_LIBERTY_H\n#define MAP_LIBERTY_H\n#include <stdint.h>\n\n")
        f.write(f"#define MAP_W {MAP_W}\n#define MAP_H {MAP_H}\n#define TILE_SZ 24\n")
        f.write("enum { T_WATER=0, T_GRASS, T_SAND, T_ROAD_H, T_ROAD_V, T_ROAD_X, T_BRIDGE, T_RUNWAY, T_BLDG_GRAY, T_BLDG_RED, T_BLDG_BLUE, T_BLDG_GOLD };\n\n")
        f.write(f"static const uint8_t lc_map[{MAP_H}][{MAP_W}] = {{\n")
        for y in range(MAP_H):
            row = [str(classify_pixel(*px[x, y], x, y)) for x in range(MAP_W)]
            f.write("  {" + ",".join(row) + "},\n")
        f.write("};\n\n")
        f.write("static void build_liberty_city(void) {}\n")
        f.write("static inline int is_solid_tile(int tx, int ty) {\n")
        f.write("  if (tx < 0 || ty < 0 || tx >= MAP_W || ty >= MAP_H) return 1;\n")
        f.write("  uint8_t t = lc_map[ty][tx];\n")
        f.write("  return (t == T_WATER || t >= T_BLDG_GRAY);\n}\n#endif\n")
    print(f"Vraie carte GTA Chinatown Wars convertie depuis {src} -> {out} !")


if __name__ == "__main__":
    main()
