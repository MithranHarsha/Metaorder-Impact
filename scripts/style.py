"""Shared look for every figure.

Colours are assigned by the job they do, in a fixed order, and the set was
checked for colour-vision separation rather than chosen by eye. Three
categorical slots is the cap: the fourth puts yellow next to orange, which is
not separable in a scatter. Where a series colour sits below 3:1 against the
page it carries a direct label as well, so identity never rests on colour
alone.
"""

from __future__ import annotations

import matplotlib as mpl

# Categorical: identity. Fixed order, never cycled.
BLUE = "#2a78d6"
ORANGE = "#eb6834"
AQUA = "#1baf7a"
CATEGORICAL = (BLUE, ORANGE, AQUA)

# Sequential: magnitude. One hue, light to dark - never a rainbow.
SEQUENTIAL = ("#b3cff0", "#86b4e6", "#5a99dc", "#2a78d6", "#1f5aa0", "#143c6b")

SURFACE = "#fcfcfb"
INK = "#0b0b0b"
INK_SECONDARY = "#52514e"
INK_MUTED = "#8a8982"
GRID = "#e4e3df"
REFERENCE = "#9b9a93"  # y = x and other guides: recessive, never a series colour


def apply() -> None:
    mpl.rcParams.update(
        {
            "figure.facecolor": SURFACE,
            "axes.facecolor": SURFACE,
            "savefig.facecolor": SURFACE,
            "font.size": 9,
            "axes.titlesize": 10,
            "axes.labelsize": 9,
            "axes.labelcolor": INK_SECONDARY,
            "axes.edgecolor": GRID,
            "axes.linewidth": 0.8,
            "axes.titlecolor": INK,
            "axes.spines.top": False,
            "axes.spines.right": False,
            "axes.grid": True,
            "axes.axisbelow": True,
            "grid.color": GRID,
            "grid.linewidth": 0.6,
            "xtick.color": INK_SECONDARY,
            "ytick.color": INK_SECONDARY,
            "xtick.labelsize": 8,
            "ytick.labelsize": 8,
            "xtick.direction": "out",
            "ytick.direction": "out",
            "legend.frameon": False,
            "legend.fontsize": 8,
            "lines.linewidth": 1.6,
            "lines.markersize": 5.5,
            "figure.dpi": 160,
            "savefig.dpi": 160,
            "savefig.bbox": "tight",
        }
    )


def label_last(ax, x, y, text, color, dx=4, dy=0) -> None:
    """Direct-label a series at its last point, which is what the relief rule
    asks for when a series colour is low-contrast against the page."""
    ax.annotate(
        text,
        xy=(x, y),
        xytext=(dx, dy),
        textcoords="offset points",
        color=color,
        fontsize=8,
        va="center",
        ha="left",
    )
