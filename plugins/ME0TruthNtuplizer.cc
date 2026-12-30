// ME0TruthNtuplizer: the muon efficiency and fake rate from the truth-graph association of the
// muon inner tracks (allTrackToTruthBranchAssociators, metric SharedHits).
//
//   purity  shared rechits / rechits of the track = 1 - score of the RecoToTruthFixed row
//
// TTree trackerMuons: one entry per reco global or tracker muon, with its flags and the purity of
//   its track w.r.t. the best truth muon (trkMuPurity, 0 if none). Fake rate at a threshold X:
//   fraction of the muons with trkMuPurity < X.
// TTree genMuons: one entry per truth muon (pt > muonMinPt, genMinAbsEta < |eta| < genMaxAbsEta),
//   with every reco muon whose track shares hits with it (cand_*). Efficiency at a threshold X:
//   fraction of the truth muons with a candidate with cand_trkPurity >= X.

#include <algorithm>
#include <cmath>
#include <type_traits>
#include <vector>

#include "CommonTools/UtilAlgos/interface/TFileService.h"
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
}  // namespace

class ME0TruthNtuplizer : public edm::one::EDAnalyzer<edm::one::SharedResources> {
public:
  explicit ME0TruthNtuplizer(edm::ParameterSet const&);
  static void fillDescriptions(edm::ConfigurationDescriptions&);

private:
  void beginJob() override;
  void analyze(edm::Event const&, edm::EventSetup const&) override;

  const double muonMinPt_, genMinAbsEta_, genMaxAbsEta_;
  const edm::EDGetTokenT<truth::Graph> graphToken_;
  const edm::EDGetTokenT<reco::MuonCollection> muonsToken_;
  const edm::EDGetTokenT<reco::TrackCollection> tracksToken_;
  const edm::EDGetTokenT<MapType> trkFixedToken_;

  TTree* recoTree_ = nullptr;
  TTree* genTree_ = nullptr;
  unsigned int b_run = 0, b_lumi = 0;
  unsigned long long b_event = 0;
  // trackerMuons
  float r_pt, r_eta, r_phi, r_trkMuPurity;
  int r_isGlobal, r_isTracker, r_isPFMuon;
  // genMuons
  float g_pt, g_eta, g_phi;
  int g_isSignal;
  std::vector<float> c_pt, c_eta, c_trkPurity;
  std::vector<int> c_isGlobal, c_isTracker, c_isPFMuon;
};

ME0TruthNtuplizer::ME0TruthNtuplizer(edm::ParameterSet const& cfg)
    : muonMinPt_(cfg.getParameter<double>("muonMinPt")),
      genMinAbsEta_(cfg.getParameter<double>("genMinAbsEta")),
      genMaxAbsEta_(cfg.getParameter<double>("genMaxAbsEta")),
      graphToken_(consumes(cfg.getParameter<edm::InputTag>("src"))),
      muonsToken_(consumes(cfg.getParameter<edm::InputTag>("muons"))),
      tracksToken_(consumes(cfg.getParameter<edm::InputTag>("tracks"))),
      trkFixedToken_(consumes(cfg.getParameter<edm::InputTag>("trackRecoToTruthFixed"))) {
  usesResource("TFileService");
}

void ME0TruthNtuplizer::beginJob() {
  edm::Service<TFileService> fs;
  recoTree_ = fs->make<TTree>("trackerMuons", "Global or tracker muons: purity of the track");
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
  auto* g = genTree_;
  g->Branch("genPt", &g_pt, "genPt/F");
  g->Branch("genEta", &g_eta, "genEta/F");
  g->Branch("genPhi", &g_phi, "genPhi/F");
  g->Branch("isSignal", &g_isSignal, "isSignal/I");
  g->Branch("cand_pt", &c_pt);
  g->Branch("cand_eta", &c_eta);
  g->Branch("cand_isGlobal", &c_isGlobal);
  g->Branch("cand_isTracker", &c_isTracker);
  g->Branch("cand_isPFMuon", &c_isPFMuon);
  g->Branch("cand_trkPurity", &c_trkPurity);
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
  const edm::ProductID trackPid = tracks.isValid() ? tracks.id() : edm::ProductID{};

  auto isMuon = [&](unsigned int id) { return id < nParticles && std::abs(graph.particle(id).pdgId()) == 13; };

  // global or tracker muons whose inner track is in the associated track collection
  std::vector<reco::Muon const*> recoMuons;
  if (muons.isValid())
    for (auto const& mu : *muons)
      if ((mu.isGlobalMuon() || mu.isTrackerMuon()) && mu.innerTrack().isNonnull() &&
          mu.innerTrack().id() == trackPid)
        recoMuons.push_back(&mu);

  // ── reco muons: purity of the track w.r.t. the best truth muon ──
  for (auto const* mu : recoMuons) {
    r_pt = mu->pt();
    r_eta = mu->eta();
    r_phi = mu->phi();
    r_isGlobal = mu->isGlobalMuon();
    r_isTracker = mu->isTrackerMuon();
    r_isPFMuon = mu->isPFMuon();
    r_trkMuPurity = 0.f;
    for (auto const& e : *rowOf(trkFixed, mu->innerTrack().key()))
      if (isMuon(e.index()))
        r_trkMuPurity = std::max(r_trkMuPurity, 1.f - e.score());
    recoTree_->Fill();
  }

  // ── truth muons: the reco muons whose track shares hits with them ──
  for (unsigned int id = 0; id < nParticles; ++id) {
    if (!isMuon(id))
      continue;
    auto const& p4 = graph.particles()[id].momentum;
    if (p4.pt() < muonMinPt_ || std::abs(p4.eta()) < genMinAbsEta_ || std::abs(p4.eta()) > genMaxAbsEta_)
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
    for (auto const* mu : recoMuons) {
      for (auto const& e : *rowOf(trkFixed, mu->innerTrack().key())) {
        if (e.index() != id)
          continue;
        c_pt.push_back(mu->pt());
        c_eta.push_back(mu->eta());
        c_trkPurity.push_back(1.f - e.score());
        c_isGlobal.push_back(mu->isGlobalMuon());
        c_isTracker.push_back(mu->isTrackerMuon());
        c_isPFMuon.push_back(mu->isPFMuon());
        break;
      }
    }
    genTree_->Fill();
  }
}

void ME0TruthNtuplizer::fillDescriptions(edm::ConfigurationDescriptions& descriptions) {
  edm::ParameterSetDescription desc;
  desc.add<double>("muonMinPt", 0.5);
  desc.add<double>("genMinAbsEta", 1.5);
  desc.add<double>("genMaxAbsEta", 3.2);
  desc.add<edm::InputTag>("src", edm::InputTag("truthLogicalGraphProducer"));
  desc.add<edm::InputTag>("muons", edm::InputTag("muons"));
  desc.add<edm::InputTag>("tracks", edm::InputTag("generalTracks"));
  desc.add<edm::InputTag>("trackRecoToTruthFixed",
                          edm::InputTag("allTrackToTruthBranchAssociators", "generalTracksRecoToTruthFixed"));
  descriptions.add("me0TruthNtuplizer", desc);
}

DEFINE_FWK_MODULE(ME0TruthNtuplizer);
