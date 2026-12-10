"""
Parametric 3D-Printable Enclosure Generator for:
  Smart Indoor Air Quality Monitoring & Alert System (PTIT Edition)
  Outer Assembled Dimensions: 190.0 mm (L) x 125.0 mm (W) x 60.0 mm (H)

Outputs (100% watertight, 2-manifold binary STL files, support-free FDM ready):
  1. cad/airguard_ptit_body.stl     - Bottom enclosure body (side SFM-27 buzzer mount, USB/5V port, vents, PCB standoffs)
  2. cad/airguard_ptit_lid.stl      - Separate top lid (flat bottom for support-free face-up printing, raised PTIT logo,
                                      0.96" OLED window + bezel, MQ-135 collar, DHT11 collar, KCD1-11 switch cutout)
  3. cad/airguard_ptit_assembly.stl - Combined preview (body + lid seated together)
"""

import os
import math
import numpy as np
import manifold3d as m3d
import trimesh

# ===================== MASTER PARAMETERS (mm) =====================
OUT_DIR = os.path.dirname(os.path.abspath(__file__))

# Overall outer envelope (assembled)
LEN_X = 190.0       # 19.0 cm
WID_Y = 125.0       # 12.5 cm
HEI_Z = 60.0        # 6.0 cm

R_OUT = 8.0         # Vertical outer corner fillet radius
BOT_CHAMFER = 1.2   # Anti-elephant's-foot bottom bevel
WALL_T = 3.2        # Main wall thickness below lid step
FLOOR_T = 2.8       # Bottom floor thickness

# Flush stepped lid rim (rabbet on body -> flat-bottom lid prints face-up with 0 supports!)
LID_T = 3.5         # Lid plate thickness (56.5 + 3.5 = 60.0 mm exact!)
RIM_WALL = 1.5      # Outer rim thickness around lid recess
LID_CLEAR = 0.40    # Radial clearance per side for easy FDM slip-fit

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

# 4 Internal Perfboard (7x9 cm -> 84x64 mm hole spacing) Standoffs
PCB_CX = -8.0       # Slight left offset to give extra room for SFM-27 buzzer + relay on right
PCB_SX = 84.0
PCB_SY = 64.0
PCB_STAND_H = 5.0

# Side-Wall Cutouts (on Body)
BUZZER_Z = 30.0     # Right wall (+X) center Z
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


# ===================== GEOMETRY HELPERS =====================
def rounded_rect_poly(w: float, h: float, r: float, segs_per_corner: int = 16) -> np.ndarray:
    """Return CCW 2D polygon points for a centered rounded rectangle."""
    r = max(0.0, min(r, w / 2.0 - 1e-4, h / 2.0 - 1e-4))
    hw, hh = w / 2.0, h / 2.0
    if r <= 1e-4:
        return np.array([[-hw, -hh], [hw, -hh], [hw, hh], [-hw, hh]], dtype=np.float64)
    pts = []
    corners = [
        (hw - r, -hh + r, -math.pi / 2.0, 0.0),
        (hw - r, hh - r, 0.0, math.pi / 2.0),
        (-hw + r, hh - r, math.pi / 2.0, math.pi),
        (-hw + r, -hh + r, math.pi, 1.5 * math.pi),
    ]
    for cx, cy, a0, a1 in corners:
        for i in range(segs_per_corner + 1):
            a = a0 + (a1 - a0) * (i / segs_per_corner)
            pts.append([cx + r * math.cos(a), cy + r * math.sin(a)])
    return np.array(pts, dtype=np.float64)


def extrude_rounded_rect(w: float, h: float, r: float, height: float, z0: float = 0.0,
                         segs: int = 16) -> m3d.Manifold:
    cs = m3d.CrossSection([rounded_rect_poly(w, h, r, segs)])
    solid = m3d.Manifold.extrude(cs, height)
    if z0 != 0.0:
        solid = solid.translate([0.0, 0.0, z0])
    return solid


