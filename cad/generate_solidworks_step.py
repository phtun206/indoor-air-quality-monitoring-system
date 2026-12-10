"""
True Analytical B-Rep CAD Solid Generator (STEP AP214 for SolidWorks / Fusion 360 / Inventor)
Project: Smart Indoor Air Quality Monitoring & Alert System (PTIT Edition)
Outer Assembled Dimensions: 190.0 mm (L) x 125.0 mm (W) x 60.0 mm (H)

Generates 100% genuine analytical B-Rep solid models (planes, cylinders, cones, fillets —
ZERO triangle mesh faceting) in exact millimeter (mm) units:
  1. cad/airguard_ptit_body.step      - Single-body SolidWorks part (Bottom enclosure body, flat floor)
  2. cad/airguard_ptit_lid.step       - Single-body SolidWorks part (Separate PTIT top lid)
  3. cad/airguard_ptit_assembly.step  - Multi-part SolidWorks assembly (Body + Lid mated together)

Run with uv (Python 3.12 + CadQuery/OpenCascade):
  uv run --python 3.12 --with cadquery python cad/generate_solidworks_step.py
"""

import os
import cadquery as cq
from OCP.BRepAdaptor import BRepAdaptor_Surface
from OCP.GeomAbs import (
    GeomAbs_Plane,
    GeomAbs_Cylinder,
    GeomAbs_Cone,
    GeomAbs_Torus,
    GeomAbs_Sphere,
    GeomAbs_BSplineSurface,
)
from OCP.TopExp import TopExp_Explorer
from OCP.TopAbs import TopAbs_FACE
from OCP.TopoDS import TopoDS

# ===================== MASTER PARAMETERS (mm) =====================
OUT_DIR = os.path.dirname(os.path.abspath(__file__))

# Overall outer envelope (assembled: 190 x 125 x 60 mm)
LEN_X = 190.0       # 19.0 cm
WID_Y = 125.0       # 12.5 cm
HEI_Z = 60.0        # 6.0 cm

R_OUT = 8.0         # Vertical outer corner fillet radius
BOT_CHAMFER = 1.2   # Anti-elephant's-foot bottom bevel
TOP_CHAMFER = 0.4   # Subtle top outer rim bevel
WALL_T = 3.2        # Main wall thickness below lid step
FLOOR_T = 2.8       # Bottom floor thickness (100% flat interior floor)

# Flush stepped lid rim (rabbet on body -> flat-bottom lid seats flush at z=60.0 mm)
LID_T = 3.5         # Lid plate thickness (56.5 + 3.5 = 60.0 mm exact)
RIM_WALL = 1.5      # Outer rim thickness around lid recess
LID_CLEAR = 0.40    # Radial clearance per side for clean FDM / mechanical fit

BODY_SEAT_Z = HEI_Z - LID_T                         # 56.5 mm
RECESS_X = LEN_X - 2.0 * RIM_WALL                   # 187.0 mm
RECESS_Y = WID_Y - 2.0 * RIM_WALL                   # 122.0 mm
RECESS_R = R_OUT - RIM_WALL                         # 6.5 mm

LID_X = RECESS_X - 2.0 * LID_CLEAR                  # 186.2 mm
LID_Y = RECESS_Y - 2.0 * LID_CLEAR                  # 121.2 mm
LID_R = RECESS_R - LID_CLEAR                        # 6.1 mm

CAV_X = LEN_X - 2.0 * WALL_T                        # 183.6 mm
CAV_Y = WID_Y - 2.0 * WALL_T                        # 118.6 mm
CAV_R = R_OUT - WALL_T                              # 4.8 mm

# 4 Corner M3 Lid Screw Bosses
BOSS_X = 84.2
BOSS_Y = 51.7
BOSS_R = 4.6
M3_PILOT_D = 2.8
M3_CLEAR_D = 3.4
M3_CSINK_D = 6.4

