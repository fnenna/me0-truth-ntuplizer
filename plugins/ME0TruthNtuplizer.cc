// ME0TruthNtuplizer: the muon efficiency and fake rate from the truth-graph association of the
// muon inner tracks (allTrackToTruthBranchAssociators, metric SharedHits).
//
//   purity  shared rechits / rechits of the track = 1 - score of the RecoToTruthFixed row
//
// TTree trackerMuons: one entry per reco muon with an inner track, with its flags and the purity of
//   its track w.r.t. the best truth muon (trkMuPurity, 0 if none). Fake rate at a threshold X:
//   fraction of the muons with trkMuPurity < X.
// TTree genMuons: one entry per truth muon with pt > muonMinPt (graph_* = momentum of the truth-graph
//   particle: GEN for GEN+SIM particles, SimTrack for SIM-only ones), with every reco muon whose track
//   shares hits with it (cand_*). Efficiency at a threshold X: fraction of the truth muons with a
//   candidate with cand_trkPurity >= X.
//
// Segments: the DT, CSC and GEM (GE0) segments arbitrated to the muon (best in the chamber and
// belonging to the track, as in reco::Muon::numberOfMatches), with the purity of each segment
// w.r.t. the truth muon (allDT/CSC/GEMSegmentToTruthBranchAssociators): trackerMuons seg_* w.r.t.
// the best truth muon of the track, genMuons cand_seg* w.r.t. the truth muon of the entry. A
// purity of 0: the segment has no hit of that truth muon. subdet: 1 DT, 2 CSC, 4 GEM.
//
// Match category of a reco muon: the best truth muon of the track (highest purity) vs the best
// truth muon of the segments (highest purity summed over the segments). The purity thresholds
// are left to the analysis.
//   0 matched          track and segments: the same truth muon (isMatched = 1)
//   1 differentMuons   track and segments: two different truth muons
//   2 trackOnly        track: a truth muon; segments: no hit of a truth muon
//   3 segmentsOnly     segments: a truth muon; track: no hit of a truth muon
//   4 noMuon           segments, but neither they nor the track have hits of a truth muon
//   5 noSegments       no arbitrated segment; track: a truth muon
//   6 noSegmentsNoMuon no arbitrated segment; track: no hit of a truth muon
// genMuons: cand_matchCategory is the category of the reco muon; cand_isMatched = 1 if it is
// matched and its truth muon is the one of the entry.

#include <algorithm>
#include <cmath>
#include <map>
#include <type_traits>
#include <vector>

#include "CommonTools/UtilAlgos/interface/TFileService.h"
#include "DataFormats/MuonDetId/interface/MuonSubdetId.h"
#include "DataFormats/MuonReco/interface/Muon.h"
#include "DataFormats/MuonReco/interface/MuonFwd.h"
#include "DataFormats/TrackReco/interface/Track.h"
#include "DataFormats/TrackReco/interface/TrackFwd.h"
#include "FWCore/Framework/interface/Event.h"
#include "FWCore/Framework/interface/MakerMacros.h"
#include "FWCore/Framework/interface/one/EDAnalyzer.h"
#include "FWCore/ParameterSet/interface/ConfigurationDescriptions.h"
#include "FWCore/ParameterSet/interface/ParameterSet.h"
#include "FWCore/ParameterSet/interface/ParameterSetDescription.h"
#include "FWCore/ServiceRegistry/interface/Service.h"
#include "FWCore/Utilities/interface/InputTag.h"
#include "SimDataFormats/Associations/interface/TICLAssociationMap.h"
#include "SimDataFormats/TruthInfo/interface/Graph.h"

#include "TTree.h"

namespace {
  using MapType = ticl::TICLAssociationMap<ticl::mapWithSharedEnergyAndScore>;

  // the entries of one row of a map, or an empty row if the map is missing / too short
  template <typename H>
  auto const* rowOf(H const& h, unsigned int i) {
    using Row = std::remove_cvref_t<decltype((*h)[0])>;
    static const Row empty;
    return (h.isValid() && i < h->size()) ? &(*h)[i] : &empty;
  }

  enum MatchCategory {
    kMatched = 0,
    kDifferentMuons,
    kTrackOnly,
    kSegmentsOnly,
    kNoMuon,
    kNoSegments,
    kNoSegmentsNoMuon
  };

