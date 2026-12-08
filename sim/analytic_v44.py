"""v4.4 smart cow collar — analytic calculations: brown-out with C8,
new battery guard, reed bleed reset, power budget, payload bytes.
ANALYTIC / CALCULATED, not SPICE and not bench measurements. Every
assumption is stated next to the number it feeds.

Brown-out (extends v4.3-sim/adc_brownout.py, same exact-RC method):
  Cdec v4.4 = C1 47 + C2 10 + C8 47 = 104 uF nominal. X5R DC-bias
  derating: STATED central assumption 55% retained (sweep 50/55/60%);
  Grok's derated 2.41 V at 57 uF implies ~54% retained, consistent.
  TX 10 mA x 2 ms every 10 s; flash write 6 mA x 10 ms (v4.3) and
  6 mA x 2 ms chunks (v4.4, separated by >=50 ms sleep).
  Chunked writes are simulated as a pulse TRAIN (partial recharge
  between chunks), not as isolated pulses.

Guard (v4.4 thresholds, brief 2.1): flag < 3.30 V (no flash writes);
  radio off < 3.05 V, re-check every 60 s, resume above 3.10 V.
  Cell Voc(DoD) model from v4.3 (STATED): 3.6 V flat to 80% DoD,
  linear 3.6 -> 3.0 V for 80-95%, linear 3.0 -> 2.0 V for 95-100%.
  Usable 1,890 mAh = 70% of 2,700 mAh nominal.

Reed bleed (Q3 2N7002 + R15 1 kOhm):
  Bleed discharges the WHOLE VDD bulk (104 uF in v4.4, 57 uF in
  v4.3) through R15 + Q3 Rds(on) (~10 Ohm at Vgs 3.6 V, STATED).
  Module sleep draw (3 uA) is a negligible parallel path. No-bleed
  case: VDD drains through the module sleep current only.
  Cell current with the magnet held: R9 1 MOhm path only (Q3 gate
  draws nA). Q3 gate capacitance: Ciss 50 pF (LCSC page) + ~20 pF
  strays on the /Q2_G node, discharged through R9 1 MOhm.

Power: recomputed from v4.4-pcb/POWER_BUDGET.md inputs (1,890 mAh
  usable; sensor 1.0/1.5 uA datasheet Table 10 LOW_NOISE=0; FIFO
  1,760 bits/burst, 3 mA awake estimate; guard settle 45 ms per
  10 s advert at sleep current).

Payload: activity byte clip rates measured from the v4.4 12.5 Hz
  10 s feature frame (VeDBA, adults). Temperature byte: NO
  temperature channel exists in either dataset — UNTESTED.
"""
import json, math, os, sys

V44 = os.path.dirname(os.path.abspath(__file__))
V43 = os.path.abspath(os.path.join(V44, "..", "v4.3-sim"))
sys.path.insert(0, V43)
import adc_brownout as ab

OUT = os.path.join(V44, "outputs")
os.makedirs(OUT, exist_ok=True)


# ------------------------------------------------------- brown-out with C8
def pulse_train_min_v(voc, rint, cdec_uf, pulses, i_bg_ua=30.0):
    """Minimum rail over a train of pulses. pulses = list of
    (current_A, duration_s) followed by a gap (seconds) after each
    pulse except the last. Exact RC step solution; starts fully
    charged (resting). Returns (vmin, vend)."""
    r = rint
    c = cdec_uf * 1e-6
    tau = r * c
    i_bg = i_bg_ua * 1e-6
    v = voc - i_bg * r  # resting, fully recovered
    vmin = v
    for i, (i_pulse, t_pulse, t_gap) in enumerate(pulses):
        i_tot = i_bg + i_pulse
        v_inf = voc - i_tot * r
        v_end = v_inf + (v - v_inf) * math.exp(-t_pulse / tau)
        vmin = min(vmin, v_end)
        v = v_end
        if t_gap:
            v_inf2 = voc - i_bg * r
            v = v_inf2 + (v - v_inf2) * math.exp(-t_gap / tau)
    return round(vmin, 3), round(v, 3)