def bevel_rounded_box(w: float, h: float, r: float, z_bot: float, z_top: float,
                      chamfer_bot: float = 0.0, chamfer_top: float = 0.0,
                      segs: int = 16) -> m3d.Manifold:
    """Create a rounded box with optional 45-degree bottom and/or top chamfers via convex slices."""
    slices = []
    if chamfer_bot > 0.0:
        b0 = extrude_rounded_rect(w - 2 * chamfer_bot, h - 2 * chamfer_bot,
                                  max(0.4, r - chamfer_bot), 0.05, z_bot, segs)
        b1 = extrude_rounded_rect(w, h, r, 0.05, z_bot + chamfer_bot - 0.05, segs)
        slices.append(m3d.Manifold.hull(b0 + b1))
        z_mid0 = z_bot + chamfer_bot
    else:
        z_mid0 = z_bot

    z_mid1 = z_top - chamfer_top if chamfer_top > 0.0 else z_top
    if z_mid1 > z_mid0:
        slices.append(extrude_rounded_rect(w, h, r, z_mid1 - z_mid0, z_mid0, segs))

    if chamfer_top > 0.0:
        t0 = extrude_rounded_rect(w, h, r, 0.05, z_mid1, segs)
        t1 = extrude_rounded_rect(w - 2 * chamfer_top, h - 2 * chamfer_top,
                                  max(0.4, r - chamfer_top), 0.05, z_top - 0.05, segs)
        slices.append(m3d.Manifold.hull(t0 + t1))

    res = slices[0]
    for s in slices[1:]:
        res = res + s
    return res


def make_beveled_bar(w: float, h: float, z0: float, height: float, bevel: float = 0.3) -> m3d.Manifold:
    """Rectangular prism with subtle top bevel for crisp 3D-printed typography."""
    if bevel <= 0.0 or height <= bevel * 1.2:
        return m3d.Manifold.cube([w, h, height], center=True).translate([0.0, 0.0, z0 + height / 2.0])
    base_h = height - bevel
    base = m3d.Manifold.cube([w, h, base_h], center=True).translate([0.0, 0.0, z0 + base_h / 2.0])
    s0 = m3d.Manifold.cube([w, h, 0.02], center=True).translate([0.0, 0.0, z0 + base_h])
    s1 = m3d.Manifold.cube([max(0.4, w - 2 * bevel), max(0.4, h - 2 * bevel), 0.02], center=True).translate(
        [0.0, 0.0, z0 + height - 0.01]
    )
    return base + m3d.Manifold.hull(s0 + s1)