  int matchCategory(int trkMuId, int segMuId, bool hasSegments) {
    if (!hasSegments)
      return trkMuId >= 0 ? kNoSegments : kNoSegmentsNoMuon;
    if (trkMuId >= 0 && segMuId >= 0)
      return trkMuId == segMuId ? kMatched : kDifferentMuons;
    if (trkMuId >= 0)
      return kTrackOnly;
    return segMuId >= 0 ? kSegmentsOnly : kNoMuon;
  }
}  // namespace

class ME0TruthNtuplizer : public edm::one::EDAnalyzer<edm::one::SharedResources> {
public:
  explicit ME0TruthNtuplizer(edm::ParameterSet const&);
  static void fillDescriptions(edm::ConfigurationDescriptions&);

private:
  void beginJob() override;
  void analyze(edm::Event const&, edm::EventSetup const&) override;

  const double muonMinPt_;
  const edm::EDGetTokenT<truth::Graph> graphToken_;
  const edm::EDGetTokenT<reco::MuonCollection> muonsToken_;
  const edm::EDGetTokenT<reco::TrackCollection> tracksToken_;
  const edm::EDGetTokenT<MapType> trkFixedToken_;
  const edm::EDGetTokenT<MapType> dtFixedToken_, cscFixedToken_, gemFixedToken_;

  TTree* recoTree_ = nullptr;
  TTree* genTree_ = nullptr;
  unsigned int b_run = 0, b_lumi = 0;
  unsigned long long b_event = 0;
  // trackerMuons
  float r_pt, r_eta, r_phi, r_trkMuPurity;
  int r_isGlobal, r_isTracker, r_isPFMuon, r_matchCategory, r_isMatched;
  std::vector<int> r_segSubdet;
  std::vector<float> r_segMuPurity;
  // genMuons
  float g_pt, g_eta, g_phi;
  int g_isSignal;
  std::vector<float> c_pt, c_eta, c_trkPurity;
  std::vector<int> c_isGlobal, c_isTracker, c_isPFMuon, c_matchCategory, c_isMatched;
  std::vector<std::vector<int>> c_segSubdet;
  std::vector<std::vector<float>> c_segPurity;
};

ME0TruthNtuplizer::ME0TruthNtuplizer(edm::ParameterSet const& cfg)
    : muonMinPt_(cfg.getParameter<double>("muonMinPt")),
      graphToken_(consumes(cfg.getParameter<edm::InputTag>("src"))),
      muonsToken_(consumes(cfg.getParameter<edm::InputTag>("muons"))),
      tracksToken_(consumes(cfg.getParameter<edm::InputTag>("tracks"))),
      trkFixedToken_(consumes(cfg.getParameter<edm::InputTag>("trackRecoToTruthFixed"))),
      dtFixedToken_(consumes(cfg.getParameter<edm::InputTag>("dtSegmentRecoToTruthFixed"))),
      cscFixedToken_(consumes(cfg.getParameter<edm::InputTag>("cscSegmentRecoToTruthFixed"))),
      gemFixedToken_(consumes(cfg.getParameter<edm::InputTag>("gemSegmentRecoToTruthFixed"))) {
  usesResource("TFileService");
}

void ME0TruthNtuplizer::beginJob() {
  edm::Service<TFileService> fs;
  recoTree_ = fs->make<TTree>("trackerMuons", "Reco muons with an inner track: purity of the track and segments");
  genTree_ = fs->make<TTree>("genMuons", "Truth muons: the reco muons whose track shares hits with them");
  for (TTree* t : {recoTree_, genTree_}) {
    t->Branch("run", &b_run, "run/i");
    t->Branch("lumi", &b_lumi, "lumi/i");
    t->Branch("event", &b_event, "event/l");
  }
  auto* r = recoTree_;
  r->Branch("pt", &r_pt, "pt/F");
  r->Branch("eta", &r_eta, "eta/F");
  r->Branch("phi", &r_phi, "phi/F");
  r->Branch("isGlobal", &r_isGlobal, "isGlobal/I");
  r->Branch("isTracker", &r_isTracker, "isTracker/I");
  r->Branch("isPFMuon", &r_isPFMuon, "isPFMuon/I");
  r->Branch("trkMuPurity", &r_trkMuPurity, "trkMuPurity/F");
  r->Branch("seg_subdet", &r_segSubdet);
  r->Branch("seg_muPurity", &r_segMuPurity);
  r->Branch("matchCategory", &r_matchCategory, "matchCategory/I");
  r->Branch("isMatched", &r_isMatched, "isMatched/I");
  auto* g = genTree_;
  g->Branch("graph_pt", &g_pt, "graph_pt/F");
  g->Branch("graph_eta", &g_eta, "graph_eta/F");
  g->Branch("graph_phi", &g_phi, "graph_phi/F");
  g->Branch("isSignal", &g_isSignal, "isSignal/I");
  g->Branch("cand_pt", &c_pt);
  g->Branch("cand_eta", &c_eta);
  g->Branch("cand_isGlobal", &c_isGlobal);
  g->Branch("cand_isTracker", &c_isTracker);
  g->Branch("cand_isPFMuon", &c_isPFMuon);
  g->Branch("cand_trkPurity", &c_trkPurity);
  g->Branch("cand_segSubdet", &c_segSubdet);
  g->Branch("cand_segPurity", &c_segPurity);
  g->Branch("cand_matchCategory", &c_matchCategory);
  g->Branch("cand_isMatched", &c_isMatched);
}

