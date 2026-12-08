import csv
import matplotlib.pyplot as plt
import matplotlib.ticker as ticker


def load_scenario_csv(csv_path):
    data = {"WRR": [], "WPF": []}
    with open(csv_path, newline="") as f:
        for row in csv.DictReader(f):
            alg = row["Algorithm"]
            data[alg].append(
                {
                    "nl": float(row["NetworkLoad"]),
                    "seeds": int(row["Seeds"]),
                    "u0": float(row["U0_Mean_ms"]),
                    "u0_std": float(row["U0_Std_ms"]),
                    "u1": float(row["U1_Mean_ms"]),
                    "u1_std": float(row["U1_Std_ms"]),
                    "u2": float(row["U2_Mean_ms"]),
                    "u2_std": float(row["U2_Std_ms"]),
                    "p0": int(row["Delivered_U0"]),
                    "p1": int(row["Delivered_U1"]),
                    "p2": int(row["Delivered_U2"]),
                    "eff_load": float(row["EffectiveGoodputLoad"]),
                    "fade_pct": float(row["WastedFadedSlots_Pct"]),
                    "jain": float(row["JainsFairness"]),
                }
            )
    for alg in data:
        data[alg].sort(key=lambda r: r["nl"])
    return data


def format_lat(val):
    if val >= 100:
        return f"{val:.0f}"
    if val >= 10:
        return f"{val:.1f}"
    return f"{val:.2f}"


def plot_latency_chart(rows, main_title, subtitle, out_path, user_labels, theo_cap=None):
    nls = [r["nl"] for r in rows]
    u0 = [r["u0"] for r in rows]
    u1 = [r["u1"] for r in rows]
    u2 = [r["u2"] for r in rows]
    u0s = [r["u0_std"] for r in rows]
    u1s = [r["u1_std"] for r in rows]
    u2s = [r["u2_std"] for r in rows]

    fig, ax = plt.subplots(figsize=(9.4, 5.8), dpi=150)

    colors = ["#1f77b4", "#ff7f0e", "#d62728"]
    markers = ["o", "s", "^"]
    series = [
        (u0, u0s, colors[0], markers[0], user_labels[0]),
        (u1, u1s, colors[1], markers[1], user_labels[1]),
        (u2, u2s, colors[2], markers[2], user_labels[2]),
    ]

    for means, stds, color, marker, label in series:
        ax.plot(nls, means, marker=marker, linewidth=2.2, markersize=6.5, color=color, label=label, zorder=3)
        lower = [max(0.26, m - s) for m, s in zip(means, stds)]
        upper = [m + s for m, s in zip(means, stds)]
        ax.fill_between(nls, lower, upper, color=color, alpha=0.14, zorder=2)

    for idx, x in enumerate(nls):
        pts = [
            (u2, colors[2], "U2"),
            (u1, colors[1], "U1"),
            (u0, colors[0], "U0"),
        ]
        for arr, color, tag in pts:
            val = arr[idx]
            show = (
                (val >= 2.5)
                or (idx == len(nls) - 1)
                or (idx == 0 and abs(u0[0] - u2[0]) > 0.25 and tag in ("U0", "U2"))
            )
            if not show:
                continue

            # On a linear X-axis, 0.92, 0.96, 0.98 are physically close horizontally;
            # skip redundant plateau callouts at 0.96 (and 0.92 if already flat) unless steeply rising.
            if idx == len(nls) - 2:  # NL = 0.96
                steep = (arr[-1] / max(0.01, val) >= 2.0) and (val / max(0.01, arr[idx - 1]) >= 2.0)
                if not steep:
                    continue
            if idx == len(nls) - 3 and val >= 500:  # NL = 0.92 already on high plateau
                if arr[-1] / max(0.01, val) < 1.35:
                    continue

            if idx == len(nls) - 1:
                others = [v for v, t in [(u0[-1], "U0"), (u1[-1], "U1"), (u2[-1], "U2")] if t != tag]
                close_below = any(1.0 <= val / max(0.01, ov) < 2.3 for ov in others if ov <= val)
                close_above = any(1.0 <= ov / max(0.01, val) < 2.3 for ov in others if ov > val)
                if close_above and not close_below:
                    offset = (-6, -13)
                elif close_below and not close_above:
                    offset = (-6, 8)
                elif close_above and close_below:
                    offset = (-18, 0)
                else:
                    offset = (-8, 8)
            elif idx == 0:
                offset = (8, 8 if val == max(u0[0], u2[0]) else -13)
            elif idx == len(nls) - 2:
                offset = (-16, 5)
            else:
                others_mid = [v for v, t in [(u0[idx], "U0"), (u1[idx], "U1"), (u2[idx], "U2")] if t != tag and v >= 2.5]
                if any(1.0 <= ov / max(0.01, val) < 2.2 for ov in others_mid if ov > val):
                    offset = (-12, -13)
                else:
                    offset = (-14, 7)

            ax.annotate(
                f"{format_lat(val)} ms" if idx in (0, len(nls) - 1) else format_lat(val),
                xy=(x, val),
                xytext=offset,
                textcoords="offset points",
                ha="center",
                fontsize=8.1,
                color=color,
                fontweight="bold",
            )

    ax.set_yscale("log")
    ax.set_ylim(0.26, 5200.0)
    ax.yaxis.set_major_formatter(ticker.FuncFormatter(lambda y, _: f"{y:g}"))

    # True linear X-axis
    ax.set_xlim(0.16, 1.03)
    ax.set_xticks(nls + [1.00])
    ax.set_xticklabels([f"{nl:.2f}" for nl in nls] + ["1.00"], fontsize=8.8, rotation=35, ha="right")

    ax.axvline(1.0, color="#333333", linestyle="--", linewidth=1.4, zorder=1)
    ax.text(
        1.006,
        0.31,
        "Physical Ceiling (NL=1.0)",
        rotation=90,
        ha="left",
        va="bottom",
        fontsize=8.1,
        color="#333333",
        style="italic",
    )

    if theo_cap is not None:
        ax.axvline(theo_cap, color="#888888", linestyle=":", linewidth=1.3, zorder=1)
        ax.text(
            theo_cap - 0.008,
            0.31,
            f"Blind Fade Limit (NL≈{theo_cap:.2f})",
            rotation=90,
            ha="right",
            va="bottom",
            fontsize=8.0,
            color="#666666",
            style="italic",
        )

    peak = rows[-1]
    info_text = (
        f"5-Seed Avg @ NL={peak['nl']:.2f} (10s/run):\n"
        f"Pkts: U0={peak['p0']:,} | U1={peak['p1']:,}\n"
        f"      U2={peak['p2']:,} | Fair={peak['jain']:.4f}\n"
        f"Goodput={peak['eff_load']:.3f} | Fade={peak['fade_pct']:.1f}%"
    )
    ax.text(
        0.016,
        0.73,
        info_text,
        transform=ax.transAxes,
        fontsize=8.0,
        family="monospace",
        verticalalignment="top",
        bbox=dict(boxstyle="round,pad=0.4", facecolor="#f8f9fa", edgecolor="#cccccc", alpha=0.93),
        zorder=4,
    )

    fig.suptitle(main_title, fontsize=12.5, fontweight="bold", y=0.97)
    ax.set_title(subtitle, fontsize=9.2, color="#444444", pad=10)
    ax.set_xlabel("Offered Network Load (NL)", fontsize=11)
    ax.set_ylabel("Mean Packet Latency (ms, log scale)", fontsize=11)
    ax.grid(True, which="major", linestyle="--", alpha=0.48)
    ax.grid(True, which="minor", linestyle=":", alpha=0.22)
    ax.legend(loc="upper left", frameon=True, fontsize=8.5)

    plt.tight_layout(rect=[0, 0, 1, 0.94])
    plt.savefig(out_path)
    plt.close(fig)


