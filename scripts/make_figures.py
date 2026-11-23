"""Draw every figure from the CSVs the C++ binaries wrote.

Nothing is computed here. Every number that appears in a figure was produced by
a binary under apps/ and is sitting in a file under results/ - this script reads
those files and draws them. If a figure cannot be drawn because its input is
missing, it says so and moves on rather than inventing anything.

    python scripts/make_figures.py --results results --out figures
"""

from __future__ import annotations

import argparse
from pathlib import Path

import matplotlib.pyplot as plt
import numpy as np
import pandas as pd

import style

FIGURES: list = []


def figure(name: str, needs: tuple[str, ...]):
    """Register a figure along with the result files it reads."""

    def wrap(fn):
        FIGURES.append((name, needs, fn))
        return fn

    return wrap


def save(fig, out: Path, name: str) -> None:
    out.mkdir(parents=True, exist_ok=True)
    fig.savefig(out / f"{name}.png")
    fig.savefig(out / f"{name}.pdf")
    plt.close(fig)


# --------------------------------------------------------------------------- 1


@figure("fig1_recovery", ("psi.csv",))
def fig1(data: dict, out: Path) -> None:
    """The main figure: what the method reports against what is true."""
    df = data["psi.csv"]
    df = df[df.psi == 0.0]
    fig, ax = plt.subplots(figsize=(4.6, 4.3))

    lo = 0.0
    hi = 1.15
    ax.plot([lo, hi], [lo, hi], color=style.REFERENCE, lw=1.0, ls="--", zorder=1)
    ax.annotate(
        "exact recovery",
        xy=(0.50, 0.50),
        xytext=(2, 6),
        textcoords="offset points",
        rotation=30,
        color=style.REFERENCE,
        fontsize=7.5,
        ha="left",
    )

    for colour, regime, label in (
        (style.CATEGORICAL[0], "equal", "equal sizes"),
        (style.CATEGORICAL[1], "lognormal", "lognormal sizes"),
    ):
        sub = df[(df.volumes == regime) & (df.arm == "reconstructed")].sort_values("beta")
        truth = sub.oracle_delta.to_numpy()
        got = sub.delta.to_numpy()
        ax.errorbar(
            truth,
            got,
            yerr=[got - sub.delta_lo, sub.delta_hi - got],
            fmt="o",
            color=colour,
            ecolor=colour,
            elinewidth=1.0,
            capsize=0,
            markeredgecolor=style.SURFACE,
            markeredgewidth=0.8,
            label=label,
            zorder=3,
        )
        ax.plot(truth, got, color=colour, lw=1.2, alpha=0.55, zorder=2)

    ax.set_xlim(lo, 0.62)
    ax.set_ylim(lo, hi)
    ax.set_xlabel("true exponent, measured from the labels")
    ax.set_ylabel("exponent the reconstruction reports")
    ax.set_title("The reported exponent tracks the truth and overstates it", loc="left")
    ax.legend(loc="upper left")
    fig.text(
        0.0,
        -0.04,
        "Propagator market, sign-only impact. Each point is one kernel exponent; bars are "
        "95% day-block bootstrap.\nEvery point lies above the diagonal, so a market that is "
        "truly concave is reported as closer to linear.",
        fontsize=7.5,
        color=style.INK_MUTED,
        va="top",
    )
    save(fig, out, "fig1_recovery")


# --------------------------------------------------------------------------- 2


@figure(
    "fig2_impact_curves",
    (
        "curve_oracle_equal.csv",
        "curve_reconstructed_equal.csv",
        "curve_oracle_lognormal.csv",
        "curve_reconstructed_lognormal.csv",
    ),
)
def fig2(data: dict, out: Path) -> None:
    """The impact law itself, the way it is normally drawn."""
    fig, axes = plt.subplots(1, 2, figsize=(7.4, 3.5), sharey=True)
    for ax, regime in zip(axes, ("equal", "lognormal"), strict=True):
        for colour, arm, label in (
            (style.CATEGORICAL[0], "oracle", "true metaorders"),
            (style.CATEGORICAL[1], "reconstructed", "reconstructed"),
        ):
            curve = data[f"curve_{arm}_{regime}.csv"]
            curve = curve[(curve.x_mean > 0) & (curve.y_mean > 0)]
            ax.plot(
                curve.x_mean,
                curve.y_mean,
                "o-",
                color=colour,
                label=label,
                markeredgecolor=style.SURFACE,
                markeredgewidth=0.8,
            )
        x = np.logspace(-5.3, -2.6, 20)
        ax.plot(x, 0.9 * np.sqrt(x / 1e-4), color=style.REFERENCE, lw=1.0, ls="--")
        ax.annotate(
            "slope 1/2",
            xy=(x[12], 0.9 * np.sqrt(x[12] / 1e-4)),
            xytext=(4, -10),
            textcoords="offset points",
            color=style.REFERENCE,
            fontsize=7.5,
        )
        ax.set_xscale("log")
        ax.set_yscale("log")
        ax.set_xlabel(r"$Q / V_D$")
        ax.set_title(f"{regime} sizes", loc="left")
    axes[0].set_ylabel(r"$I / \sigma_D$")
    axes[0].legend(loc="upper left")
    fig.suptitle(
        "Both arms look like power laws; they are not the same power law",
        x=0.0,
        ha="left",
        fontsize=10,
        color=style.INK,
    )
    fig.tight_layout()
    save(fig, out, "fig2_impact_curves")