void ME0TruthNtuplizer::analyze(edm::Event const& event, edm::EventSetup const&) {
  b_run = event.id().run();
  b_lumi = event.luminosityBlock();
  b_event = event.id().event();

  auto const& graph = event.get(graphToken_);
  const unsigned int nParticles = graph.nParticles();
  auto const muons = event.getHandle(muonsToken_);
  auto const tracks = event.getHandle(tracksToken_);
  auto const trkFixed = event.getHandle(trkFixedToken_);
  auto const dtFixed = event.getHandle(dtFixedToken_);
  auto const cscFixed = event.getHandle(cscFixedToken_);
  auto const gemFixed = event.getHandle(gemFixedToken_);
  const edm::ProductID trackPid = tracks.isValid() ? tracks.id() : edm::ProductID{};

  auto isMuon = [&](unsigned int id) { return std::abs(graph.particle(id).pdgId()) == 13; };

  // purity of a map row w.r.t. the truth particle id (0 if the row does not contain it)
  using Row = std::remove_cvref_t<decltype(*rowOf(trkFixed, 0))>;
  auto purityOf = [](Row const* row, int id) {
    for (auto const& e : *row)
      if (static_cast<int>(e.index()) == id)
        return 1.f - e.score();
    return 0.f;
  };

  // muons whose inner track is in the associated track collection, with the truth map rows of
  // their arbitrated segments (subdet, row), the best truth muon of the track and of the segments
  // (-1 if none) and the match category
  struct RecoMuon {
    reco::Muon const* mu;
    std::vector<std::pair<int, Row const*>> segments;
    float trkMuPurity = 0.f;
    int trkMuId = -1, segMuId = -1, category = kNoSegmentsNoMuon;
  };
  std::vector<RecoMuon> recoMuons;
  if (muons.isValid())
    for (auto const& mu : *muons) {
      if (mu.innerTrack().isNull() || mu.innerTrack().id() != trackPid)
        continue;
      RecoMuon& m = recoMuons.emplace_back(RecoMuon{&mu, {}});
      for (auto const& ch : mu.matches()) {
        for (auto const& s : ch.segmentMatches) {
          if (!s.isMask(reco::MuonSegmentMatch::BestInChamberByDR) ||
              !s.isMask(reco::MuonSegmentMatch::BelongsToTrackByDR))
            continue;
          if (s.dtSegmentRef.isNonnull())
            m.segments.emplace_back(MuonSubdetId::DT, rowOf(dtFixed, s.dtSegmentRef.key()));
          else if (s.cscSegmentRef.isNonnull())
            m.segments.emplace_back(MuonSubdetId::CSC, rowOf(cscFixed, s.cscSegmentRef.key()));
        }
        for (auto const& s : ch.gemMatches)
          if (s.gemSegmentRef.isNonnull() && s.isMask(reco::MuonSegmentMatch::BestInChamberByDX_DPhiDZ) &&
              s.isMask(reco::MuonSegmentMatch::BelongsToTrackByDX_DPhiDZ))
            m.segments.emplace_back(MuonSubdetId::GEM, rowOf(gemFixed, s.gemSegmentRef.key()));
      }
      for (auto const& e : *rowOf(trkFixed, mu.innerTrack().key()))
        if (isMuon(e.index()) && 1.f - e.score() > m.trkMuPurity) {
          m.trkMuPurity = 1.f - e.score();
          m.trkMuId = e.index();
        }
      std::map<int, float> segMuPurities;
      for (auto const& [subdet, row] : m.segments)
        for (auto const& e : *row)
          if (isMuon(e.index()))
            segMuPurities[e.index()] += 1.f - e.score();
      float best = 0.f;
      for (auto const& [id, purity] : segMuPurities)
        if (purity > best) {
          best = purity;
          m.segMuId = id;
        }
      m.category = matchCategory(m.trkMuId, m.segMuId, !m.segments.empty());
    }

  // ── reco muons: purity of the track and of the segments w.r.t. the best truth muon of the track ──
  for (auto const& [mu, segments, trkMuPurity, trkMuId, segMuId, category] : recoMuons) {
    r_pt = mu->pt();
    r_eta = mu->eta();
    r_phi = mu->phi();
    r_isGlobal = mu->isGlobalMuon();
    r_isTracker = mu->isTrackerMuon();
    r_isPFMuon = mu->isPFMuon();
    r_trkMuPurity = trkMuPurity;
    r_matchCategory = category;
    r_isMatched = category == kMatched;
    r_segSubdet.clear();
    r_segMuPurity.clear();
    for (auto const& [subdet, row] : segments) {
      r_segSubdet.push_back(subdet);
      r_segMuPurity.push_back(purityOf(row, trkMuId));
    }
    recoTree_->Fill();
  }

  // ── truth muons: the reco muons whose track shares hits with them ──
  for (unsigned int id = 0; id < nParticles; ++id) {
    if (!isMuon(id))
      continue;
    auto const& p4 = graph.particles()[id].momentum;
    if (p4.pt() < muonMinPt_)
      continue;
    g_pt = p4.pt();
    g_eta = p4.eta();
    g_phi = p4.phi();
    g_isSignal = graph.particle(id).isSignal();
    c_pt.clear();
    c_eta.clear();
    c_trkPurity.clear();
    c_isGlobal.clear();
    c_isTracker.clear();
    c_isPFMuon.clear();
    c_segSubdet.clear();
    c_segPurity.clear();
    c_matchCategory.clear();
    c_isMatched.clear();
    for (auto const& [mu, segments, trkMuPurity, trkMuId, segMuId, category] : recoMuons) {
      for (auto const& e : *rowOf(trkFixed, mu->innerTrack().key())) {
        if (e.index() != id)
          continue;
        c_pt.push_back(mu->pt());
        c_eta.push_back(mu->eta());
        c_trkPurity.push_back(1.f - e.score());
        c_isGlobal.push_back(mu->isGlobalMuon());
        c_isTracker.push_back(mu->isTrackerMuon());
        c_isPFMuon.push_back(mu->isPFMuon());
        c_matchCategory.push_back(category);
        c_isMatched.push_back(category == kMatched && trkMuId == static_cast<int>(id));
        auto& subdets = c_segSubdet.emplace_back();
        auto& purities = c_segPurity.emplace_back();
        for (auto const& [subdet, row] : segments) {
          subdets.push_back(subdet);
          purities.push_back(purityOf(row, id));
        }
        break;
      }
    }
    genTree_->Fill();
  }
}

