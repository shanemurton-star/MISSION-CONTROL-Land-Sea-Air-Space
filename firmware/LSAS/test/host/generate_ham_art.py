"""Generate code-native RF overview artwork and compact LVGL title fonts.

Uses the project's existing Montserrat fonts (no new font dependency).
Run with bundled Python/Pillow, then render the SVGs with render_ham_art.cjs.
"""
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont
import math

ROOT = Path(__file__).resolve().parents[2]
ASSETS = ROOT / "main/assets"
FONTS = ROOT / "managed_components/lvgl__lvgl"
BOLD = FONTS / "tests/src/test_files/fonts/Montserrat-Bold.ttf"


def font(symbol, size, width_scale=1, *, font_path=None, weight=None, width=None, latin=False, line_metrics=None):
    face = ImageFont.truetype(str(font_path or BOLD), size)
    if weight is not None:
        face.set_variation_by_axes([weight] + ([width] if width is not None else []))
    ascent, descent = line_metrics or face.getmetrics()
    bitmap = bytearray()
    descriptors = ["{0}"]
    codes=list(range(32,127)) + (list(range(160,256))+[0x2013,0x2014,0x2026,0x2212] if latin else [])
    for code in codes:
        char = chr(code)
        left, top, right, bottom = face.getbbox(char, anchor="ls")
        w, h = right-left, bottom-top
        glyph = Image.new("L", (max(w, 1), max(h, 1)))
        ImageDraw.Draw(glyph).text((-left, -top), char, font=face, fill=255, anchor="ls")
        if width_scale != 1 and w:
            w = max(1, round(w*width_scale))
            glyph = glyph.resize((w, max(h, 1)), Image.Resampling.LANCZOS)
        offset = len(bitmap)
        values = [round(v/17) for v in glyph.getdata()] if h and w else []
        for i in range(0, len(values), 2):
            bitmap.append((values[i] << 4) | (values[i+1] if i+1 < len(values) else 0))
        advance = round(face.getlength(char)*width_scale*16)
        descriptors.append(f"{{.bitmap_index={offset},.adv_w={advance},.box_w={w},.box_h={h},.ofs_x={round(left*width_scale)},.ofs_y={-bottom}}}")
    data = ',\n'.join(','.join(str(v) for v in bitmap[i:i+24]) for i in range(0,len(bitmap),24))
    cmaps=["{.range_start=32,.range_length=95,.glyph_id_start=1,.type=LV_FONT_FMT_TXT_CMAP_FORMAT0_TINY}"]
    if latin:
        cmaps.append("{.range_start=160,.range_length=96,.glyph_id_start=96,.type=LV_FONT_FMT_TXT_CMAP_FORMAT0_TINY}")
        for i,code in enumerate([0x2013,0x2014,0x2026,0x2212]):
            cmaps.append(f"{{.range_start={code},.range_length=1,.glyph_id_start={192+i},.type=LV_FONT_FMT_TXT_CMAP_FORMAT0_TINY}}")
    return f'''static const uint8_t {symbol}_bits[] = {{ {data} }};
static const lv_font_fmt_txt_glyph_dsc_t {symbol}_glyphs[] = {{ {','.join(descriptors)} }};
static const lv_font_fmt_txt_cmap_t {symbol}_map[] = {{ {','.join(cmaps)} }};
static const lv_font_fmt_txt_dsc_t {symbol}_dsc = {{.glyph_bitmap={symbol}_bits,.glyph_dsc={symbol}_glyphs,.cmaps={symbol}_map,.cmap_num={len(cmaps)},.bpp=4}};
const lv_font_t {symbol} = {{.get_glyph_dsc=lv_font_get_glyph_dsc_fmt_txt,.get_glyph_bitmap=lv_font_get_bitmap_fmt_txt,.line_height={ascent+descent},.base_line={descent},.dsc=&{symbol}_dsc}};
'''


colors = ["#ffb900", "#00bfff", "#14ef70", "#be55ff", "#ff493c", "#00e1ec", "#ffe119", "#00c5ff"]
# Shared visual weight: keep the artwork family easy to tune together.
ICON_STROKE = 2.5
HEAVY_STROKE = 4.5
DETAIL_STROKE = 1.75
GLOW_BLUR = 1.6
GLOW_OPACITY = 0.22
icons = []
sun = '<circle cx="50" cy="37" r="18"/>'
for i in range(8):
    a = i*math.pi/4
    sun += f'<path d="M{50+27*math.cos(a):.2f} {37+27*math.sin(a):.2f} L{50+36*math.cos(a):.2f} {37+36*math.sin(a):.2f}"/>'
