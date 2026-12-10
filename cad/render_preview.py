"""Render a 4-angle shaded CAD preview sheet of the AirGuard PTIT 3D enclosure."""
import os
import numpy as np
import trimesh
import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
from mpl_toolkits.mplot3d.art3d import Poly3DCollection

CAD_DIR = os.path.dirname(os.path.abspath(__file__))
OUT_PNG = os.path.abspath(os.path.join(CAD_DIR, "..", "docs", "images", "enclosure-3d-preview.png"))


def prep_tris_cols(mesh, base_rgb, dz=0.0, accent_z=None, accent_rgb=None):
    tris = mesh.triangles.copy()
    tris[:, :, 2] += dz
    norms = mesh.face_normals
    l1 = np.array([0.45, -0.55, 0.72])
    l1 /= np.linalg.norm(l1)
    l2 = np.array([-0.55, 0.45, 0.55])
    l2 /= np.linalg.norm(l2)
    inten = 0.42 + 0.50 * np.clip(norms @ l1, 0.0, 1.0) + 0.20 * np.clip(norms @ l2, 0.0, 1.0)
    cols = np.outer(inten, np.array(base_rgb))
    if accent_z is not None and accent_rgb is not None:
        mask = mesh.triangles_center[:, 2] > accent_z
        cols[mask] = np.outer(inten[mask], np.array(accent_rgb))
    return tris, np.clip(cols, 0.0, 1.0), norms


def draw_scene(ax, parts, elev, azim, title, zlim):
    # Compute camera view direction for clean backface culling (eliminates matplotlib painter artifacts)
    el = np.deg2rad(elev)
    az = np.deg2rad(azim)
    cam_dir = np.array([np.cos(el) * np.cos(az), np.cos(el) * np.sin(az), np.sin(el)])

    all_t, all_c, all_n = [], [], []
    for t, c, n in parts:
        keep = (n @ cam_dir) > -0.02
        all_t.append(t[keep])
        all_c.append(c[keep])
    tris = np.concatenate(all_t, axis=0)
    cols = np.concatenate(all_c, axis=0)

    # Sort remaining front-facing triangles back-to-front along camera ray
    centers = tris.mean(axis=1)
    order = np.argsort(centers @ cam_dir)
    tris = tris[order]
    cols = cols[order]

    poly = Poly3DCollection(tris, facecolors=cols, edgecolors="none", linewidths=0.0, zsort="average")
    ax.add_collection3d(poly)
    ax.view_init(elev=elev, azim=azim)
    ax.set_title(title, color="#e0f2fe", fontsize=11.5, fontweight="bold", pad=4)
    ax.set_xlim(-104, 104)
    ax.set_ylim(-74, 74)
    ax.set_zlim(0, zlim)
    ax.set_box_aspect((208, 148, zlim))
    ax.set_axis_off()


def main():
    body = trimesh.load(os.path.join(CAD_DIR, "airguard_ptit_body.stl"))
    lid = trimesh.load(os.path.join(CAD_DIR, "airguard_ptit_lid.stl"))

    fig = plt.figure(figsize=(16, 11.5), facecolor="#0b1220")
    fig.suptitle(
        "AirGuard PTIT 3D-Printable Enclosure (190 x 125 x 60 mm)  |  2 Separate Support-Free STL Parts",
        color="#f8fafc",
        fontsize=14.5,
        fontweight="bold",
        y=0.97,
    )

    b_tc = prep_tris_cols(body, [0.46, 0.53, 0.64], dz=0.0)
    l_exp = prep_tris_cols(lid, [0.36, 0.42, 0.52], dz=84.0, accent_z=3.65, accent_rgb=[0.95, 0.25, 0.23])
    l_top = prep_tris_cols(lid, [0.34, 0.40, 0.50], dz=0.0, accent_z=3.65, accent_rgb=[0.95, 0.25, 0.23])
    l_asm = prep_tris_cols(lid, [0.36, 0.42, 0.52], dz=56.5, accent_z=3.65, accent_rgb=[0.95, 0.25, 0.23])

    draw_scene(fig.add_subplot(2, 2, 1, projection="3d", facecolor="#111a2e"),
               [b_tc, l_exp], 25, -55, "1. Exploded View - Body + Separate PTIT Lid", 108)
    draw_scene(fig.add_subplot(2, 2, 2, projection="3d", facecolor="#111a2e"),
               [l_top], 89, -90, '2. Top Lid - PTIT Logo · OLED 0.96" · MQ-135 · DHT11 · Switch', 32)
    draw_scene(fig.add_subplot(2, 2, 3, projection="3d", facecolor="#111a2e"),
               [b_tc, l_asm], 22, -24, "3. Right-Front View - SFM-27 Side Buzzer + M3 Mounts", 78)
    draw_scene(fig.add_subplot(2, 2, 4, projection="3d", facecolor="#111a2e"),
               [b_tc, l_asm], 22, 146, "4. Rear-Left View - 5V/USB-C Port & 9 Cooling Vents", 78)

    plt.tight_layout(rect=[0, 0, 1, 0.94])
    os.makedirs(os.path.dirname(OUT_PNG), exist_ok=True)
    plt.savefig(OUT_PNG, dpi=150, facecolor=fig.get_facecolor())
    print("RENDERED_OK:", OUT_PNG)


if __name__ == "__main__":
    main()
