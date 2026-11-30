/**
 * @file Transition.h
 * @author Scott Rasmussen (scott.rasmussen@zaita.com)
 * @github https://github.com/Zaita
 * @date 27/11/2026
 * @section LICENSE
 *
 * Copyright Casal2 Project 2024 - https://github.com/Casal2/
 *
 * @section DESCRIPTION
 *
 * One Markov transition of a gradient-based sampler. A new algorithm
 * implements Step(); warmup, adaptation and reporting are shared.
 */
#ifndef SOURCE_MCMCS_GRADIENT_TRANSITION_H_
#define SOURCE_MCMCS_GRADIENT_TRANSITION_H_

// headers
#include "Leapfrog.h"
#include "RandomSource.h"

// namespaces
namespace niwa::mcmcs::gradient {

/**
 * @brief Diagnostics from one transition
 */
struct TransitionInfo {
  double   accept_stat_    = 0.0;  // drives step size adaptation
  unsigned tree_depth_     = 0;
  unsigned leapfrog_steps_ = 0;
  bool     divergent_      = false;
  double   energy_         = 0.0;  // Hamiltonian of the selected point
};

/**
 * @brief Abstract transition
 */
class Transition {
public:
  virtual ~Transition() = default;

  /**
   * @brief Move current to the next state of the chain.
   *
   * @param current A valid, evaluated point. Replaced by the selected sample, which is always valid.
   * Its momentum is the one it was selected with
   */
  virtual TransitionInfo Step(PhasePoint& current, double step_size, TargetDensity& target, const Metric& metric, RandomSource& rng) = 0;
};

}  // namespace niwa::mcmcs::gradient

#endif  // SOURCE_MCMCS_GRADIENT_TRANSITION_H_
