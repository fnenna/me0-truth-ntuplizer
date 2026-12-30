# ME0 truth ntuplizer

CMSSW package `GenAnalysis/ME0Truth`: an ntuple to measure the muon efficiency and fake rate
in the HGCAL / ME0 (GE0) region, with the truth-graph association of the muon inner tracks and
of the muon segments (DT, CSC, GEM). It is used to study the muon ID with the HGCAL Kalman
Filter.

The matching criterion, for example purity >= 0.6, is chosen in the analysis: the ntuple stores
the purity, a continuous quantity.

## Content

| File | What it does |
|---|---|
| `plugins/ME0TruthNtuplizer.cc` | the ntuplizer (trees `me0truth/trackerMuons` and `me0truth/genMuons`) |
| `python/me0Truth_cff.py` | `addME0Truth(process, outputFile, ...)` adds the ntuplizer to a process |
| `test/setup_configs.sh` | makes `step3_RECO_cfg.py` with `cmsDriver.py` |
| `test/step3_me0truth_cfg.py` | step3 RECO + track truth associator + ntuplizer |
| `test/run_test.sh` | runs `step3_me0truth_cfg.py` on a few events |
| `scripts/plot_eff_fake.py` | efficiency and fake rate vs pt and \|eta\| from the ntuple |

## Setup

The package needs two branches of [fnenna/cmssw](https://github.com/fnenna/cmssw) on top of
`CMSSW_20_1_0_pre7`:

- `me0id-kf-me0truth-master`: the HGCAL Kalman Filter and the KF muon ID in TICL, which sets
  `isPFMuon`;
- `muon-segment-truth-assoc`: the truth associators of the muon segments, on the strip / wire
  level Muon channel of the truth hit index.

```bash
cmsrel CMSSW_20_1_0_pre7
cd CMSSW_20_1_0_pre7/src
cmsenv
git cms-init
git cms-merge-topic fnenna:me0id-kf-me0truth-master
git cms-merge-topic fnenna:muon-segment-truth-assoc
git clone https://github.com/fnenna/me0-truth-ntuplizer.git GenAnalysis/ME0Truth
scram b -j 8
```

## Test on a few events

The input is a step2 file (DIGI, L1, HLT) with the truth graph (`truthLogicalGraphProducer`).
For the segment truth at the strip / wire level, the step2 must be made with
`muon-segment-truth-assoc` and keep the muon digi sim links (FEVTDEBUGHLT). With an older step2
the Muon channel of the hit index has only the DetId: the segment truth falls back to the
chamber / layer level.

```bash
cd $CMSSW_BASE/src/GenAnalysis/ME0Truth/test
./run_test.sh root://eosuser.cern.ch//eos/user/<path>/step2.root 2
```

`run_test.sh` makes `step3_RECO_cfg.py` the first time it runs (`setup_configs.sh me0id`). The
output goes to `test/run/`: `me0_truth.root` and `log.txt`.

The option `recoContent=slim` (default `none`) also writes `step3.root`, with the products
needed to redo the analysis without the RECO (about 10 MB/event).

## Ntuple

The purity of a track is its shared rechits divided by its rechits, with respect to one truth
particle. The purity of a segment is the same, on its rechits (GEM: strips of the clusters, CSC:
strips, DT: wires). The arbitrated segments of a muon are the DT / CSC / GEM segments that are
the best in their chamber and belong to the track, as in `reco::Muon::numberOfMatches`.

**`trackerMuons`**: one entry per reco muon with an inner track (no selection on the muon
type: use the `isGlobal`, `isTracker`, `isPFMuon` flags in the analysis).

| Branch | Content |
|---|---|
| `pt`, `eta`, `phi` | kinematics |
| `isGlobal`, `isTracker`, `isPFMuon` | muon flags |
| `trkMuPurity` | purity of the track w.r.t. the best truth muon (0 if none) |
| `seg_subdet`, `seg_muPurity` | the arbitrated segments of the muon: subdetector (1 DT, 2 CSC, 4 GEM) and purity w.r.t. the best truth muon of the track (0 if none) |
| `matchCategory` | the best truth muon of the track vs that of the segments (see below) |
| `isMatched` | `matchCategory == 0`: track and segments from the same truth muon |

The best truth muon of the track is the one with the highest purity; the best truth muon of the
segments is the one with the highest purity summed over the segments.

| `matchCategory` | Name | Meaning |
|---|---|---|
| 0 | matched | track and segments: the same truth muon |
| 1 | differentMuons | track and segments: two different truth muons |
| 2 | trackOnly | track: a truth muon; segments: no hit of a truth muon |
| 3 | segmentsOnly | segments: a truth muon; track: no hit of a truth muon |
| 4 | noMuon | segments, but neither they nor the track have hits of a truth muon |
| 5 | noSegments | no arbitrated segment; track: a truth muon |
| 6 | noSegmentsNoMuon | no arbitrated segment; track: no hit of a truth muon |

The categories use no purity threshold: combine them with `trkMuPurity` and `seg_muPurity` in
the analysis.

Fake rate at a threshold X: the fraction of muons with `trkMuPurity < X`. A requirement on the
segments, for example every `seg_muPurity >= X`, makes the match a track + segment one.

**`genMuons`**: one entry per truth muon with `pt > muonMinPt` (no cut in eta: the
kinematic window is chosen in the analysis).

| Branch | Content |
|---|---|
| `graph_pt`, `graph_eta`, `graph_phi` | kinematics of the truth-graph particle: the GEN momentum for GEN+SIM particles, the SimTrack momentum for SIM-only ones |
| `isSignal` | the muon is not from pileup |
| `cand_*` | every reco muon whose track shares hits with the truth muon: `cand_pt`, `cand_eta`, `cand_isGlobal`, `cand_isTracker`, `cand_isPFMuon`, `cand_trkPurity` (purity of its track w.r.t. this truth muon), `cand_segSubdet` and `cand_segPurity` (one vector per candidate: its arbitrated segments and their purity w.r.t. this truth muon), `cand_matchCategory` (the `matchCategory` of the reco muon), `cand_isMatched` (matched, and its truth muon is this one) |

Efficiency at a threshold X: the fraction of truth muons with a candidate with
`cand_trkPurity >= X`. Add a flag, for example `cand_isPFMuon == 1`, for the efficiency of that
muon selection.

## Plots

`scripts/plot_eff_fake.py` makes the efficiency and fake-rate plots vs pt and |eta|. Run it in
cmsenv, which provides uproot, awkward, matplotlib, mplhep and scipy:

```bash
python3 scripts/plot_eff_fake.py "test/run/me0_truth*.root" --out plots --purity 0.5
```

| Option | Default | Meaning |
|---|---|---|
| `--purity` | 0.5 | purity threshold X |
| `--match` | `track trackSeg` | `track`: `trkMuPurity >= X`; `trackSeg`: also `isMatched` and every segment purity >= X |
| `--eta` | 2.0 2.8 | \|eta\| window of the pt plots |
| `--pt` | 2 inf | pt window of the \|eta\| plots |
| `--with-pileup` | off | efficiency also for the pileup truth muons (default: `isSignal` only) |
| `--categories-sel` | `PF` | selection of the match-category plot (`tracker`, `global`, `PF`) |

For each match it writes `eff_vs_pt`, `eff_vs_eta`, `fake_vs_pt` and `fake_vs_eta`, with one
series per selection (tracker, global, PF), and `categories_vs_eta_<sel>`, the fraction of
the selected reco muons in each match category. The legend gives the integral in the window.
The error bars are the 68% Clopper-Pearson intervals.
