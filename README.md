# ME0 truth ntuplizer

CMSSW package `GenAnalysis/ME0Truth`: an ntuple to measure the muon efficiency and fake rate
in the HGCAL / ME0 (GE0) region, with the truth-graph association of the muon inner tracks. It
is used to study the muon ID with the HGCAL Kalman Filter.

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

## Setup

The package needs the branch `me0id-kf-me0truth-master` of
[fnenna/cmssw](https://github.com/fnenna/cmssw) on top of `CMSSW_20_1_0_pre7`. That branch has
the HGCAL Kalman Filter and the KF muon ID in TICL, which sets `isPFMuon`.

```bash
cmsrel CMSSW_20_1_0_pre7
cd CMSSW_20_1_0_pre7/src
cmsenv
git cms-init
git cms-merge-topic fnenna:me0id-kf-me0truth-master
git clone https://github.com/fnenna/me0-truth-ntuplizer.git GenAnalysis/ME0Truth
scram b -j 8
```

## Test on a few events

The input is a step2 file (DIGI, L1, HLT) with the truth graph (`truthLogicalGraphProducer`).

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
particle.

**`trackerMuons`**: one entry per reco muon with an inner track (no selection on the muon
type: use the `isGlobal`, `isTracker`, `isPFMuon` flags in the analysis).

| Branch | Content |
|---|---|
| `pt`, `eta`, `phi` | kinematics |
| `isGlobal`, `isTracker`, `isPFMuon` | muon flags |
| `trkMuPurity` | purity of the track w.r.t. the best truth muon (0 if none) |

Fake rate at a threshold X: the fraction of muons with `trkMuPurity < X`.

**`genMuons`**: one entry per truth muon with `pt > muonMinPt` (no cut in eta: the
kinematic window is chosen in the analysis).

| Branch | Content |
|---|---|
| `graph_pt`, `graph_eta`, `graph_phi` | kinematics of the truth-graph particle: the GEN momentum for GEN+SIM particles, the SimTrack momentum for SIM-only ones |
| `isSignal` | the muon is not from pileup |
| `cand_*` | every reco muon whose track shares hits with the truth muon: `cand_pt`, `cand_eta`, `cand_isGlobal`, `cand_isTracker`, `cand_isPFMuon`, `cand_trkPurity` (purity of its track w.r.t. this truth muon) |

Efficiency at a threshold X: the fraction of truth muons with a candidate with
`cand_trkPurity >= X`. Add a flag, for example `cand_isPFMuon == 1`, for the efficiency of that
muon selection.