# Side-Wall Cutouts (on Body)
BUZZER_Z = 30.0     # Right wall (+X) SFM-27 buzzer center Z
BUZZER_D = 23.8     # SFM-27 round speaker housing (OD 23.0 mm + 0.8 mm clearance)
BUZZER_EAR_SPAN = 30.0  # Exact SFM-27 ear screw center-to-center distance
BUZZER_EAR_D = 3.3

POWER_Z = 13.0      # Left wall (-X) 5V / USB-C cable port
POWER_W = 16.0
POWER_H = 10.0

# Top Lid Component Layout (centered at 0,0)
PTIT_Y = 39.0
PTIT_H = 16.5
PTIT_STROKE = 3.4
PTIT_RAISE = 1.6

OLED_X, OLED_Y = 0.0, 3.0
OLED_WIN_W, OLED_WIN_H = 26.0, 15.6     # Active 0.96" SSD1306 viewing area
OLED_BEZ_W, OLED_BEZ_H = 32.0, 21.6
OLED_M2_SX, OLED_M2_SY = 23.0, 23.5     # Standard 0.96" I2C OLED M2 mounting holes

MQ_X, MQ_Y = -56.0, -6.0
MQ_HOLE_D = 20.0    # Standard MQ-135 metal mesh base (19.0 mm + 1.0 mm clearance)
MQ_COLLAR_OD = 27.0
MQ_COLLAR_H = 2.2

DHT_X, DHT_Y = 56.0, -6.0
DHT_HOLE_W, DHT_HOLE_H = 13.4, 16.4     # Blue DHT11 sensing grid (12.5 x 15.5 mm + clearance)
DHT_COLLAR_W, DHT_COLLAR_H = 19.6, 22.6
DHT_COLLAR_Z = 1.8

SW_X, SW_Y = 0.0, -35.0
SW_HOLE_W, SW_HOLE_H = 13.8, 9.3        # Mini red KCD1-11 rocker switch snap-in cutout
SW_PAD_W, SW_PAD_H = 19.6, 15.0


# ===================== B-REP GEOMETRY HELPERS =====================
def rounded_box(w: float, h: float, r: float, z0: float, height: float,
                chamfer_bot: float = 0.0, chamfer_top: float = 0.0) -> cq.Workplane:
    """Create a true analytical B-Rep rounded box with optional 45-deg bottom/top chamfers."""
    wp = cq.Workplane("XY").workplane(offset=z0).rect(w, h).extrude(height)
    if r > 1e-4:
        wp = wp.edges("|Z").fillet(r)
    if chamfer_bot > 1e-4:
        wp = wp.faces("<Z").edges().chamfer(chamfer_bot)
    if chamfer_top > 1e-4:
        wp = wp.faces(">Z").edges().chamfer(chamfer_top)
    return wp


def make_beveled_bar(w: float, h: float, z0: float, height: float, bevel: float = 0.3) -> cq.Workplane:
    wp = cq.Workplane("XY").workplane(offset=z0).rect(w, h).extrude(height)
    if bevel > 1e-4 and height > bevel * 1.3:
        wp = wp.faces(">Z").edges().chamfer(bevel)
    return wp