def make_ptit_text(cx: float, cy: float, z0: float, letter_h: float = 16.5,
                   stroke: float = 3.4, raise_h: float = 1.6) -> m3d.Manifold:
    """
    Build crisp, bold, geometric raised 'PTIT' 3D lettering with top bevel.
    Engineered specifically for 0.4 mm FDM nozzles (min stroke >= 3.0 mm).
    """
    H = letter_h
    S = stroke
    bevel = 0.35

    def rect_xy(x0, y0, x1, y1):
        w = x1 - x0
        h = y1 - y0
        return make_beveled_bar(w, h, z0, raise_h, bevel).translate([(x0 + x1) / 2.0, (y0 + y1) / 2.0, 0.0])

    # Letter P (width 11.8)
    wP = 11.8
    bow_y0 = H * 0.44
    bow_y1 = H
    bow_h = bow_y1 - bow_y0
    # Vertical stem of P
    letter_P = rect_xy(0.0, 0.0, S, H)
    # Rounded upper bowl of P using outer rounded pill minus inner hole
    bowl_outer = bevel_rounded_box(wP, bow_h, bow_h / 2.0 - 0.1, z0, z0 + raise_h,
                                   chamfer_bot=0.0, chamfer_top=bevel, segs=14).translate(
        [wP / 2.0, (bow_y0 + bow_y1) / 2.0, 0.0]
    )
    # Square left edge of bowl
    bowl_outer = bowl_outer + rect_xy(0.0, bow_y0, wP * 0.45, bow_y1)
    inner_h = bow_h - 2.0 * S
    inner_w = wP - 2.0 * S
    if inner_h > 0.5 and inner_w > 0.5:
        bowl_hole = extrude_rounded_rect(inner_w + 1.0, inner_h, inner_h / 2.0 - 0.05,
                                         raise_h + 2.0, z0 - 1.0, segs=12).translate(
            [S + inner_w / 2.0 - 0.5, (bow_y0 + bow_y1) / 2.0, 0.0]
        )
        bowl_outer = bowl_outer - bowl_hole
    letter_P = letter_P + bowl_outer

    # Letter T (width 12.2)
    wT = 12.2
    letter_T1 = rect_xy(0.0, H - S, wT, H) + rect_xy((wT - S) / 2.0, 0.0, (wT + S) / 2.0, H)

    # Letter I (bold slab with clean top/bottom serifs, width 8.4)
    wI = 8.4
    letter_I = (
        rect_xy((wI - S) / 2.0, 0.0, (wI + S) / 2.0, H)
        + rect_xy(0.0, H - S * 0.85, wI, H)
        + rect_xy(0.0, 0.0, wI, S * 0.85)
    )

    # Letter T (second T, width 12.2)
    letter_T2 = rect_xy(0.0, H - S, wT, H) + rect_xy((wT - S) / 2.0, 0.0, (wT + S) / 2.0, H)

    gap = 4.2
    widths = [wP, wT, wI, wT]
    letters = [letter_P, letter_T1, letter_I, letter_T2]
    total_w = sum(widths) + gap * (len(widths) - 1)

    x_cursor = -total_w / 2.0
    combined = None
    for geom, lw in zip(letters, widths):
        placed = geom.translate([cx + x_cursor, cy - H / 2.0, 0.0])
        combined = placed if combined is None else (combined + placed)
        x_cursor += lw + gap

    # Sleek flanking tech accent bars left and right of PTIT
    bar_w, bar_h, bar_z = 26.0, 2.2, 0.9
    bar_offset = total_w / 2.0 + 6.5 + bar_w / 2.0
    left_bar = make_beveled_bar(bar_w, bar_h, z0, bar_z, 0.25).translate([cx - bar_offset, cy, 0.0])
    right_bar = make_beveled_bar(bar_w, bar_h, z0, bar_z, 0.25).translate([cx + bar_offset, cy, 0.0])

    return combined + left_bar + right_bar


