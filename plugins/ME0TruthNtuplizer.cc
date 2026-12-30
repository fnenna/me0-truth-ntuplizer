// ME0TruthNtuplizer: the muon efficiency and fake rate from the truth-graph association of the
// inner track and of the arbitrated segments (DT, CSC, GEM) of each reco muon.
//
// purity of a track or segment w.r.t. a truth particle = shared rechits / rechits
//                                                      = 1 - score of its RecoToTruthFixed row
//
// TTree trackerMuons: one entry per reco muon with an inner track.
// TTree genMuons: one entry per truth muon with pt > muonMinPt, with the reco muons whose track
//   shares hits with it (cand_*). graph_* is the momentum of the truth-graph particle.
//
// Match category of a reco muon: the best truth muon of the track (highest purity) vs the best
// truth muon of the segments (highest purity summed over the segments). No purity threshold.
//   0 matched           the same truth muon
//   1 differentMuons    two different truth muons
//   2 trackOnly         only the track has hits of a truth muon
//   3 segmentsOnly      only the segments have hits of a truth muon
//   4 noMuon            neither the track nor the segments have hits of a truth muon
//   5 noSegments        no arbitrated segment, the track has hits of a truth muon
//   6 noSegmentsNoMuon  no arbitrated segment, the track has no hit of a truth muon