def brownout_section():
    # advert pulses: single 10 mA x 2 ms (10 s gap -> full recharge,
    # so the v4.3 pulse_min_v function applies)
    table = []
    for voc in (3.6, 3.5, 3.4, 3.3, 3.2, 3.1, 3.05, 3.0, 2.9):
        for rint in (5, 50, 100, 300):
            v104, _ = ab.pulse_min_v(voc, rint, cdec_uf=104.0)
            v57, _ = ab.pulse_min_v(voc, rint, cdec_uf=57.0)
            # derated at 55% retained
            v104d, _ = ab.pulse_min_v(voc, rint, cdec_uf=104.0 * 0.55)
            v57d, _ = ab.pulse_min_v(voc, rint, cdec_uf=57.0 * 0.55)
            table.append(dict(
                voc_v=voc, rint_ohm=rint,
                vmin_104uf_nominal=v104, vmin_57uf_nominal=v57,
                vmin_104uf_derated55=v104d, vmin_57uf_derated55=v57d,
                dip_104uf_nominal=round(voc - v104, 3),
                dip_57uf_nominal=round(voc - v57, 3),
                dip_104uf_derated55=round(voc - v104d, 3),
                dip_57uf_derated55=round(voc - v57d, 3),
                below_module_min_2p70_104uf_nominal=v104 < 2.70,
                below_module_min_2p70_104uf_derated=v104d < 2.70,
                trips_supervisor_nominal_2p93_104uf_derated=v104d < 2.93,
                trips_supervisor_band_low_2p857_104uf_derated=v104d < 2.857))
    # derating sweep at the headline case (3.0 V, 300 Ohm, advert)
    sweep = []
    for frac in (0.50, 0.55, 0.60, 0.70, 1.00):
        v104, _ = ab.pulse_min_v(3.0, 300, cdec_uf=104.0 * frac)
        v57, _ = ab.pulse_min_v(3.0, 300, cdec_uf=57.0 * frac)
        sweep.append(dict(retained_frac=frac,
                          cdec_104uf=round(104.0 * frac, 1),
                          vmin_104uf=v104, dip_104uf=round(3.0 - v104, 3),
                          cdec_57uf=round(57.0 * frac, 1),
                          vmin_57uf=v57, dip_57uf=round(3.0 - v57, 3)))
    # flash writes: full 6 mA x 10 ms vs chunked 5 x (6 mA x 2 ms,
    # 50 ms sleep between chunks)
    flash = []
    for voc in (3.6, 3.3, 3.05, 3.0):
        for cdec, label in ((104.0, "104uF nominal"),
                            (57.0, "57uF nominal"),
                            (104.0 * 0.55, "104uF derated55"),
                            (57.0 * 0.55, "57uF derated55")):
            vfull, _ = ab.pulse_min_v(voc, 300, cdec_uf=cdec,
                                      i_tx_ma=6.0, t_tx_ms=10.0)
            chunks = [(6e-3, 2e-3, 50e-3)] * 4 + [(6e-3, 2e-3, 0.0)]
            vchunk, _ = pulse_train_min_v(voc, 300, cdec, chunks)
            flash.append(dict(voc_v=voc, rint_ohm=300, cdec_label=label,
                              cdec_uf=round(cdec, 1),
                              vmin_full_10ms_write=vfull,
                              vmin_chunked_5x2ms=vchunk,
                              chunk_below_module_min_2p70=vchunk < 2.70))
    # rail recovery after a TX pulse (the 50 ms ignore rule)
    recovery = []
    for cdec, label in ((104.0, "104uF"), (57.0, "57uF")):
        tau_ms = 300 * cdec * 1e-6 * 1000
        recovery.append(dict(
            cdec_label=label, tau_ms_300ohm=round(tau_ms, 1),
            recovered_frac_at_45ms=round(1 - math.exp(-45.0 / tau_ms), 3),
            recovered_frac_at_50ms=round(1 - math.exp(-50.0 / tau_ms), 3),
            residual_dip_frac_at_50ms=round(math.exp(-50.0 / tau_ms), 3)))
    return dict(
        method=("exact RC step solution, periodic steady state "
                "(v4.3 pulse_min_v); chunked writes as a pulse train "
                "with 50 ms partial recharge; X5R derating STATED "
                "central 55% retained, swept 50-100%."),
        advert_table=table, derating_sweep_3p0V_300ohm=sweep,
        flash_writes=flash, rail_recovery_after_tx=recovery)


