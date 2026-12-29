"""Step3 RECO + truth associators (tracks, muon segments on the cell-keyed Muon hit index) + ME0TruthNtuplizer.

step3_RECO_cfg.py is made once by setup_configs.sh (me0id or plain).

Options:
  inputFiles=...  maxEvents=...
  allMuons=1|0        1: every global or tracker muon; 0 (default): tracker muons with ME0 matches
  recoContent=none|slim  none (default): only the ntuple; slim: also step3.root with the products
                      needed to redo the muon / PF / truth analysis without the RECO (~10 MB/event)
Output: me0_truth.root (me0truth/trackerMuons, me0truth/genMuons)

Local test (or run_test.sh):
  cmsRun step3_me0truth_cfg.py inputFiles=root://.../step2.root maxEvents=2
"""

import importlib.util
import os

import FWCore.ParameterSet.Config as cms
from FWCore.ParameterSet.VarParsing import VarParsing

_here = os.path.dirname(os.path.abspath(__file__)) if "__file__" in globals() else os.getcwd()

options = VarParsing("analysis")
options.register("allMuons", 0, VarParsing.multiplicity.singleton, VarParsing.varType.int,
                 "ntuple every global or tracker muon (1), not only tracker muons with ME0 matches (0)")
options.register("recoContent", "none", VarParsing.multiplicity.singleton, VarParsing.varType.string,
                 "content of step3.root: none or slim")
options.parseArguments()

_spec = importlib.util.spec_from_file_location("step3_RECO_cfg", os.path.join(_here, "step3_RECO_cfg.py"))
_step3 = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(_step3)
process = _step3.process

if options.inputFiles:
    process.source.fileNames = cms.untracked.vstring(options.inputFiles)
process.maxEvents.input = options.maxEvents
process.MessageLogger.cerr.FwkReport.reportEvery = 10

# Local only: the muon segments are matched on a Muon channel keyed by cell (DT wire, CSC and
# GEM strip), made from the muon digi sim links of the step2 (GenAnalysis/ME0Truth
# MuonCellTruthHitIndexProducer). The standard hit index keys it by DetId only. The tracks keep
# the stored hit index.
process.muonTruthHitIndex = cms.EDProducer("MuonCellTruthHitIndexProducer")
for _name in ("allGEMSegmentToTruthBranchAssociators", "allCSCSegmentToTruthBranchAssociators",
              "allDTSegmentToTruthBranchAssociators"):
    getattr(process, _name).hitIndex = cms.InputTag("muonTruthHitIndex")

# Truth associators: only the offline track and muon-segment ones
process.schedule.remove(process.truthGraphAssociatorsPath)
process.truthGraphAssociatorsPath = cms.Path(
    process.truthBranchTargets
    + process.allTrackToTruthBranchAssociators
    + process.muonTruthHitIndex
    + process.allGEMSegmentToTruthBranchAssociators
    + process.allCSCSegmentToTruthBranchAssociators
    + process.allDTSegmentToTruthBranchAssociators
)
process.schedule.append(process.truthGraphAssociatorsPath)

# Output: only the ntuple, or a slim RECO to redo the analysis without the RECO
SLIM_CONTENT = [
    "drop *",
    "keep recoTracks_generalTracks_*_*",
    "keep recoTrackExtras_generalTracks_*_*",
    "keep recoMuons_muons_*_*",
    "keep recoMuons_muons1stStep_*_*",
    "keep *_gemSegments_*_*",
    "keep *_ticlCandidate_*_*",
    "keep *_pfTICL_*_*",
    "keep recoPFCandidates_particleFlow__*",
    "keep *_genParticles_*_*",
    "keep *_ticlTrackstersKalmanFilter_*_*",
    "drop *_ticlTrackstersKalmanFilter_KFHits_*",
    "keep *_truthLogicalGraphProducer_*_*",
    "keep *_allTrackToTruthBranchAssociators_*_*",
    "keep *_dt4DSegments_*_*",
    "keep *_cscSegments_*_*",
    "keep *_allGEMSegmentToTruthBranchAssociators_*_*",
    "keep *_allCSCSegmentToTruthBranchAssociators_*_*",
    "keep *_allDTSegmentToTruthBranchAssociators_*_*",
]
if options.recoContent == "none":
    process.schedule.remove(process.FEVTDEBUGHLToutput_step)
elif options.recoContent == "slim":
    process.FEVTDEBUGHLToutput.outputCommands = cms.untracked.vstring(*SLIM_CONTENT)
else:
    raise ValueError("recoContent must be none or slim, not %r" % options.recoContent)

from GenAnalysis.ME0Truth.me0Truth_cff import addME0Truth
addME0Truth(process, "me0_truth.root", requireME0Match=cms.bool(not options.allMuons))

