"""Plotting helpers.

Uses matplotlib when available (PNG); otherwise falls back to a tiny dependency-
free SVG line chart so a visual is always produced (e.g. in CI or on a fresh box
without matplotlib installed).
"""
from __future__ import annotations

from typing import Sequence

Series = tuple[str, str, Sequence[float], Sequence[float]]  # label, color, xs, ys


def _has_matplotlib() -> bool:
    try:
        import matplotlib  # noqa: F401
        return True
    except Exception:
        return False


def line_chart(basepath: str, title: str, xlabel: str, ylabel: str,
               series: list[Series], yrange: tuple[float, float] | None = None) -> str:
    """Write a line chart to basepath.(png|svg). Returns the path written."""
    if _has_matplotlib():
        return _matplotlib_chart(basepath + ".png", title, xlabel, ylabel, series, yrange)
    return _svg_chart(basepath + ".svg", title, xlabel, ylabel, series, yrange)


def _matplotlib_chart(path, title, xlabel, ylabel, series, yrange) -> str:
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt

    fig, ax = plt.subplots(figsize=(8, 4.5), dpi=110)
    for label, color, xs, ys in series:
        style = "--" if label.lower().startswith("commanded") else "-o"
        ax.plot(xs, ys, style, color=color, label=label, markersize=3, linewidth=1.6)
    ax.set_title(title)
    ax.set_xlabel(xlabel)
    ax.set_ylabel(ylabel)
    if yrange:
        ax.set_ylim(*yrange)
    ax.grid(True, alpha=0.3)
    ax.legend(loc="best", fontsize=8)
    fig.tight_layout()
    fig.savefig(path)
    plt.close(fig)
    return path


def _svg_chart(path, title, xlabel, ylabel, series, yrange, width=780, height=440) -> str:
    xs_all = [x for _, _, xs, _ in series for x in xs] or [0, 1]
    ys_all = [y for _, _, _, ys in series for y in ys] or [0, 1]
    xmin, xmax = min(xs_all), max(xs_all)
    ymin, ymax = yrange if yrange else (min(ys_all), max(ys_all))
    if xmax == xmin:
        xmax = xmin + 1
    if ymax == ymin:
        ymax = ymin + 1

    ml, mr, mt, mb = 64, 140, 44, 52
    pw, ph = width - ml - mr, height - mt - mb

    def sx(x: float) -> float:
        return ml + (x - xmin) / (xmax - xmin) * pw

    def sy(y: float) -> float:
        return mt + (1 - (y - ymin) / (ymax - ymin)) * ph

    p: list[str] = [
        f'<svg xmlns="http://www.w3.org/2000/svg" width="{width}" height="{height}" '
        f'viewBox="0 0 {width} {height}" font-family="sans-serif">',
        f'<rect width="{width}" height="{height}" fill="white"/>',
        f'<text x="{width/2:.0f}" y="24" font-size="16" text-anchor="middle" '
        f'font-weight="bold">{_esc(title)}</text>',
        f'<rect x="{ml}" y="{mt}" width="{pw}" height="{ph}" fill="none" stroke="#bbb"/>',
    ]

    # gridlines + tick labels
    for i in range(6):
        yv = ymin + (ymax - ymin) * i / 5
        yy = sy(yv)
        p.append(f'<line x1="{ml}" y1="{yy:.1f}" x2="{ml+pw}" y2="{yy:.1f}" stroke="#eee"/>')
        p.append(f'<text x="{ml-8}" y="{yy+4:.1f}" font-size="10" text-anchor="end">{yv:.2f}</text>')
    for i in range(6):
        xv = xmin + (xmax - xmin) * i / 5
        xx = sx(xv)
        p.append(f'<line x1="{xx:.1f}" y1="{mt}" x2="{xx:.1f}" y2="{mt+ph}" stroke="#eee"/>')
        p.append(f'<text x="{xx:.1f}" y="{mt+ph+16:.1f}" font-size="10" text-anchor="middle">{xv:.0f}</text>')

    p.append(f'<text x="{ml+pw/2:.0f}" y="{height-14}" font-size="11" text-anchor="middle">{_esc(xlabel)}</text>')
    p.append(f'<text x="16" y="{mt+ph/2:.0f}" font-size="11" text-anchor="middle" '
             f'transform="rotate(-90 16 {mt+ph/2:.0f})">{_esc(ylabel)}</text>')

    # series + legend
    for idx, (label, color, xs, ys) in enumerate(series):
        pts = " ".join(f"{sx(x):.1f},{sy(y):.1f}" for x, y in zip(xs, ys))
        dashed = ' stroke-dasharray="6 4"' if label.lower().startswith("commanded") else ""
        p.append(f'<polyline fill="none" stroke="{color}" stroke-width="2"{dashed} points="{pts}"/>')
        ly = mt + 8 + idx * 20
        p.append(f'<line x1="{ml+pw+16}" y1="{ly}" x2="{ml+pw+40}" y2="{ly}" stroke="{color}" stroke-width="3"/>')
        p.append(f'<text x="{ml+pw+46}" y="{ly+4}" font-size="11">{_esc(label)}</text>')

    p.append("</svg>")
    with open(path, "w") as f:
        f.write("\n".join(p))
    return path


def _esc(s: str) -> str:
    return s.replace("&", "&amp;").replace("<", "&lt;").replace(">", "&gt;")
