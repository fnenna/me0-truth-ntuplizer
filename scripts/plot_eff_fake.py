#!/usr/bin/env python3
"""Efficiency and fake rate vs pt and |eta| from the ME0TruthNtuplizer ntuple.

Run in cmsenv (uproot, awkward, matplotlib, mplhep, scipy):
    python3 plot_eff_fake.py "../test/run/me0_truth*.root" --out plots
    python3 plot_eff_fake.py "ntuples/*.root" --purity 0.6 --match track trackSeg --eta 2.0 2.8

Definitions, at a purity threshold X (--purity):
  match "track"     the track: trkMuPurity >= X
  match "trackSeg"  the track and the segments from the same truth muon (isMatched), with
                    trkMuPurity >= X and every segment purity >= X
  efficiency  truth muons (isSignal, unless --with-pileup) with a candidate that is matched to
              them and passes the selection (isTracker / isGlobal / isPFMuon)
  fake rate   reco muons passing the selection that are not matched
The pt plots use the |eta| window --eta, the |eta| plots the pt window --pt. One plot per
quantity and match, with one series per selection, and the match categories of the reco
muons vs |eta| (--categories-sel).
"""

import argparse
import glob
import os

import awkward as ak
import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt  # noqa: E402
import mplhep as hep  # noqa: E402
import numpy as np  # noqa: E402
import uproot  # noqa: E402
from scipy.stats import beta  # noqa: E402

SELECTIONS = {"tracker": "isTracker", "global": "isGlobal", "PF": "isPFMuon"}
CATEGORIES = ["matched", "differentMuons", "trackOnly", "segmentsOnly", "noMuon", "noSegments", "noSegmentsNoMuon"]
RECO_BRANCHES = ["pt", "eta", "trkMuPurity", "seg_muPurity", "matchCategory", "isMatched", *SELECTIONS.values()]
GEN_BRANCHES = ["graph_pt", "graph_eta", "isSignal", "cand_trkPurity", "cand_segPurity", "cand_isMatched",
                *("cand_" + flag for flag in SELECTIONS.values())]
PT_BINS = np.array([0.5, 1, 1.5, 2, 2.5, 3, 4, 5, 7, 10, 15, 20, 30, 50])
ETA_BINS = np.round(np.arange(1.5, 3.01, 0.1), 2)
# CMS 10-colour palette, in a fixed order: a series keeps its colour in every plot
COLORS = ["#3f90da", "#ffa90e", "#bd1f01", "#94a4a2", "#832db6", "#a96b59", "#e76300", "#b9ac70", "#717581",
          "#92dadd"]


def read(pattern):
    files = sorted(glob.glob(pattern))
    if not files:
        raise SystemExit("no file matches %r" % pattern)
    print("%d files" % len(files))
    reco = uproot.concatenate([f + ":me0truth/trackerMuons" for f in files], RECO_BRANCHES, library="ak")
    gen = uproot.concatenate([f + ":me0truth/genMuons" for f in files], GEN_BRANCHES, library="ak")
    return reco, gen


def recoIsReal(r, x, match):
    real = r.trkMuPurity >= x
    if match == "trackSeg":
        real = real & (r.isMatched == 1) & ak.all(r.seg_muPurity >= x, axis=1)
    return real


def candIsMatched(g, x, match):
    ok = g.cand_trkPurity >= x
    if match == "trackSeg":
        ok = ok & (g.cand_isMatched == 1) & ak.all(g.cand_segPurity >= x, axis=2)
    return ok


def ratio(values, passed, bins):
    """passed / total per bin, with the 68% Clopper-Pearson interval."""
    total = np.histogram(values, bins)[0]
    npass = np.histogram(values[passed], bins)[0]
    with np.errstate(invalid="ignore", divide="ignore"):
        eff = npass / total
        lo = np.where(npass > 0, beta.ppf(0.1587, npass, total - npass + 1), 0.0)
        hi = np.where(npass < total, beta.ppf(0.8413, npass + 1, total - npass), 1.0)
    eff[total == 0] = np.nan
    return eff, np.nan_to_num(eff - lo), np.nan_to_num(hi - eff), npass.sum(), total.sum()


def plot(series, bins, xlabel, ylabel, path, args, logx=False, ncol=1, counts=True):
    """series: {label: (values, passed)} on the same axes."""
    fig, ax = plt.subplots()
    centers = 0.5 * (bins[1:] + bins[:-1])
    halfwidth = 0.5 * (bins[1:] - bins[:-1])
    for (label, (values, passed)), color in zip(series.items(), COLORS):
        eff, down, up, npass, ntot = ratio(values, passed, bins)
        integral = npass / ntot if ntot else float("nan")
        ax.errorbar(centers, eff, xerr=halfwidth, yerr=[down, up], fmt="o", markersize=5, linewidth=1.5,
                    color=color,
                    label="%s (%.3f, %d/%d)" % (label, integral, npass, ntot) if counts else "%s (%.3f)" % (label, integral))
    ax.set_xlabel(xlabel)
    ax.set_ylabel(ylabel)
    ax.set_ylim(0, 1.4)
    if logx:
        ax.set_xscale("log")
    ax.legend(loc="upper left", ncol=ncol, fontsize="x-small" if ncol > 1 else "small", title=args.title,
              title_fontsize="small")
    hep.cms.label("", data=False, rlabel=args.rlabel, ax=ax, fontsize=18)
    fig.savefig(path + ".png", bbox_inches="tight")
    fig.savefig(path + ".pdf", bbox_inches="tight")
    plt.close(fig)
    print("  " + path + ".png")