void ME0TruthNtuplizer::fillDescriptions(edm::ConfigurationDescriptions& descriptions) {
  edm::ParameterSetDescription desc;
  desc.add<double>("muonMinPt", 0.5);
  desc.add<edm::InputTag>("src", edm::InputTag("truthLogicalGraphProducer"));
  desc.add<edm::InputTag>("muons", edm::InputTag("muons"));
  desc.add<edm::InputTag>("tracks", edm::InputTag("generalTracks"));
  desc.add<edm::InputTag>("trackRecoToTruthFixed",
                          edm::InputTag("allTrackToTruthBranchAssociators", "generalTracksRecoToTruthFixed"));
  desc.add<edm::InputTag>("dtSegmentRecoToTruthFixed",
                          edm::InputTag("allDTSegmentToTruthBranchAssociators", "dt4DSegmentsRecoToTruthFixed"));
  desc.add<edm::InputTag>("cscSegmentRecoToTruthFixed",
                          edm::InputTag("allCSCSegmentToTruthBranchAssociators", "cscSegmentsRecoToTruthFixed"));
  desc.add<edm::InputTag>("gemSegmentRecoToTruthFixed",
                          edm::InputTag("allGEMSegmentToTruthBranchAssociators", "gemSegmentsRecoToTruthFixed"));
  descriptions.add("me0TruthNtuplizer", desc);
}

DEFINE_FWK_MODULE(ME0TruthNtuplizer);
