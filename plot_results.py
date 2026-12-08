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
                    "u0": float(row["U0_Mean_ms"]),
                    "u0_std": float(row["U0_Std_ms"]),
                    "u1": float(row["U1_Mean_ms"]),
                    "u1_std": float(row["U1_Std_ms"]),
                    "u2": float(row["U2_Mean_ms"]),
                    "u2_std": float(row["U2_Std_ms"]),
                    "eff_load": float(row["EffectiveGoodputLoad"]),
                    "fade_pct": float(row["WastedFadedSlots_Pct"]),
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


def plot_latency_chart(rows, title, out_path, user_labels, eff_cap=None):
    nls = [r["nl"] for r in rows]
    u0 = [r["u0"] for r in rows]
    u1 = [r["u1"] for r in rows]
    u2 = [r["u2"] for r in rows]
    u0s = [r["u0_std"] for r in rows]
    u1s = [r["u1_std"] for r in rows]
    u2s = [r["u2_std"] for r in rows]

    fig, ax = plt.subplots(figsize=(8.8, 5.2), dpi=160)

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
        ax.fill_between(nls, lower, upper, color=color, alpha=0.13, zorder=2)

    # Minimal, clean callouts: endpoints, plus low-load split if inverted, plus major saturation knees
    for idx, x in enumerate(nls):
        pts = [
            (u2, colors[2], "U2"),
            (u1, colors[1], "U1"),
            (u0, colors[0], "U0"),
        ]
        for arr, color, tag in pts:
            val = arr[idx]
            is_first_split = idx == 0 and abs(u0[0] - u2[0]) > 0.25 and tag in ("U0", "U2")
            is_last = idx == len(nls) - 1
            # Knee point: first point crossing >= 3 ms before the high plateau
            prev_val = arr[idx - 1] if idx > 0 else 0.0
            is_knee = (0 < idx < len(nls) - 2) and (val >= 2.8) and (prev_val < 15.0)
            is_steep_96 = (
                idx == len(nls) - 2
                and (arr[-1] / max(0.01, val) >= 2.2)
                and (val / max(0.01, arr[idx - 1]) >= 2.2)
            )

            if not (is_first_split or is_last or is_knee or is_steep_96):
                continue

            if is_last:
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
            elif is_first_split:
                offset = (8, 8 if val == max(u0[0], u2[0]) else -13)
            elif is_steep_96:
                offset = (-16, 5)
            else:
                offset = (-13, 7)

            label_str = f"{format_lat(val)} ms" if (is_last or is_first_split) else format_lat(val)
            ax.annotate(
                label_str,
                xy=(x, val),
                xytext=offset,
                textcoords="offset points",
                ha="center",
                fontsize=8.2,
                color=color,
                fontweight="bold",
            )

    ax.set_yscale("log")
    ax.set_ylim(0.26, 5200.0)
    ax.yaxis.set_major_formatter(ticker.FuncFormatter(lambda y, _: f"{y:g}"))

    ax.set_xlim(0.16, 1.03)
    ax.set_xticks(nls + [1.00])
    ax.set_xticklabels([f"{nl:.2f}" for nl in nls] + ["1.00"], fontsize=8.8, rotation=35, ha="right")

    ax.axvline(1.0, color="#333333", linestyle="--", linewidth=1.3, zorder=1)
    ax.text(
        1.006,
        0.31,
        "Maximum Physical Capacity (1.00)",
        rotation=90,
        ha="left",
        va="bottom",
        fontsize=8.0,
        color="#333333",
        style="italic",
    )

    if eff_cap is not None:
        ax.axvline(eff_cap, color="#888888", linestyle=":", linewidth=1.3, zorder=1)
        ax.text(
            eff_cap - 0.008,
            0.31,
            f"Effective Capacity Limit (~{eff_cap:.2f})",
            rotation=90,
            ha="right",
            va="bottom",
            fontsize=8.0,
            color="#666666",
            style="italic",
        )

    ax.set_title(title, fontsize=12.2, fontweight="bold", pad=12)
    ax.set_xlabel("Offered Network Load", fontsize=10.8)
    ax.set_ylabel("Mean Packet Latency (ms, log scale)", fontsize=10.8)
    ax.grid(True, which="major", linestyle="--", alpha=0.45)
    ax.grid(True, which="minor", linestyle=":", alpha=0.20)
    ax.legend(loc="upper left", frameon=True, fontsize=8.6)

    plt.tight_layout()
    plt.savefig(out_path)
    plt.close(fig)