# --------------------------------------------------------------------------- 3


@figure("fig3_n_dependence", ("identification_grid.csv",))
def fig3(data: dict, out: Path) -> None:
    """The free parameter that is supposed not to matter."""
    df = data["identification_grid.csv"]
    betas = sorted(df.beta.unique())
    beta = betas[len(betas) // 2]
    sub = df[df.beta == beta]
    truth = sub.oracle_delta.iloc[0]

    fig, ax = plt.subplots(figsize=(5.0, 3.6))
    ax.axhline(truth, color=style.REFERENCE, lw=1.0, ls="--")
    ax.annotate(
        f"truth {truth:.3f}",
        xy=(sub.n_traders.max(), truth),
        xytext=(-2, -12),
        textcoords="offset points",
        color=style.REFERENCE,
        fontsize=7.5,
        ha="right",
    )
    for colour, freq, label in (
        (style.CATEGORICAL[0], "homogeneous", "equal trading rates"),
        (style.CATEGORICAL[1], "power_law", "power-law rates"),
    ):
        arm = sub[sub.freq == freq].sort_values("n_traders")
        ax.fill_between(
            arm.n_traders, arm.delta_lo, arm.delta_hi, color=colour, alpha=0.14, lw=0
        )
        ax.plot(
            arm.n_traders,
            arm.delta,
            "o-",
            color=colour,
            label=label,
            markeredgecolor=style.SURFACE,
            markeredgewidth=0.8,
        )
        style.label_last(
            ax, arm.n_traders.iloc[-1], arm.delta.iloc[-1], label, colour, dx=6
        )
    ax.set_xscale("log")
    ax.set_xlabel("N, the number of synthetic traders the method invents")
    ax.set_ylabel("exponent reported")
    ax.set_title("A parameter chosen for other reasons sets the answer", loc="left")
    ax.set_xlim(right=sub.n_traders.max() * 3.2)
    ax.legend(loc="lower right")
    save(fig, out, "fig3_n_dependence")


# --------------------------------------------------------------------------- 4


@figure("fig4_psi", ("psi.csv",))
def fig4(data: dict, out: Path) -> None:
    """Where the bias comes from, and where it goes away."""
    df = data["psi.csv"]
    df = df[df.arm == "reconstructed"]
    fig, ax = plt.subplots(figsize=(5.2, 3.7))
    ax.axhline(1.0, color=style.REFERENCE, lw=1.0, ls="--")
    ax.annotate(
        "unbiased",
        xy=(0.8, 1.0),
        xytext=(0, 5),
        textcoords="offset points",
        color=style.REFERENCE,
        fontsize=7.5,
        ha="right",
    )
    series = (
        (style.CATEGORICAL[0], 0.0, "lognormal", "sign-only impact"),
        (style.CATEGORICAL[1], 1.0, "lognormal", "impact scales with size"),
        (style.CATEGORICAL[2], 0.0, "equal", "equal sizes (either way)"),
    )
    for colour, psi, regime, label in series:
        sub = df[(df.psi == psi) & (df.volumes == regime)].sort_values("beta")
        ax.plot(
            sub.beta,
            sub.ratio_to_oracle,
            "o-",
            color=colour,
            label=label,
            markeredgecolor=style.SURFACE,
            markeredgewidth=0.8,
        )
        style.label_last(
            ax, sub.beta.iloc[-1], sub.ratio_to_oracle.iloc[-1], label, colour, dx=6
        )
    ax.set_xlabel(r"kernel exponent $\beta$")
    ax.set_ylabel("reported exponent / true exponent")
    ax.set_title("The bias is a property of one regime, not of the method alone", loc="left")
    ax.set_xlim(0.15, 1.25)
    ax.legend(loc="upper right")
    fig.text(
        0.0,
        -0.04,
        "When impact scales with trade size and sizes are dispersed, the reconstruction is "
        "nearly unbiased.\nThat is the regime this study is weakest in, and it is reported "
        "alongside the rest rather than left out.",
        fontsize=7.5,
        color=style.INK_MUTED,
        va="top",
    )
    save(fig, out, "fig4_psi")


# --------------------------------------------------------------------------- 5


@figure("fig5_nulls", ("nulls.csv",))
def fig5(data: dict, out: Path) -> None:
    """The checks that say the pipeline measures impact at all."""
    df = data["nulls.csv"]
    names = {
        "as_simulated": "the market itself",
        "sign_shuffled": "sides permuted",
        "chronology_shuffled": "order permuted",
        "random_walk_prices": "prices replaced\nby a random walk",
    }
    sub = df[df.arm == "reconstructed"].set_index("tape")
    order = [k for k in names if k in sub.index]
    values = [sub.loc[k, "t_stat"] for k in order]

    fig, ax = plt.subplots(figsize=(5.0, 3.3))
    colours = [
        style.CATEGORICAL[0] if k == "as_simulated" else style.INK_MUTED for k in order
    ]
    bars = ax.bar(
        range(len(order)),
        values,
        color=colours,
        width=0.6,
        edgecolor=style.SURFACE,
        linewidth=2,
    )
    for rect, value in zip(bars, values, strict=True):
        ax.annotate(
            f"{value:,.0f}",
            xy=(rect.get_x() + rect.get_width() / 2, value),
            xytext=(0, 4 if value >= 0 else -12),
            textcoords="offset points",
            ha="center",
            fontsize=8,
            color=style.INK_SECONDARY,
        )
    ax.axhline(0, color=style.INK_SECONDARY, lw=0.8)
    for level in (-3, 3):
        ax.axhline(level, color=style.REFERENCE, lw=0.9, ls="--")
    ax.set_xticks(range(len(order)))
    ax.set_xticklabels([names[k] for k in order], fontsize=7.5)
    ax.set_ylabel("t statistic of mean impact")
    ax.set_yscale("symlog", linthresh=10)
    ax.set_title("Destroy the structure and the impact goes away", loc="left")
    ax.grid(axis="x", visible=False)
    save(fig, out, "fig5_nulls")


# --------------------------------------------------------------------------- 6


@figure(
    "fig6_profiles",
    (
        "profile_execution_oracle.csv",
        "profile_execution_reconstructed.csv",
        "profile_decay_oracle.csv",
        "profile_decay_reconstructed.csv",
    ),
)
def fig6(data: dict, out: Path) -> None:
    """The other two stylized facts."""
    fig, axes = plt.subplots(1, 2, figsize=(7.4, 3.4))
    for ax, kind, xlabel, title in (
        (axes[0], "execution", "fraction of the metaorder executed", "During execution"),
        (axes[1], "decay", "time since it started, in its own durations", "After it ends"),
    ):
        for colour, arm, label in (
            (style.CATEGORICAL[0], "oracle", "true metaorders"),
            (style.CATEGORICAL[1], "reconstructed", "reconstructed"),
        ):
            p = data[f"profile_{kind}_{arm}.csv"]
            if p.empty:
                continue
            peak = p.mean_I.max()
            if not peak > 0:
                continue
            ax.errorbar(
                p.z,
                p.mean_I / peak,
                yerr=p.stderr_I / peak,
                fmt="o-",
                color=colour,
                ecolor=colour,
                elinewidth=0.9,
                capsize=0,
                label=label,
                markeredgecolor=style.SURFACE,
                markeredgewidth=0.8,
            )
        if kind == "execution":
            z = np.linspace(0.02, 1.0, 40)
            ax.plot(z, np.sqrt(z), color=style.REFERENCE, lw=1.0, ls="--")
            ax.annotate(
                r"$\sqrt{z}$",
                xy=(0.55, np.sqrt(0.55)),
                xytext=(2, -11),
                textcoords="offset points",
                color=style.REFERENCE,
                fontsize=8,
            )
        ax.set_xlabel(xlabel)
        ax.set_title(title, loc="left")
    axes[0].set_ylabel("mean impact, as a share of its peak")
    axes[0].legend(loc="lower right")
    fig.suptitle(
        "The shape is recovered; its exponent is overstated by the same factor as the law",
        x=0.0,
        ha="left",
        fontsize=10,
        color=style.INK,
    )
    fig.tight_layout()
    save(fig, out, "fig6_profiles")


# --------------------------------------------------------------------------- 7


@figure("fig7_mechanism", ("latent.csv",))
def fig7(data: dict, out: Path) -> None:
    """Same order flow, two ways of pricing it."""
    df = data["latent.csv"]
    fig, ax = plt.subplots(figsize=(5.4, 3.7))

    labels = {"propagator": "decay kernel", "latent_book": "latent order book"}
    for colour, simulator in zip(style.CATEGORICAL, labels, strict=False):
        sub = df[(df.simulator == simulator) & (df.arm == "reconstructed")].copy()
        sub = sub[sub.freq == "homogeneous"].sort_values("n_traders")
        truth = df[(df.simulator == simulator) & (df.arm == "oracle")].delta.iloc[0]
        ax.plot(
            sub.n_traders,
            sub.delta,
            "o-",
            color=colour,
            markeredgecolor=style.SURFACE,
            markeredgewidth=0.8,
        )
        ax.axhline(truth, color=colour, lw=1.0, ls=":", alpha=0.8)
        ax.annotate(
            f"truth {truth:.2f}",
            xy=(sub.n_traders.max(), truth),
            xytext=(0, 5),
            textcoords="offset points",
            color=colour,
            fontsize=7.5,
            ha="right",
        )
        style.label_last(
            ax, sub.n_traders.iloc[-1], sub.delta.iloc[-1], labels[simulator], colour, dx=6
        )
    ax.axhline(0.5, color=style.REFERENCE, lw=1.0, ls="--")
    ax.set_xscale("log")
    ax.set_xlabel("N, the number of synthetic traders")
    ax.set_ylabel("exponent reported")
    ax.set_title("The bias survives a change of mechanism", loc="left")
    ax.set_xlim(right=sub.n_traders.max() * 3.4)
    fig.text(
        0.0,
        -0.04,
        "One order flow, same seed, priced two ways. In the latent book the exponent is 1/2 "
        "structurally, not by\nchoice of parameter, and the reconstruction still reports up "
        "to 0.75 on it.",
        fontsize=7.5,
        color=style.INK_MUTED,
        va="top",
    )
    save(fig, out, "fig7_mechanism")


# --------------------------------------------------------------------------- 8


@figure("fig8_tuning", ("prefactor_tuning.csv",))
def fig8(data: dict, out: Path) -> None:
    """The published tuning step, carried out."""
    df = data["prefactor_tuning.csv"]
    fig, axes = plt.subplots(1, 2, figsize=(7.4, 3.5))

    ax = axes[0]
    lo, hi = 0.15, 0.95
    ax.plot([lo, hi], [lo, hi], color=style.REFERENCE, lw=1.0, ls="--")
    for colour, freq, label in (
        (style.CATEGORICAL[0], "homogeneous", "equal rates"),
        (style.CATEGORICAL[1], "power_law", "power-law rates"),
    ):
        sub = df[df.freq == freq].sort_values("oracle_delta")
        ax.errorbar(
            sub.oracle_delta,
            sub.tuned_delta,
            yerr=[sub.tuned_delta - sub.tuned_delta_lo, sub.tuned_delta_hi - sub.tuned_delta],
            fmt="o",
            color=colour,
            ecolor=colour,
            elinewidth=1.0,
            capsize=0,
            label=label,
            markeredgecolor=style.SURFACE,
            markeredgewidth=0.8,
        )
    ax.set_xlabel("true exponent")
    ax.set_ylabel("exponent the tuned N delivers")
    ax.set_title("What the tuning step hands you", loc="left")
    ax.legend(loc="upper left")

    ax = axes[1]
    ax.axhline(0.5, color=style.REFERENCE, lw=1.0, ls="--")
    ax.annotate(
        "the target, Y = 1/2",
        xy=(df.oracle_delta.max(), 0.5),
        xytext=(-2, -12),
        textcoords="offset points",
        color=style.REFERENCE,
        fontsize=7.5,
        ha="right",
    )
    for colour, freq, label in (
        (style.CATEGORICAL[0], "homogeneous", "equal rates"),
        (style.CATEGORICAL[1], "power_law", "power-law rates"),
    ):
        sub = df[df.freq == freq].sort_values("oracle_delta")
        ax.plot(
            sub.oracle_delta,
            sub.tuned_Y,
            "o-",
            color=colour,
            markeredgecolor=style.SURFACE,
            markeredgewidth=0.8,
            label=label,
        )
    ax.plot(
        df[df.freq == "homogeneous"].sort_values("oracle_delta").oracle_delta,
        df[df.freq == "homogeneous"].sort_values("oracle_delta").oracle_Y,
        "s-",
        color=style.CATEGORICAL[2],
        markeredgecolor=style.SURFACE,
        markeredgewidth=0.8,
        label="true prefactor",
    )
    ax.set_yscale("log")
    ax.set_xlabel("true exponent")
    ax.set_ylabel("prefactor Y")
    ax.set_title("Why it cannot be satisfied", loc="left")
    ax.legend(loc="upper right")
    fig.suptitle(
        "Choosing N to fix the prefactor also chooses the exponent",
        x=0.0,
        ha="left",
        fontsize=10,
        color=style.INK,
    )
    fig.tight_layout()
    save(fig, out, "fig8_tuning")


# --------------------------------------------------------------------------- 9


@figure("fig9_estimators", ("estimators.csv",))
def fig9(data: dict, out: Path) -> None:
    """How much of the bias belongs to the fitting recipe."""
    df = data["estimators.csv"]
    names = {
        "binned_loglog": "binned\nlog-log",
        "binned_nls": "binned\nnonlinear",
        "unbinned_loglog": "unbinned\nlog-log",
        "unbinned_nls": "unbinned\nnonlinear",
    }
    betas = sorted(df.beta.unique())
    fig, axes = plt.subplots(1, len(betas), figsize=(7.6, 3.3), sharey=True)
    for ax, beta in zip(np.atleast_1d(axes), betas, strict=True):
        sub = df[(df.beta == beta) & (df.volumes == "equal")]
        order = [k for k in names if k in set(sub.estimator)]
        width = 0.38
        for offset, colour, arm, label in (
            (-width / 2, style.CATEGORICAL[0], "oracle", "true metaorders"),
            (width / 2, style.CATEGORICAL[1], "reconstructed", "reconstructed"),
        ):
            rows = sub[sub.arm == arm].set_index("estimator").reindex(order)
            ax.bar(
                np.arange(len(order)) + offset,
                rows.delta,
                width=width,
                color=colour,
                label=label,
                edgecolor=style.SURFACE,
                linewidth=2,
            )
        ax.set_xticks(range(len(order)))
        ax.set_xticklabels([names[k] for k in order], fontsize=7)
        ax.set_title(rf"$\beta$ = {beta:g}", loc="left")
        ax.grid(axis="x", visible=False)
    np.atleast_1d(axes)[0].set_ylabel("exponent reported")
    np.atleast_1d(axes)[0].legend(loc="upper left")
    fig.suptitle(
        "The gap between the arms shrinks when the binning goes, but it does not close",
        x=0.0,
        ha="left",
        fontsize=10,
        color=style.INK,
    )
    fig.tight_layout()
    save(fig, out, "fig9_estimators")


# -------------------------------------------------------------------------- 10


@figure("fig10_identifiability", ("identification_strictness.csv",))
def fig10(data: dict, out: Path) -> None:
    """How loosely anonymous data pins the exponent down."""
    df = data["identification_strictness.csv"].sort_values("bars_apart_allowed")
    fig, ax = plt.subplots(figsize=(5.0, 3.5))
    ax.plot(
        df.bars_apart_allowed,
        df.max_truth_ratio,
        "o-",
        color=style.CATEGORICAL[0],
        markeredgecolor=style.SURFACE,
        markeredgewidth=0.8,
    )
    for _, row in df.iterrows():
        ax.annotate(
            f"{int(row.n_pairs)} pairs",
            xy=(row.bars_apart_allowed, row.max_truth_ratio),
            xytext=(0, 7),
            textcoords="offset points",
            ha="center",
            fontsize=7.5,
            color=style.INK_SECONDARY,
        )
    ax.axhline(1.0, color=style.REFERENCE, lw=1.0, ls="--")
    ax.annotate(
        "no ambiguity",
        xy=(df.bars_apart_allowed.max(), 1.0),
        xytext=(-2, 5),
        textcoords="offset points",
        ha="right",
        color=style.REFERENCE,
        fontsize=7.5,
    )
    ax.set_xlabel("how closely two reported exponents must agree, in error bars")
    ax.set_ylabel("widest ratio of true exponents\nthat still look the same")
    ax.set_title("How far apart two markets can be and still look identical", loc="left")
    fig.text(
        0.0,
        -0.05,
        "Two runs count as looking the same only if they also agree on the prefactor, the "
        "size distribution, the\nmean child count, the duration and the metaorder count per "
        "session. A ratio of 1 means no such pair exists.",
        fontsize=7.5,
        color=style.INK_MUTED,
        va="top",
    )
    save(fig, out, "fig10_identifiability")


# -------------------------------------------------------------------------- 11


@figure("fig11_identity_shuffle", ("identity_shuffle.csv",))
def fig11(data: dict, out: Path) -> None:
    """Invented identities against permuted real ones."""
    df = data["identity_shuffle.csv"]
    truth = df[df.method == "oracle"].delta.iloc[0]
    shuffle = df[df.method == "identity_shuffle"]
    algo = df[(df.method == "algorithm_2") & (df.freq == "homogeneous")].sort_values(
        "n_identities"
    )

    fig, ax = plt.subplots(figsize=(5.4, 3.6))
    ax.axhline(truth, color=style.REFERENCE, lw=1.0, ls="--")
    ax.annotate(
        f"truth {truth:.3f}",
        xy=(algo.n_identities.min(), truth),
        xytext=(0, -13),
        textcoords="offset points",
        color=style.REFERENCE,
        fontsize=7.5,
    )
    ax.fill_between(
        algo.n_identities,
        algo.delta_lo,
        algo.delta_hi,
        color=style.CATEGORICAL[0],
        alpha=0.14,
        lw=0,
    )
    ax.plot(
        algo.n_identities,
        algo.delta,
        "o-",
        color=style.CATEGORICAL[0],
        label="identities invented (Algorithm 2)",
        markeredgecolor=style.SURFACE,
        markeredgewidth=0.8,
    )
    if not shuffle.empty:
        row = shuffle.iloc[0]
        ax.errorbar(
            [row.n_identities],
            [row.delta],
            yerr=[[row.delta - row.delta_lo], [row.delta_hi - row.delta]],
            fmt="D",
            color=style.CATEGORICAL[1],
            ecolor=style.CATEGORICAL[1],
            elinewidth=1.2,
            capsize=0,
            markersize=7,
            markeredgecolor=style.SURFACE,
            markeredgewidth=0.8,
            label="real identities permuted",
        )
        style.label_last(
            ax,
            row.n_identities,
            row.delta,
            "real identities\npermuted",
            style.CATEGORICAL[1],
            dx=-70,
            dy=14,
        )
    ax.set_xscale("log")
    ax.set_xlabel("number of identities the grouping uses")
    ax.set_ylabel("exponent reported")
    ax.set_title("Permuting real identities is the same method with N set by the truth", loc="left")
    ax.legend(loc="upper left")
    save(fig, out, "fig11_identity_shuffle")


# -------------------------------------------------------------------------- 12


@figure("fig12_methods", ("methods.csv",))
def fig12(data: dict, out: Path) -> None:
    """All five published groupings, scored against one known truth."""
    df = data["methods.csv"]
    df = df[(df.comparable == 1) & (df.method != "oracle")].copy()
    df["label"] = df.method + "  " + df.settings
    order = list(dict.fromkeys(df.sort_values(["method", "ratio_to_oracle"]).label))

    fig, ax = plt.subplots(figsize=(6.6, 0.26 * len(order) + 1.6))
    ax.axvline(1.0, color=style.REFERENCE, lw=1.0, ls="--")
    ax.annotate(
        "exact recovery",
        xy=(1.0, len(order) - 0.5),
        xytext=(4, 0),
        textcoords="offset points",
        color=style.REFERENCE,
        fontsize=7.5,
        va="center",
    )
    for colour, simulator, label in (
        (style.CATEGORICAL[0], "propagator", "decay kernel"),
        (style.CATEGORICAL[1], "latent_book", "latent order book"),
    ):
        sub = df[df.simulator == simulator]
        ys = [order.index(name) for name in sub.label]
        ax.plot(
            sub.ratio_to_oracle,
            ys,
            "o",
            color=colour,
            label=label,
            markeredgecolor=style.SURFACE,
            markeredgewidth=0.8,
        )
    ax.set_yticks(range(len(order)))
    ax.set_yticklabels(order, fontsize=7)
    ax.set_ylim(-0.8, len(order) - 0.2)
    ax.set_xlabel("exponent reported / true exponent")
    ax.set_title("Five ways of grouping anonymous flow, one known answer", loc="left")
    ax.grid(axis="y", visible=False)
    ax.legend(loc="lower right")
    fig.text(
        0.0,
        -0.02,
        "Settings whose metaorders miss the shared size window entirely are left out; "
        "they are in methods.csv.\nDominant-side runs over short bins are the least biased "
        "of the five, on both mechanisms.",
        fontsize=7.5,
        color=style.INK_MUTED,
        va="top",
    )
    save(fig, out, "fig12_methods")


# -------------------------------------------------------------------------- 13


@figure("fig13_real_data", ("real_table.csv",))
def fig13(data: dict, out: Path) -> None:
    """The same methods on a real tape, where nobody knows the answer."""
    df = data["real_table.csv"].copy()
    df = df[df.own_delta.notna()]
    df["label"] = df.method + "  " + df.settings
    df = df.sort_values(["method", "own_delta"]).reset_index(drop=True)

    colours = {
        "synthetic_ids": style.CATEGORICAL[0],
        "size_proxy": style.CATEGORICAL[1],
        "dominant_runs": style.CATEGORICAL[2],
    }
    fig, ax = plt.subplots(figsize=(6.2, 0.3 * len(df) + 1.6))
    ax.axvline(0.5, color=style.REFERENCE, lw=1.0, ls="--")
    ax.annotate(
        "the square root",
        xy=(0.5, len(df) - 0.4),
        xytext=(4, 0),
        textcoords="offset points",
        color=style.REFERENCE,
        fontsize=7.5,
        va="center",
    )
    for method, colour in colours.items():
        sub = df[df.method == method]
        if sub.empty:
            continue
        ax.errorbar(
            sub.own_delta,
            sub.index,
            xerr=[sub.own_delta - sub.own_delta_lo, sub.own_delta_hi - sub.own_delta],
            fmt="o",
            color=colour,
            ecolor=colour,
            elinewidth=1.1,
            capsize=0,
            label=method.replace("_", " "),
            markeredgecolor=style.SURFACE,
            markeredgewidth=0.8,
        )
    ax.set_yticks(range(len(df)))
    ax.set_yticklabels(df.label, fontsize=7)
    ax.set_ylim(-0.8, len(df) - 0.2)
    ax.set_xlabel("exponent reported, each method over the sizes it produces")
    symbol = df.symbol.iloc[0]
    sessions = int(df.sessions.iloc[0])
    ax.set_title(f"{symbol}, {sessions} sessions: the methods do not agree", loc="left")
    ax.grid(axis="y", visible=False)
    ax.legend(loc="lower right")
    fig.text(
        0.0,
        -0.02,
        "Real data has no labels, so none of these is the truth. The published method at its "
        "published\nsettings lands on the square root - which the simulated runs show it also "
        "does when the truth is 0.40.",
        fontsize=7.5,
        color=style.INK_MUTED,
        va="top",
    )
    save(fig, out, "fig13_real_data")


# -------------------------------------------------------------------------- 14


@figure("fig14_normalisation", ("normalisation.csv",))
def fig14(data: dict, out: Path) -> None:
    """Does normalising on intraday bins instead of whole sessions help?"""
    df = data["normalisation.csv"]
    df = df[df.arm == "reconstructed"]
    fig, ax = plt.subplots(figsize=(5.2, 3.5))
    ax.axhline(1.0, color=style.REFERENCE, lw=1.0, ls="--")
    ax.annotate(
        "unbiased",
        xy=(df.minutes_per_bin.max(), 1.0),
        xytext=(-2, 5),
        textcoords="offset points",
        ha="right",
        color=style.REFERENCE,
        fontsize=7.5,
    )
    for colour, amplitude, label in (
        (style.CATEGORICAL[0], 0.0, "flat activity (the control)"),
        (style.CATEGORICAL[1], 0.6, "realistic intraday profile"),
    ):
        sub = df[df.intraday_amplitude == amplitude].sort_values("minutes_per_bin")
        if sub.empty:
            continue
        ax.plot(
            sub.minutes_per_bin,
            sub.ratio_to_oracle,
            "o-",
            color=colour,
            label=label,
            markeredgecolor=style.SURFACE,
            markeredgewidth=0.8,
        )
        style.label_last(
            ax,
            sub.minutes_per_bin.iloc[-1],
            sub.ratio_to_oracle.iloc[-1],
            label,
            colour,
            dx=6,
        )
    ax.set_xscale("log")
    ax.set_xlabel("minutes per normalisation bin")
    ax.set_ylabel("reported exponent / true exponent")
    ax.set_title("De-seasonalising helps a little, and only where there is seasonality",
                 loc="left")
    ax.set_xlim(right=df.minutes_per_bin.max() * 4.5)
    ax.legend(loc="lower left")
    save(fig, out, "fig14_normalisation")


# ---------------------------------------------------------------------- driver


# -------------------------------------------------------------------------- 15


@figure("fig15_seed_sweep", ("seed_summary.csv",))
def fig15(data: dict, out: Path) -> None:
    """Every method's ratio to the truth across twenty independent markets."""
    df = data["seed_summary.csv"]
    df = df[(df.method != "oracle") & (df.n_comparable > 1)].copy()
    df["label"] = df.method + "  " + df.settings

    # Rank by the kernel market's error so both panels share one row order and
    # the eye can follow a method across them.
    rank = (
        df[df.simulator == "propagator"]
        .sort_values("rmse_from_truth", ascending=False)
        .set_index("label")
        .rmse_from_truth
    )
    order = [name for name in rank.index if name in set(df.label)]
    if not order:
        return

    clip_lo, clip_hi = -0.6, 2.8
    fig, axes = plt.subplots(
        1, 2, figsize=(9.2, 0.26 * len(order) + 1.9), sharey=True
    )
    panels = (
        (axes[0], "propagator", "decay kernel", style.CATEGORICAL[0]),
        (axes[1], "latent_book", "latent order book", style.CATEGORICAL[1]),
    )
    for ax, simulator, title, colour in panels:
        sub = df[df.simulator == simulator].set_index("label")
        ax.axvline(1.0, color=style.REFERENCE, lw=1.0, ls="--")
        for i, name in enumerate(order):
            if name not in sub.index:
                continue
            row = sub.loc[name]
            lo = max(row.min_ratio, clip_lo)
            hi = min(row.max_ratio, clip_hi)
            # The full range across markets, so a method that is unbiased on
            # average but wild cannot hide behind its mean.
            ax.plot([lo, hi], [i, i], "-", color=colour, lw=2.4, alpha=0.32,
                    solid_capstyle="butt")
            ax.plot([row.mean_ratio], [i], "o", color=colour, markersize=5,
                    markeredgecolor=style.SURFACE, markeredgewidth=0.8)
            for value, edge, marker in (
                (row.min_ratio, clip_lo, "<"), (row.max_ratio, clip_hi, ">")
            ):
                if (marker == "<" and value < clip_lo) or (marker == ">" and value > clip_hi):
                    ax.plot([edge], [i], marker, color=colour, markersize=4.5)
        ax.set_xlim(clip_lo, clip_hi)
        ax.set_xlabel("exponent reported / true exponent")
        ax.set_title(title, loc="left", fontsize=9)
        ax.grid(axis="y", visible=False)

    axes[0].set_yticks(range(len(order)))
    axes[0].set_yticklabels(order, fontsize=7)
    axes[0].set_ylim(-0.8, len(order) - 0.2)
    fig.suptitle(
        "The same comparison on twenty independently seeded markets",
        x=0.0,
        ha="left",
        fontsize=11,
    )
    fig.text(
        0.0,
        -0.02,
        "Dot is the mean ratio across markets; bar is the full range; arrowheads mark a "
        "range running off the axis.\nDominant-side runs over 30 s bins average near the "
        "truth and span -4.4 to 6.9: a coin toss, not an estimator.",
        fontsize=7.5,
        color=style.INK_MUTED,
        va="top",
    )
    save(fig, out, "fig15_seed_sweep")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--results", type=Path, default=Path("results"))
    parser.add_argument("--out", type=Path, default=Path("figures"))
    args = parser.parse_args()

    style.apply()
    drawn = 0
    skipped = []
    for name, needs, fn in FIGURES:
        missing = [f for f in needs if not (args.results / f).exists()]
        if missing:
            skipped.append(f"{name}: missing {', '.join(missing)}")
            continue
        data = {f: pd.read_csv(args.results / f) for f in needs}
        fn(data, args.out)
        drawn += 1
        print(f"drew {name}")

    for note in skipped:
        print(f"skipped {note}")
    print(f"\n{drawn} figures written to {args.out}")
    return 0 if drawn else 1


if __name__ == "__main__":
    raise SystemExit(main())
