"""ME0 truth: the ME0TruthNtuplizer, for the muon efficiency and fake rate.

    from GenAnalysis.ME0Truth.me0Truth_cff import addME0Truth
    addME0Truth(process, "me0_truth.root")

The job must already schedule the track truth associator (allTrackToTruthBranchAssociators,
customiseTruthGraphAssociators). The step2 must have the truth graph.
"""

import FWCore.ParameterSet.Config as cms

_trk = "allTrackToTruthBranchAssociators"

me0TruthNtuplizer = cms.EDAnalyzer(
    "ME0TruthNtuplizer",
    muonMinPt=cms.double(0.5),
    genMinAbsEta=cms.double(1.5),
    genMaxAbsEta=cms.double(3.2),
    src=cms.InputTag("truthLogicalGraphProducer"),
    muons=cms.InputTag("muons"),  # final muons: isPFMuon after PF-TICL
    tracks=cms.InputTag("generalTracks"),
    trackRecoToTruthFixed=cms.InputTag(_trk, "generalTracksRecoToTruthFixed"),
)


def addME0Truth(process, outputFile=None, label="me0truth", **overrides):
    """Add the ntuplizer in its own Path."""
    if not hasattr(process, _trk):
        raise RuntimeError("addME0Truth: %s is not in the process: load the truth associators first" % _trk)
    if outputFile is not None or not hasattr(process, "TFileService"):
        process.TFileService = cms.Service("TFileService", fileName=cms.string(outputFile or "me0_truth.root"))
    setattr(process, label, me0TruthNtuplizer.clone(**overrides))
    path = cms.Path(getattr(process, label))
    setattr(process, label + "Path", path)
    if process.schedule is not None:
        process.schedule.append(path)
    return getattr(process, label)