# ------------------------------------------------------- guard simulation
def guard_section():
    # DoD at which resting Voc crosses each v4.4 threshold, from the
    # piecewise-linear Voc(DoD) model (v4.3, STATED)
    def dod_at_voc(target):
        # Voc = 3.6 - (dod-0.80)/0.15*0.6 for dod in 0.80..0.95
        return round(0.80 + (3.6 - target) / 0.6 * 0.15, 4)
    rows = []
    for label, voc_thr in (("low_battery_flag_no_flash", 3.30),
                           ("resume_above", 3.10),
                           ("radio_off", 3.05)):
        dod = dod_at_voc(voc_thr)
        mah = round(dod * 2700)
        years_at_30ua = round(mah / 0.030 / 8760, 2)
        rows.append(dict(threshold=label, voc_v=voc_thr, dod=dod,
                         mah_used=mah, years_at_30ua_draw=years_at_30ua,
                         past_usable_1890mah_budget=mah - 1890,
                         past_usable_years=round(
                             (mah - 1890) / 0.030 / 8760, 2)))
    # v4.3 thresholds for comparison (flag 3.10, radio off 2.90)
    for label, voc_thr in (("v4.3_flag_3.10", 3.10),
                           ("v4.3_radio_off_2.90", 2.90)):
        dod = dod_at_voc(voc_thr) if voc_thr >= 3.0 else round(
            0.95 + (3.0 - voc_thr) / 1.0 * 0.05, 4)
        rows.append(dict(threshold=label, voc_v=voc_thr, dod=dod,
                         mah_used=round(dod * 2700),
                         years_at_30ua_draw=round(
                             dod * 2700 / 0.030 / 8760, 2),
                         past_usable_1890mah_budget=round(dod * 2700) - 1890,
                         past_usable_years=round(
                             (round(dod * 2700) - 1890) / 0.030 / 8760, 2)))
    # dip while the radio is on: worst case resting Voc just above the
    # radio-off threshold (3.05 V), Rint 300 Ohm, advert 10 mA x 2 ms
    dip_on = []
    for voc in (3.30, 3.10, 3.05):
        v104, _ = ab.pulse_min_v(voc, 300, cdec_uf=104.0)
        v104d, _ = ab.pulse_min_v(voc, 300, cdec_uf=104.0 * 0.55)
        dip_on.append(dict(
            resting_voc_v=voc, radio_on=voc >= 3.05,
            vmin_104uf_nominal=v104, margin_above_2p70_nominal=round(v104 - 2.70, 3),
            vmin_104uf_derated55=v104d,
            margin_above_2p70_derated=round(v104d - 2.70, 3)))
    # resting Voc at which the advert dip crosses the 2.70 V module
    # floor (scan Voc) — the point where the guard's blindness bites
    cross = []
    for cdec, label in ((104.0, "104uF nominal"),
                        (104.0 * 0.55, "104uF derated55"),
                        (57.0, "57uF nominal")):
        voc = 3.60
        while voc > 2.40:
            v, _ = ab.pulse_min_v(round(voc, 2), 300, cdec_uf=cdec)
            if v < 2.70:
                break
            voc -= 0.01
        cross.append(dict(cdec_label=label,
                          resting_voc_where_dip_crosses_2p70=round(voc, 2),
                          radio_still_on_there=round(voc, 2) >= 3.05))
    return dict(
        method=("Voc(DoD) STATED model from v4.3; thresholds applied to "
                "the RESTING reading (the guard samples before each "
                "advert after ~10 s recovery, so it cannot see the "
                "in-pulse sag)."),
        thresholds_vs_discharge=rows,
        dip_while_radio_on_300ohm=dip_on,
        dip_crosses_module_floor=cross)