def plot_goodput_and_fading(s1, s2, out_path):
    fig, (ax1, ax2) = plt.subplots(1, 2, figsize=(12.4, 5.5), dpi=150)

    nls = [r["nl"] for r in s1["WRR"]]

    # Left: Effective Goodput vs NL (linear X-axis)
    ax1.plot([0.16, 1.0], [0.16, 1.0], linestyle="--", color="#555555", linewidth=1.4, label="Ideal 100% Delivery (y = NL)")
    ax1.plot(nls, [r["eff_load"] for r in s1["WPF"]], marker="o", linewidth=2.3, color="#1f77b4", label="Scen 1: Weighted PF (p=0.75 all)")
    ax1.plot(nls, [r["eff_load"] for r in s1["WRR"]], marker="o", linestyle="--", linewidth=2.1, color="#1f77b4", alpha=0.7, label="Scen 1: Blind WRR (p=0.75 all)")
    ax1.plot(nls, [r["eff_load"] for r in s2["WPF"]], marker="^", linewidth=2.3, color="#2ca02c", label="Scen 2: Weighted PF (VIP Edge p=0.55..0.90)")
    ax1.plot(nls, [r["eff_load"] for r in s2["WRR"]], marker="^", linestyle="--", linewidth=2.1, color="#d62728", label="Scen 2: Blind WRR (VIP Edge p=0.55..0.90)")

    ax1.set_title("System Goodput vs. Offered Network Load", fontsize=11.3, fontweight="bold")
    ax1.set_xlabel("Offered Network Load (NL)", fontsize=10.5)
    ax1.set_ylabel("Delivered Goodput (Normalized Load)", fontsize=10.5)
    ax1.set_xticks(nls + [1.00])
    ax1.set_xticklabels([f"{nl:.2f}" for nl in nls] + ["1.00"], fontsize=8.5, rotation=35, ha="right")
    ax1.set_xlim(0.16, 1.02)
    ax1.set_ylim(0.16, 1.03)
    ax1.grid(True, linestyle="--", alpha=0.45)
    ax1.legend(loc="upper left", fontsize=8.3, frameon=True)

    # Right: Percentage of Radio Channels Lost to Deep Fades (linear X-axis)
    ax2.plot(nls, [r["fade_pct"] for r in s1["WRR"]], marker="o", linestyle="--", linewidth=2.2, color="#1f77b4", alpha=0.75, label="Scen 1: Blind WRR")
    ax2.plot(nls, [r["fade_pct"] for r in s2["WRR"]], marker="^", linestyle="--", linewidth=2.2, color="#d62728", label="Scen 2: Blind WRR (VIP Edge)")
    ax2.plot(nls, [r["fade_pct"] for r in s1["WPF"]], marker="o", linewidth=2.3, color="#1f77b4", label="Scen 1: Weighted PF")
    ax2.plot(nls, [r["fade_pct"] for r in s2["WPF"]], marker="^", linewidth=2.3, color="#2ca02c", label="Scen 2: Weighted PF (VIP Edge)")

    ax2.set_title("Radio Spectrum Wasted to Deep Fades (%)", fontsize=11.3, fontweight="bold")
    ax2.set_xlabel("Offered Network Load (NL)", fontsize=10.5)
    ax2.set_ylabel("Faded / Wasted Radio Channels (%)", fontsize=10.5)
    ax2.set_xticks(nls + [1.00])
    ax2.set_xticklabels([f"{nl:.2f}" for nl in nls] + ["1.00"], fontsize=8.5, rotation=35, ha="right")
    ax2.set_xlim(0.16, 1.02)
    ax2.set_ylim(0, 38)
    ax2.grid(True, linestyle="--", alpha=0.45)
    ax2.legend(loc="upper left", fontsize=8.5, frameon=True)

    fig.suptitle(
        "Channel-Blind WRR vs. Opportunistic Weighted PF: System Goodput & Spectrum Efficiency",
        fontsize=13,
        fontweight="bold",
        y=0.98,
    )
    plt.tight_layout(rect=[0, 0, 1, 0.93])
    plt.savefig(out_path)
    plt.close(fig)