#include <cmath>
#include <map>
#include <tuple>
#include <type_traits>
#include <utility>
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
  using Row = std::remove_cvref_t<decltype(std::declval<MapType const&>()[0])>;

  enum MatchCategory { kMatched, kDifferentMuons, kTrackOnly, kSegmentsOnly, kNoMuon, kNoSegments, kNoSegmentsNoMuon };

  struct Maps {
    edm::Handle<MapType> track, dt, csc, gem;
  };

  struct RecoMuon {
    reco::Muon const* mu;
    Row const* trackRow;
    std::vector<int> segSubdets;  // 1 DT, 2 CSC, 4 GEM
    std::vector<Row const*> segRows;
    int trkMuId = -1;  // best truth muon of the track (-1 if none)
    float trkMuPurity = 0.f;
    int segMuId = -1;  // best truth muon of the segments (-1 if none)
    int category = kNoSegmentsNoMuon;
  };

  // row i of a map, or an empty row if the map is missing / too short
  Row const* rowOf(edm::Handle<MapType> const& map, unsigned int i) {
    static const Row empty;
    return (map.isValid() && i < map->size()) ? &(*map)[i] : &empty;
  }

  // purity of a row w.r.t. the truth particle id (0 if the row does not contain it)
  float purityOf(Row const* row, int id) {
    for (auto const& e : *row)
      if (static_cast<int>(e.index()) == id)
        return 1.f - e.score();
    return 0.f;
  }

  bool isMuon(truth::Graph const& graph, unsigned int id) { return std::abs(graph.particle(id).pdgId()) == 13; }

  // the truth muon with the highest purity summed over the rows, and that purity ({-1, 0} if none)
  std::pair<int, float> bestMuon(std::vector<Row const*> const& rows, truth::Graph const& graph) {
    std::map<int, float> purities;
    for (auto const* row : rows)
      for (auto const& e : *row)
        if (isMuon(graph, e.index()))
          purities[e.index()] += 1.f - e.score();
    std::pair<int, float> best{-1, 0.f};
    for (auto const& [id, purity] : purities)
      if (purity > best.second)
        best = {id, purity};
    return best;
  }

  int matchCategory(RecoMuon const& m) {
    const bool trkMu = m.trkMuId >= 0, segMu = m.segMuId >= 0;
    if (m.segRows.empty())
      return trkMu ? kNoSegments : kNoSegmentsNoMuon;
    if (trkMu && segMu)
      return m.trkMuId == m.segMuId ? kMatched : kDifferentMuons;
    if (trkMu)
      return kTrackOnly;
    return segMu ? kSegmentsOnly : kNoMuon;
  }

  // the segments arbitrated to the muon (best in the chamber and belonging to the track, as in
  // reco::Muon::numberOfMatches), with their truth map rows
  void addSegments(RecoMuon& m, Maps const& maps) {
    using SM = reco::MuonSegmentMatch;
    for (auto const& chamber : m.mu->matches()) {
      for (auto const& s : chamber.segmentMatches) {
        if (!s.isMask(SM::BestInChamberByDR) || !s.isMask(SM::BelongsToTrackByDR))
          continue;
        if (s.dtSegmentRef.isNonnull()) {
          m.segSubdets.push_back(MuonSubdetId::DT);
          m.segRows.push_back(rowOf(maps.dt, s.dtSegmentRef.key()));
        } else if (s.cscSegmentRef.isNonnull()) {
          m.segSubdets.push_back(MuonSubdetId::CSC);
          m.segRows.push_back(rowOf(maps.csc, s.cscSegmentRef.key()));
        }
      }
      for (auto const& s : chamber.gemMatches) {
        if (s.gemSegmentRef.isNull() || !s.isMask(SM::BestInChamberByDX_DPhiDZ) ||
            !s.isMask(SM::BelongsToTrackByDX_DPhiDZ))
          continue;
        m.segSubdets.push_back(MuonSubdetId::GEM);
        m.segRows.push_back(rowOf(maps.gem, s.gemSegmentRef.key()));
      }
    }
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
  const edm::EDGetTokenT<MapType> trkFixedToken_, dtFixedToken_, cscFixedToken_, gemFixedToken_;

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
  recoTree_ = fs->make<TTree>("trackerMuons", "Reco muons with an inner track: truth of the track and segments");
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
  auto const muons = event.getHandle(muonsToken_);
  auto const tracks = event.getHandle(tracksToken_);
  const Maps maps{event.getHandle(trkFixedToken_),
                  event.getHandle(dtFixedToken_),
                  event.getHandle(cscFixedToken_),
                  event.getHandle(gemFixedToken_)};

  // ── reco muons with an inner track in the associated track collection, with their truth ──
  std::vector<RecoMuon> recoMuons;
  if (muons.isValid() && tracks.isValid())
    for (auto const& mu : *muons) {
      if (mu.innerTrack().isNull() || mu.innerTrack().id() != tracks.id())
        continue;
      RecoMuon m{&mu, rowOf(maps.track, mu.innerTrack().key())};
      addSegments(m, maps);
      std::tie(m.trkMuId, m.trkMuPurity) = bestMuon({m.trackRow}, graph);
      m.segMuId = bestMuon(m.segRows, graph).first;
      m.category = matchCategory(m);
      recoMuons.push_back(std::move(m));
    }

  // ── trackerMuons ──
  for (auto const& m : recoMuons) {
    r_pt = m.mu->pt();
    r_eta = m.mu->eta();
    r_phi = m.mu->phi();
    r_isGlobal = m.mu->isGlobalMuon();
    r_isTracker = m.mu->isTrackerMuon();
    r_isPFMuon = m.mu->isPFMuon();
    r_trkMuPurity = m.trkMuPurity;
    r_segSubdet = m.segSubdets;
    r_segMuPurity.clear();
    for (auto const* row : m.segRows)
      r_segMuPurity.push_back(purityOf(row, m.trkMuId));
    r_matchCategory = m.category;
    r_isMatched = m.category == kMatched;
    recoTree_->Fill();
  }

  // ── genMuons ──
  for (unsigned int id = 0; id < graph.nParticles(); ++id) {
    auto const& p4 = graph.particles()[id].momentum;
    if (!isMuon(graph, id) || p4.pt() < muonMinPt_)
      continue;
    g_pt = p4.pt();
    g_eta = p4.eta();
    g_phi = p4.phi();
    g_isSignal = graph.particle(id).isSignal();
    for (auto* v : {&c_pt, &c_eta, &c_trkPurity})
      v->clear();
    for (auto* v : {&c_isGlobal, &c_isTracker, &c_isPFMuon, &c_matchCategory, &c_isMatched})
      v->clear();
    c_segSubdet.clear();
    c_segPurity.clear();
    for (auto const& m : recoMuons) {
      const float trkPurity = purityOf(m.trackRow, id);
      if (trkPurity == 0.f)  // the track has no hit of this truth muon
        continue;
      c_pt.push_back(m.mu->pt());
      c_eta.push_back(m.mu->eta());
      c_isGlobal.push_back(m.mu->isGlobalMuon());
      c_isTracker.push_back(m.mu->isTrackerMuon());
      c_isPFMuon.push_back(m.mu->isPFMuon());
      c_trkPurity.push_back(trkPurity);
      c_segSubdet.push_back(m.segSubdets);
      auto& segPurity = c_segPurity.emplace_back();
      for (auto const* row : m.segRows)
        segPurity.push_back(purityOf(row, id));
      c_matchCategory.push_back(m.category);
      c_isMatched.push_back(m.category == kMatched && m.trkMuId == static_cast<int>(id));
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