def make_ptit_logo(cx: float, cy: float, z0: float, letter_h: float = 16.5,
                   stroke: float = 3.4, raise_h: float = 1.6) -> cq.Workplane:
    """
    Build crisp, bold, geometric analytical B-Rep raised 'PTIT' 3D lettering + flanking accent bars.
    Every letter is unified first and top-beveled cleanly for SolidWorks & FDM 3D printing.
    """
    H = letter_h
    S = stroke
    bevel = 0.35

    def box_xy(x0: float, y0: float, x1: float, y1: float) -> cq.Workplane:
        return (
            cq.Workplane("XY")
            .workplane(offset=z0)
            .center((x0 + x1) / 2.0, (y0 + y1) / 2.0)
            .rect(x1 - x0, y1 - y0)
            .extrude(raise_h)
        )

    # Letter P (width 11.8 mm): clean single-contour right-rounded bowl + stem, zero sliver edges
    wP = 11.8
    bow_y0 = H * 0.44
    bow_y1 = H
    bow_h = bow_y1 - bow_y0
    bowl_r = bow_h / 2.0 - 0.15
    bowl_outer = (
        cq.Workplane("XY")
        .workplane(offset=z0)
        .center(wP / 2.0, (bow_y0 + bow_y1) / 2.0)
        .rect(wP, bow_h)
        .extrude(raise_h)
        .edges(">X and |Z")
        .fillet(bowl_r)
    )
    inner_h = bow_h - 2.0 * S
    inner_w = wP - 2.0 * S
    if inner_h > 0.5 and inner_w > 0.5:
        bowl_hole = (
            cq.Workplane("XY")
            .workplane(offset=z0 - 1.0)
            .center(S + inner_w / 2.0, (bow_y0 + bow_y1) / 2.0)
            .rect(inner_w, inner_h)
            .extrude(raise_h + 2.0)
            .edges(">X and |Z")
            .fillet(inner_h / 2.0 - 0.1)
        )
        bowl_outer = bowl_outer.cut(bowl_hole)
    letter_P = box_xy(0.0, 0.0, S, H).union(bowl_outer, clean=True).faces(">Z").edges().chamfer(0.28)

    # Letter T (width 12.2 mm)
    wT = 12.2
    letter_T1 = (
        box_xy(0.0, H - S, wT, H)
        .union(box_xy((wT - S) / 2.0, 0.0, (wT + S) / 2.0, H), clean=True)
        .faces(">Z")
        .edges()
        .chamfer(bevel)
    )

    # Letter I (bold slab with clean top/bottom serifs, width 8.4 mm)
    wI = 8.4
    letter_I = (
        box_xy((wI - S) / 2.0, 0.0, (wI + S) / 2.0, H)
        .union(box_xy(0.0, H - S * 0.85, wI, H), clean=True)
        .union(box_xy(0.0, 0.0, wI, S * 0.85), clean=True)
        .faces(">Z")
        .edges()
        .chamfer(bevel)
    )

    # Second Letter T
    letter_T2 = (
        box_xy(0.0, H - S, wT, H)
        .union(box_xy((wT - S) / 2.0, 0.0, (wT + S) / 2.0, H), clean=True)
        .faces(">Z")
        .edges()
        .chamfer(bevel)
    )

    gap = 4.2
    widths = [wP, wT, wI, wT]
    letters = [letter_P, letter_T1, letter_I, letter_T2]
    total_w = sum(widths) + gap * (len(widths) - 1)

    x_cursor = -total_w / 2.0
    combined = None
    for geom, lw in zip(letters, widths):
        placed = geom.translate((cx + x_cursor, cy - H / 2.0, 0.0))
        combined = placed if combined is None else combined.union(placed)
        x_cursor += lw + gap

    # Flanking tech accent bars left and right of PTIT
    bar_w, bar_h, bar_z = 26.0, 2.2, 0.9
    bar_offset = total_w / 2.0 + 6.5 + bar_w / 2.0
    left_bar = make_beveled_bar(bar_w, bar_h, z0, bar_z, 0.25).translate((cx - bar_offset, cy, 0.0))
    right_bar = make_beveled_bar(bar_w, bar_h, z0, bar_z, 0.25).translate((cx + bar_offset, cy, 0.0))

    return combined.union(left_bar).union(right_bar)


