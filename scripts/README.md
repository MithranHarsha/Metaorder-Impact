# Figure scripts

The numerical pipeline is C++. These scripts do nothing but read what the C++
binaries write into `results/` and draw figures. No fitting, no filtering, no
aggregation happens here - if a number appears in a figure, it was computed in
C++ and is in a file under `results/`.

Every figure is produced by a script, never by hand in a notebook.

## Contract

The binaries write, and these scripts read:

| File | Written by | Columns / keys |
|---|---|---|
| `results/validation.json` | `run_validation` | per (beta, seed, N, F): `delta`, `delta_lo`, `delta_hi`, `Y`, `n_obs`, `n_days`, arm = `oracle`\|`reconstructed` |
| `results/impact_curve_<arm>_<tag>.csv` | `run_validation`, `run_binance` | `x_mean,y_mean,count` - binned Q/V_D vs I/sigma_D |
| `results/profile_<tag>.csv` | both | `z,mean_I,stderr_I,count` - execution profile and post-execution decay |
| `results/real_table.json` | `run_binance` | per (symbol, market): `delta`, CIs, `Y`, period, filters |

## Planned figures

- `plot_validation.py` -> Fig 1, the main figure: recovered delta vs true delta,
  oracle and reconstruction as separate series, bootstrap error bars, y = x
  reference line.
- `plot_impact.py` -> Fig 2: I/sigma vs Q/V on log-log axes, oracle vs
  reconstructed. Also reused for the real-data version later.
- `plot_sensitivity.py` -> Fig 3: recovered delta against N and F.
- `plot_profile.py` -> Fig 4: impact during execution and decay afterwards.

Not written yet: they land with the numbers they plot.