# ------------------------------------------------------- reed bleed
def bleed_section():
    # VDD bulk: v4.4 = C1 47 + C2 10 + C8 47 = 104 uF (+ C7 10 nF, negligible)
    # v4.3 = 57 uF. Bleed path R15 1 kOhm + Q3 Rds(on) ~10 Ohm (STATED).
    def t_to_uvlo(cdec_uf, v0, r_ohm=1010.0, uvlo=1.63):
        tau_s = r_ohm * cdec_uf * 1e-6
        return round(tau_s * math.log(v0 / uvlo) * 1000, 1)  # ms
    rows = []
    for cdec, label in ((104.0, "v4.4 104uF"), (57.0, "v4.3 57uF")):
        for v0 in (3.6, 3.3, 3.0):
            rows.append(dict(cdec_label=label, start_v=v0,
                             ms_to_uvlo_1p63=t_to_uvlo(cdec, v0),
                             within_t4_100ms=t_to_uvlo(cdec, v0) <= 100))
    # no-bleed: VDD drains through the module sleep current only
    no_bleed = []
    for cdec, label in ((104.0, "v4.4 104uF"), (57.0, "v4.3 57uF")):
        for i_sleep_ua in (3.0,):
            for v0 in (3.6, 3.0):
                t_s = cdec * 1e-6 * (v0 - 1.63) / (i_sleep_ua * 1e-6)
                no_bleed.append(dict(cdec_label=label, start_v=v0,
                                     sleep_ua=i_sleep_ua,
                                     seconds_to_uvlo=round(t_s, 1)))
    # cell current with the magnet held: R9 1 MOhm from VBAT_RAW to
    # GND through the reed; Q3 gate draws nA; divider draws nothing
    # (VDD is discharged, R13 top is on VDD).
    held = []
    for vbat in (3.6, 3.3, 3.0):
        i_r9_ua = vbat / 1e6 * 1e6
        held.append(dict(vbat_v=vbat, cell_current_r9_ua=round(i_r9_ua, 2),
                         within_t4_4ua=i_r9_ua <= 4.0))
    # /Q2_G fall time when the reed opens: R9 1 MOhm x (Ciss 50 pF +
    # ~20 pF strays) — the gate capacitance the brief cites
    tau_q2g_us = 1e6 * (50e-12 + 20e-12) * 1e6
    return dict(
        method=("RC discharge VDD(t) = V0 exp(-t/(R*C)); bleed R = "
                "R15 1 kOhm + Q3 Rds(on) ~10 Ohm (STATED); no-bleed "
                "drains at the module sleep current only (3 uA, "
                "STATED); /Q2_G node Ciss 50 pF (LCSC page) + 20 pF "
                "strays (assumed)."),
        bleed_ms_to_uvlo=rows,
        no_bleed_seconds_to_uvlo=no_bleed,
        cell_current_magnet_held_ua=held,
        q2g_fall_tau_us=round(tau_q2g_us, 1),
        q2g_note=("Reed close drives /Q2_G through the reed contact "
                  "(~Ohms) — rise is ns. Reed open: /Q2_G falls through "
                  "R9 (tau ~70 us), so Q2 turn-on stays ~1 ms as the "
                  "brief claims; the gate capacitance does not slow it "
                  "materially."))


# ------------------------------------------------------- power
def power_section():
    usable_mah = 1890.0

    def years(ua):
        return round(usable_mah / (ua / 1000.0) / 8760.0, 2)
    totals = {k: dict(avg_ua=v, hours=round(usable_mah / (v / 1000.0)),
                      years=years(v))
              for k, v in (("12.5Hz_10s_adverts", 30.0),
                           ("25Hz_10s_adverts", 40.4),
                           ("25Hz_2s_adverts", 58.0))}
    # guard settle: 45 ms sleep per 10 s advert at ~3 uA sleep
    guard_settle_ua = 0.045 / 10.0 * 3.0
    # sleep sensitivity (same decomposition as v4.3): residual
    # sleep+advert+classification = 18.7 uA @12.5 Hz with the 1 uA
    # chip sleep inside it
    sens = {}
    for sleep_ua, label in ((1.0, "chip deep sleep 1 uA"),
                            (7.2, "module deep sleep, no broadcast 7.2 uA"),
                            (50.58, "module deep sleep WITH 1 s broadcast "
                                    "50.58 uA (bound only)")):
        t125 = 1.0 + 10.3 + (18.7 - 1.0) + sleep_ua
        t25 = 1.5 + 20.6 + (18.3 - 1.0) + sleep_ua
        t125_400k = 1.0 + 5.2 + (18.7 - 1.0) + sleep_ua
        t25_400k = 1.5 + 10.3 + (18.3 - 1.0) + sleep_ua
        sens[label] = dict(
            total_12p5Hz_ua=round(t125, 1), life_12p5Hz_yr=years(t125),
            total_25Hz_ua=round(t25, 1), life_25Hz_yr=years(t25),
            total_12p5Hz_400kHz_ua=round(t125_400k, 1),
            life_12p5Hz_400kHz_yr=years(t125_400k),
            total_25Hz_400kHz_ua=round(t25_400k, 1),
            life_25Hz_400kHz_yr=years(t25_400k),
            t2_avg_bar_12p5Hz_35ua_pass=t125 <= 35,
            t2_avg_bar_12p5Hz_35ua_pass_400kHz=t125_400k <= 35)
    return dict(
        method=("recomputed from v4.4-pcb/POWER_BUDGET.md inputs; "
                "1,890 mAh usable; FIFO 1,760 bits/burst, 3 mA awake "
                "(estimate); sensor 1.0/1.5 uA (datasheet Table 10, "
                "LOW_NOISE=0). Q3/R15 add 0 uA with the reed open."),
        headline_totals_recomputed=totals,
        guard_settle_cost_ua=round(guard_settle_ua, 4),
        guard_settle_note=("45 ms / 10 s x 3 uA sleep = 0.0135 uA; "
                           "the README's ~0.1 uA is a conservative "
                           "rounding that also covers the wake/sample. "
                           "A busy-wait would be +13.5 uA."),
        sleep_sensitivity=sens,
        t2_pass_bars=dict(sleep_no_advert_ua=10, avg_12p5Hz_ua=35,
                          avg_25Hz_ua=45))