# ===================== BUILD PART 1: ENCLOSURE BODY =====================
def build_body() -> cq.Workplane:
    # 1. Outer solid shell (190 x 125 x 60 mm, R=8 mm corners, 1.2 mm bottom bevel, 0.4 mm top bevel)
    outer = rounded_box(LEN_X, WID_Y, R_OUT, 0.0, HEI_Z,
                        chamfer_bot=BOT_CHAMFER, chamfer_top=TOP_CHAMFER)

    # 2. Main internal cavity (flat interior floor at z = 2.8 mm, no center PCB standoffs)
    cavity = rounded_box(CAV_X, CAV_Y, CAV_R, FLOOR_T, HEI_Z)

    # 3. Recessed top rim for flush lid seating (z = 56.5..60.0 mm)
    lid_recess = rounded_box(RECESS_X, RECESS_Y, RECESS_R, BODY_SEAT_Z, LID_T + 2.0)

    body = outer.cut(cavity).cut(lid_recess)

    # 4. 4 Corner M3 Screw Bosses integrated into corner walls (flush with lid seat z=56.5 mm)
    boss_h = BODY_SEAT_Z - FLOOR_T
    boss_solids = None
    boss_holes = None
    for sx in (-1.0, 1.0):
        for sy in (-1.0, 1.0):
            bx, by = sx * BOSS_X, sy * BOSS_Y
            post = (
                cq.Workplane("XY")
                .workplane(offset=FLOOR_T)
                .center(bx, by)
                .circle(BOSS_R)
                .extrude(boss_h)
            )
            rib_x = (
                cq.Workplane("XY")
                .workplane(offset=FLOOR_T)
                .center(bx + sx * 3.5, by)
                .rect(8.0, 4.0)
                .extrude(boss_h)
            )
            rib_y = (
                cq.Workplane("XY")
                .workplane(offset=FLOOR_T)
                .center(bx, by + sy * 3.5)
                .rect(4.0, 8.0)
                .extrude(boss_h)
            )
            corner_boss = post.union(rib_x).union(rib_y)
            boss_solids = corner_boss if boss_solids is None else boss_solids.union(corner_boss)

            hole = (
                cq.Workplane("XY")
                .workplane(offset=BODY_SEAT_Z - 14.0)
                .center(bx, by)
                .circle(M3_PILOT_D / 2.0)
                .extrude(15.0)
            )
            boss_holes = hole if boss_holes is None else boss_holes.union(hole)

    # Intersect boss ribs cleanly with outer shell so nothing protrudes outside, then drill M3 pilots
    boss_solids = boss_solids.intersect(outer)
    body = body.union(boss_solids).cut(boss_holes)

    # 5. RIGHT WALL (+X): SFM-27 Horizontal Buzzer Cutout (Ø23.8 mm) + 1.4 mm chamfer + 2x M3 Ear Holes
    # On YZ plane: local X = global Y, local Y = global Z, normal = +X
    buz_cut = (
        cq.Workplane("YZ")
        .workplane(offset=LEN_X / 2.0 - WALL_T - 4.0)
        .center(0.0, BUZZER_Z)
        .circle(BUZZER_D / 2.0)
        .extrude(WALL_T + 8.0)
    )
    # 45-degree acoustic chamfer cone around outer buzzer mouth (from x=LEN_X/2 - 1.2 to LEN_X/2 + 0.2)
    buz_chamf = (
        cq.Workplane("YZ")
        .workplane(offset=LEN_X / 2.0 - 1.2)
        .center(0.0, BUZZER_Z)
        .circle(BUZZER_D / 2.0)
        .workplane(offset=1.4)
        .circle(BUZZER_D / 2.0 + 1.4)
        .loft(ruled=True)
    )
    ear1 = (
        cq.Workplane("YZ")
        .workplane(offset=LEN_X / 2.0 - WALL_T - 4.0)
        .center(-BUZZER_EAR_SPAN / 2.0, BUZZER_Z)
        .circle(BUZZER_EAR_D / 2.0)
        .extrude(WALL_T + 8.0)
    )
    ear2 = (
        cq.Workplane("YZ")
        .workplane(offset=LEN_X / 2.0 - WALL_T - 4.0)
        .center(BUZZER_EAR_SPAN / 2.0, BUZZER_Z)
        .circle(BUZZER_EAR_D / 2.0)
        .extrude(WALL_T + 8.0)
    )
    body = body.cut(buz_cut).cut(buz_chamf).cut(ear1).cut(ear2)

    # 6. LEFT WALL (-X): 5V Power / USB-C Cable Access Slot (16 x 10 mm, R=3.0 mm)
    pwr_slot = (
        cq.Workplane("YZ")
        .workplane(offset=-LEN_X / 2.0 - 4.0)
        .center(0.0, POWER_Z)
        .rect(POWER_W, POWER_H)
        .extrude(WALL_T + 8.0)
        .edges("|X")
        .fillet(3.0)
    )
    body = body.cut(pwr_slot)

    # 7. BACK WALL (+Y): 9 Vertical Ventilation Louver Slots (3.6 x 22.0 mm, R=1.75 mm)
    # On XZ plane: local X = global X, local Y = global Z, normal = -Y (so positive extrude goes -Y)
    vent_cut = None
    for i in range(-4, 5):
        vx = i * 8.5
        slot = (
            cq.Workplane("XZ")
            .workplane(offset=-(WID_Y / 2.0 + 4.0))
            .center(vx, 31.0)
            .rect(3.6, 22.0)
            .extrude(WALL_T + 8.0)
            .edges("|Y")
            .fillet(1.75)
        )
        vent_cut = slot if vent_cut is None else vent_cut.union(slot)
    body = body.cut(vent_cut)

    # 8. FRONT WALL (-Y): Minimalist Recessed Horizontal Accent Groove (126 x 2.0 mm, 0.7 mm deep)
    front_groove = (
        cq.Workplane("XY")
        .workplane(offset=27.0)
        .center(0.0, -WID_Y / 2.0)
        .rect(126.0, 1.4)
        .extrude(2.0)
    )
    body = body.cut(front_groove)

    # 9. Rear Rim Pry-Notch (12 x 1.6 mm at back top rim for tool-free lid opening)
    pry_notch = (
        cq.Workplane("XY")
        .workplane(offset=HEI_Z - 1.4)
        .center(0.0, WID_Y / 2.0 - 0.5)
        .rect(12.0, 4.0)
        .extrude(1.6)
    )
    body = body.cut(pry_notch)

    return body


