"""Regenerate the small transparent masks used by native EndImage controls."""
from pathlib import Path
import struct
import zlib


def rounded(x, y, width, radius):
    return (max(0, abs(x-width/2)-width/2+radius+1)**2 +
            max(0, abs(y-14)-13+radius)**2)**.5-radius


def pixel(x, y, style, on):
    width = 54 if style == "switch" else 28
    d = rounded(x, y, width, 4 if style == "box" else 13)
    if d > 0:
        return bytes(4)
    if d > -1.5:
        return bytes((190, 227, 255, 255))
    if style == "box":
        filled = on and ((6 <= x <= 12 and abs(y-x-5) < 2.5) or
                         (11 <= x <= 22 and abs(y+x-29) < 2.5))
    else:
        center = 40 if on and style == "switch" else 14
        filled = (on or style == "switch") and (x-center)**2+(y-14)**2 <= (49 if style == "radio" else 81)
    if filled:
        return bytes((56, 249, 255, 255) if on else (225, 231, 243, 255))
    return bytes((0, 37, 87, 255) if on else (26, 44, 70, 255))


def keycap_pixel(x, y):
    d = rounded(x, y, 28, 4)
    if d > 0:
        return bytes(4)
    return bytes((255, 255, 255, 235)) if d > -1.5 else bytes((0, 0, 0, 140))


def chunk(tag, data):
    return struct.pack(">I", len(data))+tag+data+struct.pack(">I", zlib.crc32(tag+data))


# The choice popup is 600 units wide with a ten-unit rim on each side.
# Ship one small stretch-free mask alongside the existing control artwork.
def search_pixel(x, y):
    d = (max(0, abs(x-310)-305)**2 + max(0, abs(y-22)-17)**2)**.5
    if d > 5:
        return bytes(4)
    if d > 3.7:
        return bytes((95, 221, 255, 255))
    # Magnifier and the divider before the result count.
    ring = abs(((x-21)**2+(y-20)**2)**.5-7.5)
    if ring <= 1.1 or (26 <= x <= 33 and abs(x-y-1) < 1.7):
        return bytes((117, 241, 255, 255))
    if 464 <= x < 465 and 10 < y < 34:
        return bytes((95, 148, 189, 255))
    return bytes((3, 22-int(y/4), 61-int(y/2), 250))


def preview_pixel(x, y):
    # Half-size frame. The rings fade into the caption and value strip.
    x, y = x*4, y*4
    edge = (max(0, abs(x-264)-254)**2 + max(0, abs(y-264)-254)**2)**.5
    if edge > 10:
        return bytes(4)
    if edge >= 8:
        return bytes((42, 54, 70, 244))
    if edge >= 6:
        return bytes((183, 213, 237, 245))
    if edge >= 4:
        return bytes((49, 90, 123, 250))
    if y == 448 and 24 <= x <= 504:
        return bytes((95, 157, 190, 244))
    radius = ((x-264)**2 + (y-212)**2)**.5
    fade = max(0, min(1, (410-y)/114))
    light = max(0, 1-radius/304)*fade
    accent = 0
    distance = min(abs(radius-r) for r in (175, 198, 217, 238, 256))
    if distance < 2:
        accent = int(6*(2-distance))*2*fade
    elif (int(x)*31+int(y)*73) % 694 == 0:
        accent = 50*fade
    return bytes((int(3+27*light+accent), int(16+93*light+accent),
                  int(34+123*light+accent), 248))


def tab_pixel(x, y, active):
    edge = min(x, 239.5-x, y, 79.5-y, (min(x, 239.5-x)+min(y, 79.5-y)-7)*.71)
    if edge < 0:
        return bytes(4)
    if active and y >= 75:
        return bytes((124, 248, 255, 255))
    if edge < 1.5:
        return bytes((110, 226, 255, 255) if active else (112, 157, 190, 220))
    glow = (y/80)**3
    if active:
        return bytes((9, int(74+83*glow), int(143+63*glow), 251))
    return bytes((12, int(34+13*glow), int(59+14*glow), 232))


def chevron_pixel(x, y):
    # Light core and dark outline remain legible on both stock value plates.
    x = abs(x-12)
    t = min(1, max(0, (x+13-y)/16))
    d = (x-8*t)**2 + (y-13+8*t)**2
    if d < 1.5:
        return bytes((229, 251, 255, 255))
    return bytes((9, 36, 71, 255)) if d < 6.25 else bytes(4)


def control_pixel(x, y, width, kind):
    # Coordinates in native row units. Leave a small inset on each side.
    if kind == "Pencil":
        along, across = x+y-12, abs(x-y)
        if (0 <= along <= 21 and across <= 4) or (23 <= along <= 26 and across <= 26-along):
            return bytes((213, 250, 255, 255))
        return bytes(4)
    if kind == "Hash":
        u, v = x-12+(y-12)*.18, y-12
        if (abs(abs(u)-4) < 1 and abs(v)<10) or (abs(abs(v)-3)<1 and abs(u)<9):
            return bytes((115, 231, 255, 255))
        return bytes(4)
    half = 23 if kind == "Input" else 20
    d = (max(0, abs(x-width/2)-width/2+5)**2 + max(0, abs(y-half)-half+5)**2)**.5
    if d > 5:
        return bytes(4)
    if d > 3.5:
        return bytes((162, 219, 255, 255))
    return bytes((17, 36, 61, 235))


