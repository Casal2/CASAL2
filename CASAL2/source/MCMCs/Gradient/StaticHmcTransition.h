/**
 * @file StaticHmcTransition.h
 * @author Scott Rasmussen (scott.rasmussen@zaita.com)
 * @github https://github.com/Zaita
 * @date 27/11/2026
 * @section LICENSE
 *
 * Copyright Casal2 Project 2024 - https://github.com/Casal2/
 *
 * @section DESCRIPTION
 *
 * Static HMC: up to leapfrog_steps leapfrog steps (the count drawn uniformly
 * from 1..leapfrog_steps each transition), then a Metropolis accept.
 * Unit tests only. It shows that Transition holds a second algorithm, and
 * that the shared warmup works with it.
 */
#ifndef SOURCE_MCMCS_GRADIENT_STATICHMCTRANSITION_H_
#define SOURCE_MCMCS_GRADIENT_STATICHMCTRANSITION_H_
#ifdef TESTMODE

// headers
#include "Transition.h"

// namespaces
namespace niwa::mcmcs::gradient {

/**
 * @brief Class definition
 */
class StaticHmcTransition : public Transition {
public:
  explicit StaticHmcTransition(unsigned leapfrog_steps, double max_delta_h = 1000.0) : leapfrog_steps_(leapfrog_steps), max_delta_h_(max_delta_h) {}
  TransitionInfo Step(PhasePoint& current, double step_size, TargetDensity& target, const Metric& metric, RandomSource& rng) override;

private:
  unsigned leapfrog_steps_;
  double   max_delta_h_;
};

}  // namespace niwa::mcmcs::gradient

#endif  // TESTMODE
#endif  // SOURCE_MCMCS_GRADIENT_STATICHMCTRANSITION_H_