# ===================== BUILD PART 2: TOP LID (PTIT) =====================
def build_lid() -> cq.Workplane:
    # 1. Flat-bottom lid plate (186.2 x 121.2 x 3.5 mm, R=6.1 mm, top bevel 0.45 mm)
    lid = rounded_box(LID_X, LID_Y, LID_R, 0.0, LID_T, chamfer_bot=0.0, chamfer_top=0.45)

    # 2. Raised Sculpted Component Bezels (added before cutouts so holes cut cleanly through)
    # 2A. OLED 0.96" Display Bezel Frame
    oled_bezel = (
        rounded_box(OLED_BEZ_W, OLED_BEZ_H, 2.5, LID_T - 0.1, 1.6, chamfer_bot=0.0, chamfer_top=0.7)
        .translate((OLED_X, OLED_Y, 0.0))
    )

    # 2B. MQ-135 Gas Sensor Protective Tapered Circular Collar
    mq_collar = (
        cq.Workplane("XY")
        .workplane(offset=LID_T - 0.1)
        .center(MQ_X, MQ_Y)
        .circle(MQ_COLLAR_OD / 2.0)
        .workplane(offset=MQ_COLLAR_H + 0.1)
        .circle(MQ_COLLAR_OD / 2.0 - 0.8)
        .loft(ruled=True)
    )

    # 2C. DHT11 Rectangular Sensor Collar
    dht_collar = (
        rounded_box(DHT_COLLAR_W, DHT_COLLAR_H, 2.2, LID_T - 0.1, DHT_COLLAR_Z + 0.1,
                    chamfer_bot=0.0, chamfer_top=0.6)
        .translate((DHT_X, DHT_Y, 0.0))
    )

    # 2D. Mini Red Rocker Switch Tactile Pad
    sw_pad = (
        rounded_box(SW_PAD_W, SW_PAD_H, 2.0, LID_T - 0.1, 1.0, chamfer_bot=0.0, chamfer_top=0.4)
        .translate((SW_X, SW_Y, 0.0))
    )

    # 2E. Bold Raised 3D "— PTIT —" Logo
    ptit_logo = make_ptit_logo(0.0, PTIT_Y, LID_T - 0.1, PTIT_H, PTIT_STROKE, PTIT_RAISE + 0.1)

    lid = lid.union(oled_bezel).union(mq_collar).union(dht_collar).union(sw_pad).union(ptit_logo)

    # 3. Precision Through-Cutouts & Countersunk Screw Holes
    # 3A. OLED Active Window + 4x M2 Mounting Holes
    oled_win = (
        rounded_box(OLED_WIN_W, OLED_WIN_H, 0.8, -1.0, LID_T + 6.0)
        .translate((OLED_X, OLED_Y, 0.0))
    )
    oled_m2 = None
    for sx in (-1.0, 1.0):
        for sy in (-1.0, 1.0):
            h = (
                cq.Workplane("XY")
                .workplane(offset=-1.0)
                .center(OLED_X + sx * (OLED_M2_SX / 2.0), OLED_Y + sy * (OLED_M2_SY / 2.0))
                .circle(1.1)
                .extrude(LID_T + 4.0)
            )
            oled_m2 = h if oled_m2 is None else oled_m2.union(h)

    # 3B. MQ-135 Circular Gas Mesh Cutout (Ø 20.0 mm)
    mq_cut = (
        cq.Workplane("XY")
        .workplane(offset=-1.0)
        .center(MQ_X, MQ_Y)
        .circle(MQ_HOLE_D / 2.0)
        .extrude(LID_T + MQ_COLLAR_H + 4.0)
    )

    # 3C. DHT11 Sensing Grid Cutout (13.4 x 16.4 mm)
    dht_cut = (
        rounded_box(DHT_HOLE_W, DHT_HOLE_H, 0.8, -1.0, LID_T + DHT_COLLAR_Z + 4.0)
        .translate((DHT_X, DHT_Y, 0.0))
    )

    # 3D. Mini Red Rocker Switch Snap-In Cutout (13.8 x 9.3 mm)
    sw_cut = (
        rounded_box(SW_HOLE_W, SW_HOLE_H, 0.5, -1.0, LID_T + 4.0)
        .translate((SW_X, SW_Y, 0.0))
    )

    # 3E. 4 Corner Countersunk M3 Mounting Holes (Ø3.4 mm thru + Ø6.4 mm conical csink)
    corner_cuts = None
    for sx in (-1.0, 1.0):
        for sy in (-1.0, 1.0):
            bx, by = sx * BOSS_X, sy * BOSS_Y
            thru = (
                cq.Workplane("XY")
                .workplane(offset=-1.0)
                .center(bx, by)
                .circle(M3_CLEAR_D / 2.0)
                .extrude(LID_T + 4.0)
            )
            csink = (
                cq.Workplane("XY")
                .workplane(offset=LID_T - 1.65)
                .center(bx, by)
                .circle(M3_CLEAR_D / 2.0)
                .workplane(offset=1.8)
                .circle(M3_CSINK_D / 2.0)
                .loft(ruled=True)
            )
            c = thru.union(csink)
            corner_cuts = c if corner_cuts is None else corner_cuts.union(c)

    lid = lid.cut(oled_win).cut(oled_m2).cut(mq_cut).cut(dht_cut).cut(sw_cut).cut(corner_cuts)
    return lid