def plotCategories(r, name, path, args):
    """Fraction of the reco muons passing the selection in each match category vs |eta|."""
    sel = r[(r[SELECTIONS[name]] == 1) & (r.pt > args.pt[0]) & (r.pt < args.pt[1])]
    aeta = np.abs(ak.to_numpy(sel.eta))
    category = ak.to_numpy(sel.matchCategory)
    series = {name: (aeta, category == i) for i, name in enumerate(CATEGORIES)}
    plot(series, ETA_BINS, r"reco $|\eta|$", "fraction of %s muons" % name, path, args, ncol=2, counts=False)


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("files", help="ntuple files (glob pattern, quoted)")
    p.add_argument("--out", default="plots", help="output directory")
    p.add_argument("--purity", type=float, default=0.5, help="purity threshold X")
    p.add_argument("--match", nargs="+", default=["track", "trackSeg"], choices=["track", "trackSeg"])
    p.add_argument("--eta", nargs=2, type=float, default=[2.0, 2.8], help="|eta| window of the pt plots")
    p.add_argument("--pt", nargs=2, type=float, default=[2.0, 1e9], help="pt window of the |eta| plots")
    p.add_argument("--with-pileup", action="store_true", help="efficiency also for the pileup truth muons")
    p.add_argument("--categories-sel", default="PF", choices=list(SELECTIONS), help="selection of the category plot")
    p.add_argument("--rlabel", default="PU 200 (14 TeV)")
    args = p.parse_args()

    hep.style.use("CMS")
    os.makedirs(args.out, exist_ok=True)
    reco, gen = read(args.files)
    if not args.with_pileup:
        gen = gen[gen.isSignal == 1]
    print("%d reco muons, %d truth muons" % (len(reco), len(gen)))

    # pt plots in the |eta| window, |eta| plots in the pt window
    rEta, rPt = np.abs(reco.eta), reco.pt
    gEta, gPt = np.abs(gen.graph_eta), gen.graph_pt
    rInEta = (rEta > args.eta[0]) & (rEta < args.eta[1])
    rInPt = (rPt > args.pt[0]) & (rPt < args.pt[1])
    gInEta = (gEta > args.eta[0]) & (gEta < args.eta[1])
    gInPt = (gPt > args.pt[0]) & (gPt < args.pt[1])
    etaText = r"%.1f < $|\eta|$ < %.1f" % tuple(args.eta)
    ptText = r"$p_T$ > %g GeV" % args.pt[0] if args.pt[1] >= 1e8 else r"%g < $p_T$ < %g GeV" % tuple(args.pt)

    for match in args.match:
        real = recoIsReal(reco, args.purity, match)
        candOk = candIsMatched(gen, args.purity, match)
        effPt, effEta, fakePt, fakeEta = {}, {}, {}, {}
        for name, flag in SELECTIONS.items():
            found = ak.to_numpy(ak.any(candOk & (gen["cand_" + flag] == 1), axis=1))
            fake = ak.to_numpy(~real)
            sel = ak.to_numpy(reco[flag] == 1)
            effPt[name] = (ak.to_numpy(gPt[gInEta]), found[ak.to_numpy(gInEta)])
            effEta[name] = (ak.to_numpy(gEta[gInPt]), found[ak.to_numpy(gInPt)])
            m = sel & ak.to_numpy(rInEta)
            fakePt[name] = (ak.to_numpy(rPt)[m], fake[m])
            m = sel & ak.to_numpy(rInPt)
            fakeEta[name] = (ak.to_numpy(rEta)[m], fake[m])

        print("match %s, purity >= %g" % (match, args.purity))
        base = os.path.join(args.out, "%s_p%g_" % (match, args.purity))
        args.title = "%s match, purity $\\geq$ %g, %s" % (match, args.purity, etaText)
        plot(effPt, PT_BINS, r"truth $p_T$ [GeV]", "efficiency", base + "eff_vs_pt", args, logx=True)
        plot(fakePt, PT_BINS, r"reco $p_T$ [GeV]", "fake rate", base + "fake_vs_pt", args, logx=True)
        args.title = "%s match, purity $\\geq$ %g, %s" % (match, args.purity, ptText)
        plot(effEta, ETA_BINS, r"truth $|\eta|$", "efficiency", base + "eff_vs_eta", args)
        plot(fakeEta, ETA_BINS, r"reco $|\eta|$", "fake rate", base + "fake_vs_eta", args)

    args.title = "match categories, %s" % ptText
    plotCategories(reco, args.categories_sel,
                   os.path.join(args.out, "categories_vs_eta_%s" % args.categories_sel), args)


if __name__ == "__main__":
    main()
