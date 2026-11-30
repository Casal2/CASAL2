/**
 * @file StaticHmcTransition.cpp
 * @author Scott Rasmussen (scott.rasmussen@zaita.com)
 * @github https://github.com/Zaita
 * @date 27/11/2026
 * @section LICENSE
 *
 * Copyright Casal2 Project 2024 - https://github.com/Casal2/
 *
 */
#ifdef TESTMODE

// headers
#include "StaticHmcTransition.h"

#include <cmath>

// namespaces
namespace niwa::mcmcs::gradient {

TransitionInfo StaticHmcTransition::Step(PhasePoint& current, double step_size, TargetDensity& target, const Metric& metric, RandomSource& rng) {
  PhasePoint start = current;
  start.p_         = metric.SampleMomentum(rng);
  double h0        = Hamiltonian(start, metric);

  // A random path length (independent of the state, so detailed balance holds) avoids the
  // resonance a fixed length has with periodic trajectories (Neal 2011, "MCMC using Hamiltonian dynamics")
  unsigned steps = 1 + static_cast<unsigned>(rng.uniform() * leapfrog_steps_);
  if (steps > leapfrog_steps_)
    steps = leapfrog_steps_;

  TransitionInfo info;
  PhasePoint     z = start;
  for (unsigned i = 0; i < steps; ++i) {
    ++info.leapfrog_steps_;
    if (Leapfrog(target, metric, step_size, z) != EvalStatus::kValid)
      break;
  }

  double h          = Hamiltonian(z, metric);  // +inf if invalid
  info.divergent_   = !(h - h0 <= max_delta_h_);
  info.accept_stat_ = (h0 - h > 0) ? 1.0 : (std::isnan(h) ? 0.0 : std::exp(h0 - h));
  current           = rng.uniform() < info.accept_stat_ ? z : start;
  info.energy_      = Hamiltonian(current, metric);
  return info;
}

}  // namespace niwa::mcmcs::gradient

#endif  // TESTMODE