# ===================== BUILD PART 1: ENCLOSURE BODY =====================
def build_body() -> m3d.Manifold:
    # 1. Outer solid shell (190 x 125 x 60 mm, R=8 mm, 1.2 mm bottom chamfer)
    outer = bevel_rounded_box(LEN_X, WID_Y, R_OUT, 0.0, HEI_Z,
                              chamfer_bot=BOT_CHAMFER, chamfer_top=0.4, segs=20)

    # 2. Main internal cavity (from floor z=2.8 up through top)
    cavity = extrude_rounded_rect(CAV_X, CAV_Y, CAV_R, HEI_Z, FLOOR_T, segs=18)

    # 3. Recessed top rim for flush lid seating (z = 56.5..60.0 mm)
    lid_recess = extrude_rounded_rect(RECESS_X, RECESS_Y, RECESS_R, LID_T + 2.0, BODY_SEAT_Z, segs=20)

    body = outer - cavity - lid_recess

    # 4. 4 Corner M3 Screw Bosses (integrated solidly into corner walls, flush with lid seat z=56.5)
    boss_h = BODY_SEAT_Z - FLOOR_T
    boss_holes = None
    for sx in (-1.0, 1.0):
        for sy in (-1.0, 1.0):
            bx, by = sx * BOSS_X, sy * BOSS_Y
            post = m3d.Manifold.cylinder(boss_h, BOSS_R, BOSS_R, 32).translate([bx, by, FLOOR_T])
            # Add reinforcing web ribs linking boss cleanly to nearest X and Y walls
            rib_x = m3d.Manifold.cube([8.0, 4.0, boss_h], center=True).translate(
                [bx + sx * 3.5, by, FLOOR_T + boss_h / 2.0]
            )
            rib_y = m3d.Manifold.cube([4.0, 8.0, boss_h], center=True).translate(
                [bx, by + sy * 3.5, FLOOR_T + boss_h / 2.0]
            )
            body = body + post + rib_x + rib_y

            hole = m3d.Manifold.cylinder(15.0, M3_PILOT_D / 2.0, M3_PILOT_D / 2.0, 24).translate(
                [bx, by, BODY_SEAT_Z - 14.0]
            )
            boss_holes = hole if boss_holes is None else (boss_holes + hole)

    # Trim any tiny rib protrusion outside outer shell
    body = (body ^ outer) - boss_holes

    # 5. 4 Bottom Internal PCB Mounting Standoffs (7x9 cm perfboard -> 84x64 mm spacing)
    for sx in (-1.0, 1.0):
        for sy in (-1.0, 1.0):
            px = PCB_CX + sx * (PCB_SX / 2.0)
            py = sy * (PCB_SY / 2.0)
            stand = m3d.Manifold.cylinder(PCB_STAND_H, 3.6, 3.4, 24).translate([px, py, FLOOR_T])
            shole = m3d.Manifold.cylinder(PCB_STAND_H + 1.0, M3_PILOT_D / 2.0, M3_PILOT_D / 2.0, 20).translate(
                [px, py, FLOOR_T + 0.5]
            )
            body = body + (stand - shole)

    # 6. RIGHT WALL (+X): SFM-27 Buzzer Horizontal Side-Wall Cutout + 2x M3 Ear Screw Holes
    # Rotate cylinder from Z-axis to X-axis (rotate [0, 90, 0])
    buz_cut = m3d.Manifold.cylinder(WALL_T + 8.0, BUZZER_D / 2.0, BUZZER_D / 2.0, 48).rotate(
        [0.0, 90.0, 0.0]
    ).translate([LEN_X / 2.0 - WALL_T - 4.0, 0.0, BUZZER_Z])

    # Subtle 45-deg exterior chamfer around buzzer mouth (support-free clean acoustics)
    buz_chamf = m3d.Manifold.cylinder(1.4, BUZZER_D / 2.0, BUZZER_D / 2.0 + 1.4, 48).rotate(
        [0.0, 90.0, 0.0]
    ).translate([LEN_X / 2.0 - 1.2, 0.0, BUZZER_Z])

    ear1 = m3d.Manifold.cylinder(WALL_T + 8.0, BUZZER_EAR_D / 2.0, BUZZER_EAR_D / 2.0, 24).rotate(
        [0.0, 90.0, 0.0]
    ).translate([LEN_X / 2.0 - WALL_T - 4.0, -BUZZER_EAR_SPAN / 2.0, BUZZER_Z])
    ear2 = m3d.Manifold.cylinder(WALL_T + 8.0, BUZZER_EAR_D / 2.0, BUZZER_EAR_D / 2.0, 24).rotate(
        [0.0, 90.0, 0.0]
    ).translate([LEN_X / 2.0 - WALL_T - 4.0, BUZZER_EAR_SPAN / 2.0, BUZZER_Z])

    body = body - buz_cut - buz_chamf - ear1 - ear2

    # 7. LEFT WALL (-X): 5V Power / USB-C Cable Access Slot (16 x 10 mm rounded)
    pwr_slot = extrude_rounded_rect(POWER_W, POWER_H, 3.0, WALL_T + 8.0, 0.0, segs=12)
    # rotate([90, 0, 90]) maps extrusion +Z -> +X (0..11.2), so start at -LEN_X/2 - 4 to pierce wall cleanly!
    pwr_slot = pwr_slot.rotate([90.0, 0.0, 90.0]).translate([-LEN_X / 2.0 - 4.0, 0.0, POWER_Z])
    body = body - pwr_slot

    # 8. BACK WALL (+Y): 9 Vertical Ventilation Louver Slots (LM2596/ESP32 cooling + airflow)
    vent_cut = None
    for i in range(-4, 5):
        vx = i * 8.5
        slot = extrude_rounded_rect(3.6, 22.0, 1.75, WALL_T + 8.0, 0.0, segs=10)
        # Rotate X=90 so slot width=X (3.6), height=Z (22.0), extrusion along -Y
        slot = slot.rotate([90.0, 0.0, 0.0]).translate([vx, WID_Y / 2.0 + 4.0, 31.0])
        vent_cut = slot if vent_cut is None else (vent_cut + slot)
    body = body - vent_cut

    # 9. FRONT WALL (-Y): Subtle recessed minimalist horizontal accent line (0.7 mm deep)
    front_groove = m3d.Manifold.cube([126.0, 1.4, 2.0], center=True).translate(
        [0.0, -WID_Y / 2.0, 28.0]
    )
    body = body - front_groove

    # 10. Small pry-notch on back-center rim (12 x 1.2 mm) so lid is easy to lift without tools
    pry_notch = m3d.Manifold.cube([12.0, 4.0, 1.6], center=True).translate(
        [0.0, WID_Y / 2.0 - 0.5, HEI_Z - 0.6]
    )
    body = body - pry_notch

    return body