icons.append(sun)
icons.append(''.join(f'<rect x="{14+i*15}" y="{62-h}" width="10" height="{h}" rx="1"/>' for i,h in enumerate([17,27,38,48,60])))
icons.append('<path d="M10 59h23M21 13l-12 20h7L6 48h12v16h6V48h12L26 33h7z"/><path d="M36 61l21-36 12 19 9-12 18 29z M49 39l8-14 8 12 M65 50l4-6 7 7"/>')
icons.append('<path d="M49 16Q32 4 12 11v46q20-6 37 7 17-13 37-7V11Q66 4 49 16v48M12 17H6v46q24-6 43 7 19-13 43-7V17h-6"/>')
icons.append('<path d="M8 63Q46-31 92 63M8 63Q57 17 92 63M8 63Q28 2 49 16M28 51Q51 7 74 38" stroke-dasharray="5 5"/><path d="M8 63l1-9 7 5M92 63l-2-9-7 5"/><circle cx="49" cy="16" r="3"/><circle cx="28" cy="51" r="3"/><circle cx="74" cy="38" r="3"/>')
icons.append('<circle cx="50" cy="29" r="8"/><path d="M50 37L38 67h24L50 37M42 55h16M43 46h14M31 13q-15 15 0 32M23 5q-24 24 0 48M69 13q15 15 0 32M77 5q24 24 0 48"/>')
icons.append(f'<circle cx="43" cy="29" r="24"/><path d="M61 47l26 22" stroke-width="{HEAVY_STROKE}"/>')
icons.append('<path d="M50 60S24 36 24 23a26 26 0 0152 0c0 13-26 37-26 37z"/><circle cx="50" cy="23" r="9"/><path d="M35 57c-26 2-22 13 15 13s41-11 15-13M40 62c-12 2-8 5 10 5s22-3 10-5"/>')
for i, (paths, color) in enumerate(zip(icons, colors)):
    svg = f'''<svg xmlns="http://www.w3.org/2000/svg" width="112" height="78" viewBox="-6 -3 112 78">
<defs><filter id="glow" x="-60%" y="-60%" width="220%" height="220%"><feGaussianBlur stdDeviation="{GLOW_BLUR}"/></filter></defs>
<g fill="none" stroke="{color}" color="{color}" stroke-width="{ICON_STROKE}" stroke-linecap="round" stroke-linejoin="round"><g filter="url(#glow)" opacity="{GLOW_OPACITY}">{paths}</g>{paths}</g></svg>'''
    (ASSETS/f"ham_tile_{i}.svg").write_text(svg)
# Shared application fonts are generated exclusively by generate_mission_home.py.
print("Generated eight SVG icons and three LVGL A4 fonts")

mission_icons = [
    '<circle cx="34" cy="25" r="14"/><path d="M34 3v-5M12 25H5M17 8l-5-5M51 8l5-5M57 24h7M16 42l-5 5"/><path d="M26 62H78a13 13 0 000-26 21 21 0 00-40-4 16 16 0 00-12 30z" fill="#06110e"/>',
    f'<path d="M13 45l35-11 39 11-13 18H28zM27 40V24h40v15M35 24V13h20v11M48 13V3M12 69q9-8 18 0 9 8 18 0 9-8 18 0 9 8 18 0M48 35v23"/><path d="M34 31h5m5 0h5m5 0h5" stroke-width="{DETAIL_STROKE}"/>',
    f'<path d="M47 7q3-6 6 0l3 22 35 20v7L56 46l-1 16 10 7v4L50 69l-15 4v-4l10-7-1-16L9 56v-7l35-20z" stroke-width="{DETAIL_STROKE}"/>',
    '<g transform="rotate(-27 50 37)"><path d="M38 23h24v27H38z"/><path d="M5 20h26v31H5zM69 20h26v31H69zM18 20v31M82 20v31M5 35h26M69 35h26M31 35h7M62 35h7M50 50v12M43 62h14"/><path d="M44 11q6-8 12 0M40 5q10-12 20 0"/></g>',
    icons[5],
]
mission_colors = [colors[0], colors[1], colors[2], colors[3], colors[5]]
for i, (paths, color) in enumerate(zip(mission_icons, mission_colors)):
    svg = f'''<svg xmlns="http://www.w3.org/2000/svg" width="112" height="78" viewBox="-6 -3 112 78"><defs><filter id="glow" x="-60%" y="-60%" width="220%" height="220%"><feGaussianBlur stdDeviation="{GLOW_BLUR}"/></filter></defs><g fill="none" stroke="{color}" color="{color}" stroke-width="{ICON_STROKE}" stroke-linecap="round" stroke-linejoin="round"><g filter="url(#glow)" opacity="{GLOW_OPACITY}">{paths}</g>{paths}</g></svg>'''
    (ASSETS/f"mission_tile_{i}.svg").write_text(svg)
print("Generated five matching Mission Overview SVG icons")
