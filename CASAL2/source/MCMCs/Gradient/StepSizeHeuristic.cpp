/**
 * @file StepSizeHeuristic.cpp
 * @author Scott Rasmussen (scott.rasmussen@zaita.com)
 * @github https://github.com/Zaita
 * @date 27/11/2026
 * @section LICENSE
 *
 * Copyright Casal2 Project 2024 - https://github.com/Casal2/
 *
 */

// headers
#include "StepSizeHeuristic.h"

#include <cmath>
#include <limits>

// namespaces
namespace niwa::mcmcs::gradient {

namespace {
/**
 * @brief H0 - H after one leapfrog step from start with fresh momentum. -inf if the step is invalid
 */
double OneStepDeltaH(TargetDensity& target, const Metric& metric, const PhasePoint& start, double step_size, RandomSource& rng) {
  PhasePoint z = start;
  z.p_         = metric.SampleMomentum(rng);
  double h0    = Hamiltonian(z, metric);
  Leapfrog(target, metric, step_size, z);
  double h = Hamiltonian(z, metric);
  if (std::isnan(h))
    h = std::numeric_limits<double>::infinity();
  return h0 - h;
}
}  // namespace

double FindReasonableStepSize(TargetDensity& target, const Metric& metric, const PhasePoint& start, double step_size, RandomSource& rng) {
  if (!(step_size > 0.0) || !std::isfinite(step_size))
    step_size = 1.0;

  const double log_threshold = std::log(0.8);
  double       delta_h       = OneStepDeltaH(target, metric, start, step_size, rng);
  const int    direction     = delta_h > log_threshold ? 1 : -1;

  while (step_size > kMinStepSize && step_size < kMaxStepSize) {
    delta_h = OneStepDeltaH(target, metric, start, step_size, rng);
    if (direction == 1 && !(delta_h > log_threshold))
      break;
    if (direction == -1 && !(delta_h < log_threshold))
      break;
    step_size = direction == 1 ? 2.0 * step_size : 0.5 * step_size;
  }

  if (step_size < kMinStepSize)
    return kMinStepSize;
  if (step_size > kMaxStepSize)
    return kMaxStepSize;
  return step_size;
}

}  // namespace niwa::mcmcs::gradient