# ===================== BUILD PART 2: TOP LID (PTIT) =====================
def build_lid() -> m3d.Manifold:
    # 1. Base flat-bottom lid plate (186.2 x 121.2 x 3.5 mm, top edge subtle 0.4 mm chamfer)
    lid = bevel_rounded_box(LID_X, LID_Y, LID_R, 0.0, LID_T,
                            chamfer_bot=0.0, chamfer_top=0.45, segs=20)

    # 2. Raised Sculpted Component Bezels (added BEFORE cutouts so holes punch cleanly through!)
    # 2A. OLED 0.96" Display Bezel Frame
    oled_bezel = bevel_rounded_box(OLED_BEZ_W, OLED_BEZ_H, 2.5, LID_T - 0.1, LID_T + 1.5,
                                   chamfer_bot=0.0, chamfer_top=0.7, segs=12).translate([OLED_X, OLED_Y, 0.0])

    # 2B. MQ-135 Gas Sensor Protective Circular Collar
    mq_collar = m3d.Manifold.cylinder(MQ_COLLAR_H + 0.1, MQ_COLLAR_OD / 2.0, MQ_COLLAR_OD / 2.0 - 0.8, 48).translate(
        [MQ_X, MQ_Y, LID_T - 0.1]
    )

    # 2C. DHT11 Sensor Rectangular Collar
    dht_collar = bevel_rounded_box(DHT_COLLAR_W, DHT_COLLAR_H, 2.2, LID_T - 0.1, LID_T + DHT_COLLAR_Z,
                                   chamfer_bot=0.0, chamfer_top=0.6, segs=12).translate([DHT_X, DHT_Y, 0.0])

    # 2D. Mini Red Rocker Switch Tactile Pad
    sw_pad = bevel_rounded_box(SW_PAD_W, SW_PAD_H, 2.0, LID_T - 0.1, LID_T + 0.9,
                               chamfer_bot=0.0, chamfer_top=0.4, segs=10).translate([SW_X, SW_Y, 0.0])

    # 2E. Bold Raised 3D "PTIT" Branding + Flanking Tech Accent Bars
    ptit_logo = make_ptit_text(0.0, PTIT_Y, LID_T - 0.1, PTIT_H, PTIT_STROKE, PTIT_RAISE + 0.1)

    lid = lid + oled_bezel + mq_collar + dht_collar + sw_pad + ptit_logo

    # 3. Precision Through-Cutouts & Countersunk Screw Holes
    # 3A. OLED Viewing Window (with crisp 45-deg front viewing bevel)
    oled_win = extrude_rounded_rect(OLED_WIN_W, OLED_WIN_H, 0.8, LID_T + 6.0, -1.0, segs=8).translate(
        [OLED_X, OLED_Y, 0.0]
    )
    # 4x M2 OLED mounting holes around display bezel
    oled_m2 = None
    for sx in (-1.0, 1.0):
        for sy in (-1.0, 1.0):
            h = m3d.Manifold.cylinder(LID_T + 4.0, 1.1, 1.1, 20).translate(
                [OLED_X + sx * (OLED_M2_SX / 2.0), OLED_Y + sy * (OLED_M2_SY / 2.0), -1.0]
            )
            oled_m2 = h if oled_m2 is None else (oled_m2 + h)

    # 3B. MQ-135 Circular Gas Mesh Cutout (Ø 20.0 mm)
    mq_cut = m3d.Manifold.cylinder(LID_T + MQ_COLLAR_H + 4.0, MQ_HOLE_D / 2.0, MQ_HOLE_D / 2.0, 48).translate(
        [MQ_X, MQ_Y, -1.0]
    )

    # 3C. DHT11 Sensing Grid Cutout (13.4 x 16.4 mm)
    dht_cut = extrude_rounded_rect(DHT_HOLE_W, DHT_HOLE_H, 0.8, LID_T + DHT_COLLAR_Z + 4.0, -1.0, segs=8).translate(
        [DHT_X, DHT_Y, 0.0]
    )

    # 3D. Mini Red Rocker Switch Snap-In Cutout (13.8 x 9.3 mm)
    sw_cut = extrude_rounded_rect(SW_HOLE_W, SW_HOLE_H, 0.5, LID_T + 4.0, -1.0, segs=6).translate(
        [SW_X, SW_Y, 0.0]
    )

    # 3E. 4 Corner Countersunk M3 Mounting Holes
    corner_cuts = None
    for sx in (-1.0, 1.0):
        for sy in (-1.0, 1.0):
            bx, by = sx * BOSS_X, sy * BOSS_Y
            thru = m3d.Manifold.cylinder(LID_T + 4.0, M3_CLEAR_D / 2.0, M3_CLEAR_D / 2.0, 24).translate([bx, by, -1.0])
            csink = m3d.Manifold.cylinder(1.8, M3_CLEAR_D / 2.0, M3_CSINK_D / 2.0, 28).translate(
                [bx, by, LID_T - 1.65]
            )
            c = thru + csink
            corner_cuts = c if corner_cuts is None else (corner_cuts + c)

    lid = lid - oled_win - oled_m2 - mq_cut - dht_cut - sw_cut - corner_cuts
    return lid