# ------------------------------------------------------- payload
def payload_section():
    import pandas as pd
    feat_path = os.path.join(
        OUT, "features_v44_12.5hz_10s.csv")
    if not os.path.exists(feat_path):
        feat_path = os.path.join(
            V43, "outputs", "features_v43_12.5hz_10s.csv")
    df = pd.read_csv(feat_path, usecols=["vedba", "dataset"])
    adults = df[df.dataset == "primary"]["vedba"].values  # g
    allw = df["vedba"].values
    def stats(vals):
        import numpy as _np
        vals = _np.array(sorted(vals))
        n = len(vals)
        return dict(n=n,
                    p50_mg=round(float(_np.percentile(vals, 50)) * 1000),
                    p90_mg=round(float(_np.percentile(vals, 90)) * 1000),
                    p99_mg=round(float(_np.percentile(vals, 99)) * 1000),
                    max_mg=round(float(vals.max()) * 1000),
                    clip_2mg_steps_pct=round(
                        float((vals > 0.510).mean()) * 100, 2),
                    clip_4mg_steps_pct=round(
                        float((vals > 1.020).mean()) * 100, 2))
    return dict(
        method=("VeDBA from the 12.5 Hz 10 s feature frame (adults + "
                "calves); 2 mg steps clip at 510 mg (v4.3), 4 mg steps "
                "clip at 1,020 mg (v4.4)."),
        feature_file=os.path.basename(feat_path),
        adults=stats(adults), all_windows=stats(allw),
        temperature_byte=("UNTESTED — neither dataset has a temperature "
                          "channel (KX122/AX3 accelerometers only). The "
                          "DW12 OUT_T trend-only behaviour (+/-15 C "
                          "offset, die temperature) is a datasheet "
                          "figure, not validated here."))


def main():
    adc = ab.adc_section()
    out = dict(version="v4.4-analytic", date="2026-12-01",
               adc_nominal_4pf_5pf_stray=adc["nominal_4pf_5pf_stray"],
               brownout=brownout_section(),
               guard=guard_section(),
               bleed=bleed_section(),
               power=power_section(),
               payload=payload_section())
    path = os.path.join(OUT, "analytic_v44.json")
    with open(path, "w") as fh:
        json.dump(out, fh, indent=2)
    print(f"[wrote] {path}")
    a = out["adc_nominal_4pf_5pf_stray"]["with_c7"]
    print(f"ADC with C7: total "
          f"{a['settle_residual_mv'] + a['kickback_residual_mv']:.2f} mV")
    for row in out["brownout"]["advert_table"]:
        if row["voc_v"] in (3.3, 3.0) and row["rint_ohm"] == 300:
            print(f"advert Voc={row['voc_v']} 300ohm: "
                  f"104uF Vmin={row['vmin_104uf_nominal']} "
                  f"(dip {row['dip_104uf_nominal']}), "
                  f"57uF Vmin={row['vmin_57uf_nominal']} "
                  f"(dip {row['dip_57uf_nominal']}), "
                  f"104uF derated Vmin={row['vmin_104uf_derated55']} "
                  f"(dip {row['dip_104uf_derated55']})")
    for row in out["guard"]["thresholds_vs_discharge"]:
        if row["threshold"] in ("low_battery_flag_no_flash", "radio_off",
                                "resume_above"):
            print(f"guard {row['threshold']}: DoD={row['dod']} "
                  f"({row['mah_used']} mAh, {row['years_at_30ua_draw']} yr "
                  f"at 30 uA; +{row['past_usable_years']} yr past the "
                  f"1,890 mAh usable budget)")
    for row in out["bleed"]["bleed_ms_to_uvlo"]:
        if row["cdec_label"] == "v4.4 104uF":
            print(f"bleed {row['cdec_label']} from {row['start_v']} V: "
                  f"{row['ms_to_uvlo_1p63']} ms "
                  f"(T4 <=100 ms: {row['within_t4_100ms']})")
    print("payload adults:", out["payload"]["adults"])
    print("power:", {k: v["years"] for k, v in
                     out["power"]["headline_totals_recomputed"].items()})


if __name__ == "__main__":
    main()
