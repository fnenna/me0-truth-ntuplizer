# ME0 truth ntuplizer

CMSSW package `GenAnalysis/ME0Truth`: an ntuple of the truth-graph association of the
muons reconstructed in the HGCAL / ME0 (GE0) region, to study the muon ID with the HGCAL
Kalman Filter.

For every muon it stores the association of its inner track and of its muon segments
(DT, CSC, GEM) to the truth particles. The quantities are continuous (purity, truth
fraction), so the matching criterion, for example purity >= 0.6, is chosen in the analysis.

## Content

| File | What it does |
|---|---|
| `plugins/ME0TruthNtuplizer.cc` | the ntuplizer (trees `me0truth/trackerMuons` and `me0truth/genMuons`) |
| `python/me0Truth_cff.py` | `addME0Truth(process, outputFile, ...)` adds the ntuplizer to a process |
| `test/setup_configs.sh` | makes `step3_RECO_cfg.py` with `cmsDriver.py` |
| `test/step3_me0truth_cfg.py` | step3 RECO + truth associators + ntuplizer |
| `test/run_test.sh` | runs `step3_me0truth_cfg.py` on a few events |

## Setup

The package needs two branches of [fnenna/cmssw](https://github.com/fnenna/cmssw) on top of
`CMSSW_20_1_0_pre7`:

- `me0id-kf-me0truth-master`: the HGCAL Kalman Filter and the KF muon ID in TICL;
- `muon-segment-truth-assoc`: the truth associators of the DT, CSC and GEM segments, and the
  Muon channel of the truth hit index keyed by cell (DT wire, CSC/GEM strip).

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

The input is a step2 file (DIGI, L1, HLT) with:
- the truth graph, i.e. `truthLogicalGraphProducer` and the raw graph of the mixing;
- the muon digi sim links (event content FEVTDEBUGHLT);
- made with `muon-segment-truth-assoc`, so that the Muon channel of its hit index is keyed by
  cell. An older step2 still works, but the segments are matched on the DetId alone.

```bash
cd $CMSSW_BASE/src/GenAnalysis/ME0Truth/test
./run_test.sh root://eosuser.cern.ch//eos/user/<path>/step2.root 2
```

`run_test.sh` makes `step3_RECO_cfg.py` the first time it runs (`setup_configs.sh me0id`). The
output goes to `test/run/`: `me0_truth.root` and `log.txt`.

`run_test.sh` passes any further option to `cmsRun`:

| Option | Default | Effect |
|---|---|---|
| `allMuons=1` | `0`: only tracker muons with ME0 chamber matches | ntuple every global or tracker muon |
| `recoContent=slim` | `none` | also write `step3.root` with the products needed to redo the analysis without the RECO (about 10 MB/event) |

## Ntuple

**`trackerMuons`**: one entry per reco muon.
- Kinematics and muon flags: `isGlobal`, `isTracker`, `isPFMuon`, `pfAlgoIsMuon`, and the KF valid hits `me0idKFNValidHits`.
- Track truth: the best particle, the best muon and its parent, and the adaptive matches (`trk*`).
- GE0 segments (`seg*`).
- Every DT, CSC and GEM segment matched to the muon (`mseg*`). `msegSubdet` gives the subdetector (1 DT, 2 CSC, 4 GEM), followed by its station, ring, region and chamber.

**`genMuons`**: one entry per truth muon in the eta window (`genMinAbsEta` to `genMaxAbsEta`), with every reco muon whose track or GE0 segment shares hits with it (`cand_*`).

The definitions are in the header comment of `plugins/ME0TruthNtuplizer.cc`:
- **purity**: shared rechits divided by the rechits of the reco object;
- **truthFrac**: covered cells divided by the cells of the truth branch.
