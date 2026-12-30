#!/bin/bash
# Run the step3 RECO + truth associators + ME0TruthNtuplizer on a few events.
#   run_test.sh <step2 file> [nEvents=2] [extra cmsRun options, e.g. recoContent=slim]
# The step2 file must have the truth graph (truthLogicalGraphProducer) and, for the segment truth
# at the strip / wire level, the muon digi sim links (FEVTDEBUGHLT). Output in test/run/:
# me0_truth.root, log.txt (and step3.root with recoContent=slim).
cd "$(dirname "$0")" || exit 1
[ -n "$CMSSW_BASE" ] || { echo "cmsenv first"; exit 1; }
[ -n "$1" ] || { echo "Usage: $0 <step2 file> [nEvents] [options]"; exit 1; }
INPUT=$1
NEVENTS=${2:-2}
shift $(( $# < 2 ? $# : 2 ))

# step3_RECO_cfg.py: made once, with the KF muon ID
[ -f step3_RECO_cfg.py ] || ./setup_configs.sh me0id || exit 1

mkdir -p run && cd run || exit 1
# cmsRun does not overwrite an existing output file
rm -f me0_truth.root step3.root
cmsRun ../step3_me0truth_cfg.py inputFiles="$INPUT" maxEvents="$NEVENTS" "$@" > log.txt 2>&1
RC=$?
echo "cmsRun exit code: $RC (log: $(pwd)/log.txt)"
[ $RC -eq 0 ] && ls -l "$(pwd)"/*.root
exit $RC
