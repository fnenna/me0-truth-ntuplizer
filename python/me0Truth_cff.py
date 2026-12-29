"""ME0 truth: the ME0TruthNtuplizer.

    from GenAnalysis.ME0Truth.me0Truth_cff import addME0Truth
    addME0Truth(process, "me0_truth.root")

The job must already schedule the truth associators (customiseTruthGraphAssociators), which
include the muon-segment associators (allGEMSegment, allCSCSegment, allDTSegment
ToTruthBranchAssociators), on the cell-keyed Muon channel of the hit index (from the muon digi
sim links). The step2 must have the truth graph, the raw graph (TruthGraph_mix) and the muon
digi sim links (FEVTDEBUGHLT). seg* branches: GEM (ME0) segments; mseg* branches: every DT,
CSC and GEM segment of the muon.
"""

import FWCore.ParameterSet.Config as cms

_trk = "allTrackToTruthBranchAssociators"
_gem = "allGEMSegmentToTruthBranchAssociators"
_csc = "allCSCSegmentToTruthBranchAssociators"
_dt = "allDTSegmentToTruthBranchAssociators"

me0TruthNtuplizer = cms.EDAnalyzer(
    "ME0TruthNtuplizer",
    muonMinPt=cms.double(0.5),
    genMinAbsEta=cms.double(1.5),
    genMaxAbsEta=cms.double(3.2),
    src=cms.InputTag("truthLogicalGraphProducer"),
    muons=cms.InputTag("muons"),  # final muons: isPFMuon after PF-TICL
    tracks=cms.InputTag("generalTracks"),
    gemSegments=cms.InputTag("gemSegments"),
    trackRecoToTruthFixed=cms.InputTag(_trk, "generalTracksRecoToTruthFixed"),
    trackRecoToTruthAdaptiveNominal=cms.InputTag(_trk, "generalTracksRecoToTruthAdaptiveNominal"),
    trackRecoToTruthAdaptiveTight=cms.InputTag(_trk, "generalTracksRecoToTruthAdaptiveTight"),
    trackTruthToReco=cms.InputTag(_trk, "generalTracksTruthToReco"),
    segmentRecoToTruthFixed=cms.InputTag(_gem, "gemSegmentsRecoToTruthFixed"),
    segmentRecoToTruthAdaptiveNominal=cms.InputTag(_gem, "gemSegmentsRecoToTruthAdaptiveNominal"),
    segmentTruthToReco=cms.InputTag(_gem, "gemSegmentsTruthToReco"),
    # ME0 muon ID of the TICL muon pass (-2 if the ValueMaps are missing)
    me0idCategory=cms.InputTag("ticlCandidate", "muonIDCategory"),
    me0idAccepted=cms.InputTag("ticlCandidate", "muonIDAccepted"),
    me0idScore=cms.InputTag("ticlCandidate", "muonIDScore"),
    me0idWP=cms.InputTag("ticlCandidate", "muonIDWP"),
    me0idKFNValidHits=cms.InputTag("ticlCandidate", "muonIDKFNValidHits"),
    # KF valid hits computed from the KF collections (overrides me0idKFNValidHits)
    kfTracks=cms.InputTag("ticlTrackstersKalmanFilter", "HGCALTracks"),
    kfSeedingTrackIds=cms.InputTag("ticlTrackstersKalmanFilter", "HGCSeedingTrackIds"),
    # True: only tracker muons with ME0 chamber matches; False: every global or tracker muon
    requireME0Match=cms.bool(True),
    # all muon segments (mseg* branches)
    dtSegments=cms.InputTag("dt4DSegments"),
    cscSegments=cms.InputTag("cscSegments"),
    dtSegmentRecoToTruthFixed=cms.InputTag(_dt, "dt4DSegmentsRecoToTruthFixed"),
    dtSegmentTruthToReco=cms.InputTag(_dt, "dt4DSegmentsTruthToReco"),
    cscSegmentRecoToTruthFixed=cms.InputTag(_csc, "cscSegmentsRecoToTruthFixed"),
    cscSegmentTruthToReco=cms.InputTag(_csc, "cscSegmentsTruthToReco"),
)


def addME0Truth(process, outputFile=None, label="me0truth", **overrides):
    """Add the ntuplizer in its own Path."""
    for name in (_gem, _csc, _dt):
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
