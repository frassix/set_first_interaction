#!/usr/bin/env python3
# Compare an analog and a forced-first-interaction cosima run of the same setup.
# edited by Andrea Frassà, 12/15/26: new file
#
# Usage:
#   python3 CompareAnalogForced.py analog.sim[.gz] forced.sim[.gz] PHOT 300 [--cpu Ta Tf] [--plot out.png]
#     PHOT   = forced type (COMP, PHOT, PAIR, RAYL), 300 = beam energy in keV
#     --cpu  = "Total CPU time spent in run" (s) printed by cosima for the two runs
#
# What it checks (analog = events whose first primary interaction is the forced type,
# forced = all events with weight w from the CC line):
#   1. probability of the forced type first:   analog n/N   vs   forced sum(w)/N
#   2. where it happens (x and z of the first interaction) - weighted histograms
#   3. what happens after (total deposited energy) - weighted histograms
#   4. every OK forced event really starts with the forced type
# and the speed-up: figure of merit FOM = 1/(rel. error^2 * CPU time) for the
# photopeak rate of forced-type-first events.

import argparse, gzip, math, sys

SKIP = ("INIT", "ENTR", "EXIT")   # not interactions


def open_any(path):
  return gzip.open(path, "rt") if path.endswith(".gz") else open(path)


def read_sim(path):
  """Returns (events, N simulated). Event = dict(first=(proc, x, z) or None, edep, w, status)"""
  events, n_sim, version = [], 0, 25
  ev = None

  def close(e):
    if e is not None: events.append(e)

  with open_any(path) as f:
    for line in f:
      if line.startswith("Version"):
        version = int(line.split()[1])
      elif line.startswith("SE"):
        close(ev)
        ev = dict(first=None, done=False, edep=0.0, w=None, status=None)
      elif ev is None:
        if line.startswith("TS"): n_sim += int(line.split()[1])
        continue
      elif line.startswith("IA "):
        if ev["done"]: continue
        proc, rest = line[3:].split(None, 1)
        if proc in SKIP: continue
        t = rest.split(";")
        if int(t[1]) != 1: continue             # origin 1 = the primary
        ev["done"] = True
        if proc == "ESCP": continue             # primary left without interacting
        p = 3 if version == 15 else 4           # version 15 has no time field
        ev["first"] = (proc, float(t[p]), float(t[p + 2]))
      elif line.startswith("HTsim"):
        ev["edep"] += float(line[6:].split(";")[4])
      elif line.startswith("CC ForcedFirstInteraction"):
        t = line.split()
        ev["status"], ev["w"] = t[4], float(t[5])
      elif line.startswith("TS"):
        n_sim += int(line.split()[1])
  close(ev)
  return events, (n_sim if n_sim > 0 else len(events))


def chi2_pvalue(chi2, ndf):
  # Wilson-Hilferty approximation of P(chi2 > x), good enough for ndf >= 3
  if ndf <= 0: return 1.0
  z = ((chi2 / ndf) ** (1/3) - (1 - 2/(9*ndf))) / math.sqrt(2/(9*ndf))
  return 0.5 * math.erfc(z / math.sqrt(2))


def histo(values, weights, lo, hi, nb):
  s, s2 = [0.0]*nb, [0.0]*nb
  for v, w in zip(values, weights):
    if lo <= v < hi:
      b = int((v - lo) / (hi - lo) * nb)
      s[b] += w; s2[b] += w*w
  return s, s2


def compare(name, a_vals, f_vals, f_w, Na, Nf, lo, hi, nb):
  """Per simulated photon: analog n/Na vs forced sum(w)/Nf, chi2 over bins"""
  a, _ = histo(a_vals, [1.0]*len(a_vals), lo, hi, nb)
  f, f2 = histo(f_vals, f_w, lo, hi, nb)
  chi2, ndf, worst = 0.0, 0, 0.0
  for i in range(nb):
    va, vf = a[i] / Na**2, f2[i] / Nf**2
    if va + vf <= 0: continue
    pull = (a[i]/Na - f[i]/Nf) / math.sqrt(va + vf)
    chi2 += pull*pull; ndf += 1; worst = max(worst, abs(pull))
  pv = chi2_pvalue(chi2, ndf)
  print(f"  {name:<28} chi2/ndf = {chi2:6.1f}/{ndf:<3d}  p = {pv:5.3f}  max|pull| = {worst:4.2f}  {'OK' if pv > 1e-3 else 'FAIL'}")
  return pv > 1e-3, (a, f, f2, lo, hi, nb)


