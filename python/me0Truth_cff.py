"""ME0 truth: the ME0TruthNtuplizer, for the muon efficiency and fake rate.

    from GenAnalysis.ME0Truth.me0Truth_cff import addME0Truth
    addME0Truth(process, "me0_truth.root")

The job must already schedule the track and muon-segment truth associators
(allTrackToTruthBranchAssociators, allDT/CSC/GEMSegmentToTruthBranchAssociators, from
customiseTruthGraphAssociators). The step2 must have the truth graph; the segment truth at the
strip / wire level also needs the muon digi sim links (FEVTDEBUGHLT).
"""

import FWCore.ParameterSet.Config as cms

_trk = "allTrackToTruthBranchAssociators"
_dt = "allDTSegmentToTruthBranchAssociators"
_csc = "allCSCSegmentToTruthBranchAssociators"
_gem = "allGEMSegmentToTruthBranchAssociators"

me0TruthNtuplizer = cms.EDAnalyzer(
    "ME0TruthNtuplizer",
    muonMinPt=cms.double(0.5),
    src=cms.InputTag("truthLogicalGraphProducer"),
    muons=cms.InputTag("muons"),  # final muons: isPFMuon after PF-TICL
    tracks=cms.InputTag("generalTracks"),
    trackRecoToTruthFixed=cms.InputTag(_trk, "generalTracksRecoToTruthFixed"),
    dtSegmentRecoToTruthFixed=cms.InputTag(_dt, "dt4DSegmentsRecoToTruthFixed"),
    cscSegmentRecoToTruthFixed=cms.InputTag(_csc, "cscSegmentsRecoToTruthFixed"),
    gemSegmentRecoToTruthFixed=cms.InputTag(_gem, "gemSegmentsRecoToTruthFixed"),
)


def addME0Truth(process, outputFile=None, label="me0truth", **overrides):
    """Add the ntuplizer in its own Path."""
    for name in (_trk, _dt, _csc, _gem):
        if not hasattr(process, name):
            raise RuntimeError("addME0Truth: %s is not in the process: load the truth associators first" % name)
    if outputFile is not None or not hasattr(process, "TFileService"):
        process.TFileService = cms.Service("TFileService", fileName=cms.string(outputFile or "me0_truth.root"))
    setattr(process, label, me0TruthNtuplizer.clone(**overrides))
    path = cms.Path(getattr(process, label))
    setattr(process, label + "Path", path)
    if process.schedule is not None:
        process.schedule.append(path)
    return getattr(process, label)
