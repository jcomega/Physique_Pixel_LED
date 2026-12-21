#include "record.h"

namespace laverush {

namespace {
constexpr int SCORE_MAX = 1000000;
constexpr float DUREE_MAX = 360000;  // 100 h
}  // namespace

void Record::fixer(int s, float d) {
  const bool ok = s > 0 && s <= SCORE_MAX && d >= 0 && d <= DUREE_MAX;
  score = ok ? s : 0;
  duree = ok ? d : 0;
}

bool Record::proposer(int s, float d) {
  if (s <= score || s > SCORE_MAX) return false;
  score = s;
  duree = (d >= 0 && d <= DUREE_MAX) ? d : 0;
  return true;
}

}  // namespace laverush