def plot_goodput_and_fading(s1, s2, out_path):
    fig, (ax1, ax2) = plt.subplots(1, 2, figsize=(12.2, 5.1), dpi=160)

    nls = [r["nl"] for r in s1["WRR"]]

    # Left: Delivered System Goodput
    ax1.plot([0.16, 1.0], [0.16, 1.0], linestyle="--", color="#555555", linewidth=1.3, label="Ideal 100% Delivery")
    ax1.plot(nls, [r["eff_load"] for r in s1["WPF"]], marker="o", linewidth=2.2, color="#1f77b4", label="Scenario 1 — Weighted Proportional Fair")
    ax1.plot(nls, [r["eff_load"] for r in s1["WRR"]], marker="o", linestyle="--", linewidth=2.0, color="#1f77b4", alpha=0.7, label="Scenario 1 — Weighted Round Robin")
    ax1.plot(nls, [r["eff_load"] for r in s2["WPF"]], marker="^", linewidth=2.2, color="#2ca02c", label="Scenario 2 — Weighted Proportional Fair")
    ax1.plot(nls, [r["eff_load"] for r in s2["WRR"]], marker="^", linestyle="--", linewidth=2.0, color="#d62728", label="Scenario 2 — Weighted Round Robin")

    ax1.set_title("Delivered System Goodput vs. Offered Load", fontsize=11.3, fontweight="bold", pad=10)
    ax1.set_xlabel("Offered Network Load", fontsize=10.5)
    ax1.set_ylabel("Delivered Goodput (fraction of max capacity)", fontsize=10.5)
    ax1.set_xticks(nls + [1.00])
    ax1.set_xticklabels([f"{nl:.2f}" for nl in nls] + ["1.00"], fontsize=8.5, rotation=35, ha="right")
    ax1.set_xlim(0.16, 1.02)
    ax1.set_ylim(0.16, 1.03)
    ax1.grid(True, linestyle="--", alpha=0.45)
    ax1.legend(loc="upper left", fontsize=8.4, frameon=True)

    # Right: Radio Channels Lost to Signal Fading
    ax2.plot(nls, [r["fade_pct"] for r in s1["WRR"]], marker="o", linestyle="--", linewidth=2.1, color="#1f77b4", alpha=0.75, label="Scenario 1 — Weighted Round Robin")
    ax2.plot(nls, [r["fade_pct"] for r in s2["WRR"]], marker="^", linestyle="--", linewidth=2.1, color="#d62728", label="Scenario 2 — Weighted Round Robin")
    ax2.plot(nls, [r["fade_pct"] for r in s1["WPF"]], marker="o", linewidth=2.2, color="#1f77b4", label="Scenario 1 — Weighted Proportional Fair")
    ax2.plot(nls, [r["fade_pct"] for r in s2["WPF"]], marker="^", linewidth=2.2, color="#2ca02c", label="Scenario 2 — Weighted Proportional Fair")

    ax2.set_title("Radio Channels Lost to Signal Fading", fontsize=11.3, fontweight="bold", pad=10)
    ax2.set_xlabel("Offered Network Load", fontsize=10.5)
    ax2.set_ylabel("Channels Lost to Deep Fades (%)", fontsize=10.5)
    ax2.set_xticks(nls + [1.00])
    ax2.set_xticklabels([f"{nl:.2f}" for nl in nls] + ["1.00"], fontsize=8.5, rotation=35, ha="right")
    ax2.set_xlim(0.16, 1.02)
    ax2.set_ylim(0, 38)
    ax2.grid(True, linestyle="--", alpha=0.45)
    ax2.legend(loc="upper left", fontsize=8.4, frameon=True)

    plt.tight_layout()
    plt.savefig(out_path)
    plt.close(fig)


def main():
    s0 = load_scenario_csv("baseline_results.csv")
    s1 = load_scenario_csv("scenario1_results.csv")
    s2 = load_scenario_csv("scenario2_results.csv")

    labels_s1 = [
        "User 0 — High Priority (Weight 3, 75% channel availability)",
        "User 1 — Medium Priority (Weight 2, 75% channel availability)",
        "User 2 — Low Priority (Weight 1, 75% channel availability)",
    ]

    labels_s0 = [
        "User 0 — High Priority (Weight 3)",
        "User 1 — Medium Priority (Weight 2)",
        "User 2 — Low Priority (Weight 1)",
    ]
    
    plot_latency_chart(
        s0["WRR"],
        title="Baseline Scenario — Weighted Round Robin: Mean Latency vs. Network Load",
        out_path="scen0_wrr_latency.png",
        user_labels=labels_s0,
    )


    plot_latency_chart(
        s1["WRR"],
        title="Scenario 1 — Weighted Round Robin: Mean Latency vs. Network Load",
        out_path="scen1_wrr_latency.png",
        user_labels=labels_s1,
        eff_cap=0.75,
    )
    plot_latency_chart(
        s1["WPF"],
        title="Scenario 1 — Weighted Proportional Fair: Mean Latency vs. Network Load",
        out_path="scen1_wpf_latency.png",
        user_labels=labels_s1,
    )

    labels_s2 = [
        "User 0 — High Priority (Weight 3, 55% availability — cell edge)",
        "User 1 — Medium Priority (Weight 2, 75% availability — mid-cell)",
        "User 2 — Low Priority (Weight 1, 90% availability — near antenna)",
    ]
    plot_latency_chart(
        s2["WRR"],
        title="Scenario 2 — Weighted Round Robin: Mean Latency vs. Network Load",
        out_path="scen2_wrr_latency.png",
        user_labels=labels_s2,
        eff_cap=0.70,
    )
    plot_latency_chart(
        s2["WPF"],
        title="Scenario 2 — Weighted Proportional Fair: Mean Latency vs. Network Load",
        out_path="scen2_wpf_latency.png",
        user_labels=labels_s2,
    )

    plot_goodput_and_fading(s1, s2, "comparison_goodput_fading.png")
    print("Generated all 5 clean report-ready graphs.")


if __name__ == "__main__":
    main()