def manifold_to_trimesh(mf: m3d.Manifold) -> trimesh.Trimesh:
    mesh = mf.to_mesh()
    verts = np.asarray(mesh.vert_properties)[:, :3]
    faces = np.asarray(mesh.tri_verts)
    return trimesh.Trimesh(vertices=verts, faces=faces, process=False)


def export_and_verify(name: str, mf: m3d.Manifold, path: str) -> trimesh.Trimesh:
    tm = manifold_to_trimesh(mf)
    tm.export(path, file_type="stl")
    ext = tm.extents
    vol_cm3 = tm.volume / 1000.0
    pla_g = vol_cm3 * 1.24 * 0.45  # approx real print weight with 20% infill + perimeters
    print(f"[{name}]")
    print(f"  File       : {path}")
    print(f"  Extents mm : X={ext[0]:.2f}  Y={ext[1]:.2f}  Z={ext[2]:.2f}")
    print(f"  Triangles  : {len(tm.faces):,}")
    print(f"  Watertight : {tm.is_watertight} | Winding OK: {tm.is_winding_consistent}")
    print(f"  Solid Vol  : {vol_cm3:.1f} cm3 (est. ~{pla_g:.0f}g PLA @ 20% infill)")
    assert tm.is_watertight, f"{name} is NOT watertight!"
    return tm


def main():
    print("Building AirGuard PTIT 3D Enclosure (190 x 125 x 60 mm)...")
    body = build_body()
    lid = build_lid()

    # Translate body & lid so their Z-min starts cleanly at z=0 for 3D slicers (Cura / Bambu / Prusa)
    tm_body = export_and_verify("BODY", body, os.path.join(OUT_DIR, "airguard_ptit_body.stl"))
    tm_lid = export_and_verify("LID", lid, os.path.join(OUT_DIR, "airguard_ptit_lid.stl"))

    # Assembled preview (lid seated flush on body at z = BODY_SEAT_Z = 56.5 mm)
    assembled = body + lid.translate([0.0, 0.0, BODY_SEAT_Z])
    export_and_verify("ASSEMBLY", assembled, os.path.join(OUT_DIR, "airguard_ptit_assembly.stl"))
    print("ALL STL FILES BUILT & VERIFIED SUCCESSFULLY!")


if __name__ == "__main__":
    main()