# ===================== EXPORT & ANALYTICAL B-REP VERIFICATION =====================
def inspect_step(label: str, path: str, expected_solids: int):
    reloaded = cq.importers.importStep(path)
    solids = reloaded.solids().vals()
    bb = reloaded.val().BoundingBox()
    vol_cm3 = sum(s.Volume() for s in solids) / 1000.0
    all_valid = all(s.isValid() for s in solids)

    # Count analytical surface types to prove true B-Rep CAD solid
    counts = {"Plane": 0, "Cylinder": 0, "Cone": 0, "Torus": 0, "BSpline": 0, "Other": 0}
    exp = TopExp_Explorer(reloaded.val().wrapped, TopAbs_FACE)
    while exp.More():
        face = TopoDS.Face_s(exp.Current())
        surf_type = BRepAdaptor_Surface(face).GetType()
        if surf_type == GeomAbs_Plane:
            counts["Plane"] += 1
        elif surf_type == GeomAbs_Cylinder:
            counts["Cylinder"] += 1
        elif surf_type == GeomAbs_Cone:
            counts["Cone"] += 1
        elif surf_type == GeomAbs_Torus:
            counts["Torus"] += 1
        elif surf_type == GeomAbs_BSplineSurface:
            counts["BSpline"] += 1
        else:
            counts["Other"] += 1
        exp.Next()

    size_kb = os.path.getsize(path) / 1024.0
    print(f"[{label}]")
    print(f"  File       : {path} ({size_kb:.1f} KB)")
    print(f"  Extents mm : X={bb.xlen:.2f}  Y={bb.ylen:.2f}  Z={bb.zlen:.2f}")
    print(f"  Bounds mm  : X=[{bb.xmin:.2f}, {bb.xmax:.2f}] Y=[{bb.ymin:.2f}, {bb.ymax:.2f}] Z=[{bb.zmin:.2f}, {bb.zmax:.2f}]")
    print(f"  Solids     : {len(solids)} (expected {expected_solids}) | Valid B-Rep: {all_valid} | Vol: {vol_cm3:.2f} cm3")
    print(f"  Faces      : {counts}")
    assert len(solids) == expected_solids, f"{label}: Expected {expected_solids} solid(s), got {len(solids)}"
    assert all_valid, f"{label}: Invalid B-Rep solid detected!"