def main():
    s1 = load_scenario_csv("scenario1_results.csv")
    s2 = load_scenario_csv("scenario2_results.csv")

    sub_s1 = "Scenario 1 (Homogeneous Rayleigh Fading: p_good=0.75 all) | SimTime=10s × 5 Seeds | 10 Ch (1 ms TTI)"
    labels_s1 = [
        "User[0] (Weight=3, p_good=0.75)",
        "User[1] (Weight=2, p_good=0.75)",
        "User[2] (Weight=1, p_good=0.75)",
    ]
    plot_latency_chart(
        s1["WRR"],
        main_title="Scenario 1 — Channel-Blind WRR: Mean Latency vs. Network Load",
        subtitle=sub_s1,
        out_path="scen1_wrr_latency.png",
        user_labels=labels_s1,
        theo_cap=0.75,
    )
    plot_latency_chart(
        s1["WPF"],
        main_title="Scenario 1 — Opportunistic Weighted PF (tc=50): Mean Latency vs. Network Load",
        subtitle=sub_s1,
        out_path="scen1_wpf_latency.png",
        user_labels=labels_s1,
    )

    sub_s2 = "Scenario 2 ('VIP at Cell Edge': p_good={0.55, 0.75, 0.90}) | SimTime=10s × 5 Seeds | 10 Ch (1 ms TTI)"
    labels_s2 = [
        "U0 VIP Edge (w=3, p_good=0.55)",
        "U1 Mid-Cell (w=2, p_good=0.75)",
        "U2 Near-BS (w=1, p_good=0.90)",
    ]
    plot_latency_chart(
        s2["WRR"],
        main_title="Scenario 2 ('VIP at Cell Edge') — Channel-Blind WRR: Mean Latency vs. Network Load",
        subtitle=sub_s2,
        out_path="scen2_wrr_latency.png",
        user_labels=labels_s2,
        theo_cap=0.70,
    )
    plot_latency_chart(
        s2["WPF"],
        main_title="Scenario 2 ('VIP at Cell Edge') — Opportunistic Weighted PF (tc=50): Mean Latency vs. NL",
        subtitle=sub_s2,
        out_path="scen2_wpf_latency.png",
        user_labels=labels_s2,
    )

    plot_goodput_and_fading(s1, s2, "comparison_goodput_fading.png")
    print("Generated all 5 linear-X graphs successfully.")


if __name__ == "__main__":
    main()