def action_pixel(x, y, width, kind):
    # Fixed-size masks keep strokes round even inside the narrower preview list.
    x -= width
    y -= 24
    def line(ax, ay, bx, by):
        dx, dy = bx-ax, by-ay
        t = min(1, max(0, ((x-ax)*dx+(y-ay)*dy)/(dx*dx+dy*dy)))
        return (x-ax-dx*t)**2+(y-ay-dy*t)**2 <= 1.45

    def stroke(*points):
        return any(line(*a, *b) for a, b in zip(points, points[1:]))

    if kind == "Page" and -46 <= x <= -30 and abs(y) <= 12:
        if stroke((-43, -10), (-33, 0), (-43, 10)):
            return bytes((93, 247, 255, 255))
    if kind == "Folder" and -56 < x < -16 and abs(y) <= 14:
        if (stroke((-52, 10), (-52, -11), (-42, -11), (-37, -7), (-25, -7), (-25, -2)) or
                stroke((-52, 10), (-47, -2), (-20, -2), (-25, 10), (-52, 10))):
            return bytes((255, 220, 145, 255))
    return bytes(4)


def dialog_pixel(x,y,active):
    # Bleed over the native divider and feather into the selected row.
    if x<16:
        return bytes((1,23,76,int(255*min(1,x/10)))) if active else bytes(4)
    x,y=abs(x-276),y-24
    d=(max(0,x-231)**2+y*y)**.5
    if not active:
        if d>16: return bytes(4)
        if d>14.6 and (x<245 or abs(y)>1): return bytes((188,181,174,245))
        return bytes((49,64,88,246))
    star=abs(x-246)*.65+abs(y)
    if star<2.7 or 6<star<7.2: return bytes((245,253,255,255))
    if star<8: return bytes((58,166,255,255))
    if abs(x-231)**2+(abs(y)-17)**2<3: return bytes((255,255,255,255))
    if 16<d<17.6: return bytes((240,251,255,255))
    if d>=17.6:
        # Composite the halo against the selected row's navy background so the
        # game's animated value highlight cannot bleed through the corners.
        t=.9*max(0,1-(d-17.6)/6.4)**2
        return bytes((int(1+29*t),int(23+117*t),int(76+179*t),255))
    glow=(d/16)**4
    # Fine interlocking facets at the ends of the selected control.
    line=min(abs((x+y*slope)%period-period/2) for slope,period in ((.92,37),(-.46,43),(2.6,59)))
    facet=max(0,min(1,(x-102)/120))*max(0,1-line/1.5)
    return bytes((int(4+45*facet),int(48+52*glow+64*facet),int(147+90*glow+18*facet),255))


def generate():
    header = ["// Generated by tools/SettingArt.py", "#pragma once", "namespace settings::ui {"]
    def texture(name, w, h, sample):
        rows = b"".join(b"\0"+b"".join(sample(x/2, y/2) for x in range(2*w)) for y in range(2*h))
        data = (b"\x89PNG\r\n\x1a\n"+chunk(b"IHDR", struct.pack(">IIBBBBB", 2*w, 2*h, 8, 6, 0, 0, 0))+
                chunk(b"IDAT", zlib.compress(rows, 9))+chunk(b"IEND", b""))
        header.append(f"inline constexpr unsigned char {name}[]={{")
        for n in range(0, len(data), 24):
            header.append("    "+",".join(map(str, data[n:n+24]))+",")
        header.append("};")

    items = []
    for i, (style, on) in enumerate([("box", False), ("box", True), ("switch", False),
                                      ("switch", True), ("radio", False), ("radio", True)]):
        w = 54 if style == "switch" else 28
        texture(f"mark{i}", w, 28, lambda x, y: pixel(x, y, style, on))
        items.append(f"    {{mark{i},sizeof mark{i},{w}.f}},")
    texture("searchFrame", 620, 44, search_pixel)
    texture("searchCursor", 1, 1, lambda x, y: bytes((83, 249, 255, 255)))
    texture("previewFrame", 132, 132, preview_pixel)
    for mode, width in [("List", 520), ("Split", 299)]:
        texture("controlInput"+mode, width, 46, lambda x, y: control_pixel(x, y, width, "Input"))
        texture("action"+mode+"Page", width, 48,
                lambda x, y: action_pixel(x, y, width, "Page"))
    for state in ("Off", "On"):
        texture("dialog"+state, 536, 48, lambda x,y: dialog_pixel(x,y,state=="On"))
    for kind, width, height in (("Pencil", 24, 24),
                                ("Hash", 24, 24), ("Key", 84, 40)):
        texture("control"+kind, width, height,
                lambda x, y: control_pixel(x, y, width, kind))
    texture("dropdownDivider", 2, 28, lambda x, y: bytes((36, 68, 100, 190)) if x<1 else bytes((216, 241, 255, 210)))
    texture("dropdownChevron", 24, 18, chevron_pixel)
    # Crop the existing folder glyph to its own slot beside the Browse caption.
    texture("dialogFolder", 40, 28, lambda x, y: action_pixel(x, y+10, 56, "Folder"))
    texture("tabKeycap", 28, 28, keycap_pixel)
    texture("tabActive", 240, 80, lambda x, y: tab_pixel(x, y, True))
    texture("tabIdle", 240, 80, lambda x, y: tab_pixel(x, y, False))
    header.extend(["struct SettingArt { const unsigned char* bytes; int size; float width; };",
                   "inline constexpr SettingArt settingArt[]={", *items, "};", "}"])
    Path(__file__).resolve().parents[1].joinpath("src/SettingArt.h").write_text(
        "\n".join(header)+"\n", encoding="ascii", newline="\n")


if __name__ == "__main__":
    generate()