def main():
    print("Building True Analytical B-Rep SolidWorks STEP Files (190 x 125 x 60 mm)...")
    body = build_body()
    lid = build_lid()

    body_path = os.path.join(OUT_DIR, "airguard_ptit_body.step")
    lid_path = os.path.join(OUT_DIR, "airguard_ptit_lid.step")
    asm_path = os.path.join(OUT_DIR, "airguard_ptit_assembly.step")

    cq.exporters.export(body, body_path, exportType="STEP")
    cq.exporters.export(lid, lid_path, exportType="STEP")

    # Multi-part colored SolidWorks Assembly (opens as 2 separate parts in SolidWorks!)
    asm = cq.Assembly(name="AirGuard_PTIT_Enclosure")
    asm.add(body, name="AirGuard_PTIT_Body", loc=cq.Location((0.0, 0.0, 0.0)),
            color=cq.Color(0.24, 0.27, 0.33, 1.0))
    asm.add(lid, name="AirGuard_PTIT_Lid", loc=cq.Location((0.0, 0.0, BODY_SEAT_Z)),
            color=cq.Color(0.35, 0.39, 0.46, 1.0))
    asm.export(asm_path, exportType="STEP")

    # Verify STEP unit header & reload all 3 files with OpenCascade
    for p in (body_path, lid_path, asm_path):
        with open(p, "r", encoding="utf-8", errors="ignore") as f:
            txt = f.read()
        assert "SI_UNIT(.MILLI.,.METRE.)" in txt, f"Missing millimeter SI_UNIT in {p}!"

    inspect_step("BODY (.step)", body_path, expected_solids=1)
    inspect_step("LID (.step)", lid_path, expected_solids=1)
    inspect_step("ASSEMBLY (.step)", asm_path, expected_solids=2)
    print("ALL SOLIDWORKS STEP AP214 FILES BUILT & VERIFIED IN MILLIMETERS (mm)!")


if __name__ == "__main__":
    main()