def main():
  ap = argparse.ArgumentParser()
  ap.add_argument("analog"); ap.add_argument("forced")
  ap.add_argument("type", choices=["COMP", "PHOT", "PAIR", "RAYL"])
  ap.add_argument("energy", type=float, help="beam energy [keV]")
  ap.add_argument("--cpu", nargs=2, type=float, metavar=("TA", "TF"))
  ap.add_argument("--nbins", type=int, default=20)
  ap.add_argument("--plot")
  A = ap.parse_args()

  ea, Na = read_sim(A.analog)
  ef, Nf = read_sim(A.forced)
  print(f"Analog: {Na} photons   Forced: {Nf} photons   forced type: {A.type}   E = {A.energy} keV\n")

  # Analog: keep events whose first primary interaction is the forced type
  sel = [e for e in ea if e["first"] and e["first"][0] == A.type]
  # Forced: all events with their weight
  no_cc = sum(1 for e in ef if e["w"] is None)
  failed = sum(1 for e in ef if e["status"] == "FAILED")
  wrong = sum(1 for e in ef if e["status"] == "OK" and (e["first"] is None or e["first"][0] != A.type))
  fw = [e for e in ef if e["w"] and e["first"]]
  w = [e["w"] for e in fw]
  sw, sw2 = sum(w), sum(x*x for x in w)

  ok = True
  print("Sanity (forced run):")
  print(f"  events without CC line: {no_cc}   FAILED: {failed}   OK but first IA not {A.type}: {wrong}  {'OK' if wrong == 0 else 'FAIL'}")
  print(f"  weights: min {min(w):.4g}  max {max(w):.4g}  mean {sw/len(w):.4g}   N_eff = (sum w)^2/sum w^2 = {sw*sw/sw2:.0f} of {len(w)}\n")
  ok &= (wrong == 0)

  # 1. Probability
  pa = len(sel) / Na; dpa = math.sqrt(pa*(1-pa)/Na)
  pf = sw / Nf;       dpf = math.sqrt(max(sw2/Nf - pf*pf, 0) / Nf)
  pull = (pa - pf) / math.sqrt(dpa**2 + dpf**2)
  print(f"1. P(first interaction = {A.type}):")
  print(f"  analog {pa:.5g} +- {dpa:.2g}    forced sum(w)/N {pf:.5g} +- {dpf:.2g}    pull {pull:+.2f}  {'OK' if abs(pull) < 4 else 'FAIL'}\n")
  ok &= abs(pull) < 4

  # 2.-3. Shapes (per simulated photon, so normalisation is tested too)
  print("2.-3. Distributions (analog counts/N vs forced sum(w)/N per bin):")
  def rng(vals):
    lo, hi = min(vals), max(vals); d = (hi - lo) * 1e-6 + 1e-9
    return lo - d, hi + d
  plots = {}
  for key, name, fa, ff in [
      ("x", "x of first interaction [cm]", lambda e: e["first"][1], lambda e: e["first"][1]),
      ("z", "z of first interaction [cm]", lambda e: e["first"][2], lambda e: e["first"][2]),
      ("e", "deposited energy / E0", lambda e: e["edep"]/A.energy, lambda e: e["edep"]/A.energy)]:
    av, fv = [fa(e) for e in sel], [ff(e) for e in fw]
    lo, hi = rng(av + fv)
    good, plots[key] = compare(name, av, fv, w, Na, Nf, lo, hi, A.nbins)
    ok &= good

  # Speed-up on the photopeak rate of forced-type-first events
  tol = max(1.0, 2e-3 * A.energy)
  pk_a = sum(1 for e in sel if abs(e["edep"] - A.energy) < tol)
  pk_w = [e["w"] for e in fw if abs(e["edep"] - A.energy) < tol]
  s, s2 = sum(pk_w), sum(x*x for x in pk_w)
  print(f"\nPhotopeak rate of {A.type}-first events (|Edep - E0| < {tol:g} keV):")
  if pk_a > 0 and s > 0:
    qa = pk_a / Na; rel_a = math.sqrt((1 - qa) / pk_a)
    qf = s / Nf;    rel_f = math.sqrt(max(s2/Nf - qf*qf, 0) / Nf) / qf
    pull = (qa - qf) / math.sqrt((qa*rel_a)**2 + (qf*rel_f)**2)
    print(f"  analog {qa:.5g} +- {100*rel_a:.2g}%    forced {qf:.5g} +- {100*rel_f:.2g}%    pull {pull:+.2f}")
    gain_n = (rel_a**2 * Na) / (rel_f**2 * Nf)
    print(f"  variance gain per simulated photon: {gain_n:.3g}x")
    if A.cpu:
      fom_a, fom_f = 1/(rel_a**2 * A.cpu[0]), 1/(rel_f**2 * A.cpu[1])
      print(f"  CPU per photon: analog {1e6*A.cpu[0]/Na:.3g} us   forced {1e6*A.cpu[1]/Nf:.3g} us")
      print(f"  FOM = 1/(rel.err^2 * T): analog {fom_a:.3g}  forced {fom_f:.3g}   ==> real speed-up {fom_f/fom_a:.3g}x")
    else:
      print("  (pass --cpu Ta Tf for the real speed-up = variance gain x CPU-per-photon ratio)")
  else:
    print(f"  not enough analog events in the peak ({pk_a}) - simulate more analog photons")

  if A.plot:
    try:
      import matplotlib; matplotlib.use("Agg"); import matplotlib.pyplot as plt
      fig, ax = plt.subplots(1, 3, figsize=(15, 4))
      for i, (k, lab) in enumerate([("x", "x [cm]"), ("z", "z [cm]"), ("e", "Edep / E0")]):
        a, f, f2, lo, hi, nb = plots[k]
        c = [lo + (j + 0.5)*(hi - lo)/nb for j in range(nb)]
        ax[i].errorbar(c, [v/Na for v in a], [math.sqrt(v)/Na for v in a], fmt="o", label="analog")
        ax[i].errorbar(c, [v/Nf for v in f], [math.sqrt(v)/Nf for v in f2], fmt="s", mfc="none", label="forced x w")
        ax[i].set_xlabel(lab); ax[i].set_yscale("log")
      ax[0].set_ylabel("per simulated photon"); ax[0].legend()
      fig.tight_layout(); fig.savefig(A.plot, dpi=120)
      print(f"\nPlot: {A.plot}")
    except ImportError:
      print("\n(no matplotlib - no plot)")

  print("\nRESULT:", "ALL CHECKS PASSED" if ok else "SOME CHECKS FAILED")
  sys.exit(0 if ok else 1)


if __name__ == "__main__":
  main()
