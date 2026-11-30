/**
 * @file Sampler.h
 * @author Scott Rasmussen (scott.rasmussen@zaita.com)
 * @github https://github.com/Zaita
 * @date 27/11/2026
 * @section LICENSE
 *
 * Copyright Casal2 Project 2024 - https://github.com/Casal2/
 *
 * @section DESCRIPTION
 *
 * Model-free driver for one gradient-based chain: initial step size, warmup
 * adaptation, then sampling with fixed step size and metric. Iterate() runs
 * one iteration, so a caller can record or report each draw as it is made.
 */
#ifndef SOURCE_MCMCS_GRADIENT_SAMPLER_H_
#define SOURCE_MCMCS_GRADIENT_SAMPLER_H_

// headers
#include "Adapter.h"
#include "Transition.h"

// namespaces
namespace niwa::mcmcs::gradient {

struct SamplerSettings {
  unsigned   num_warmup_        = 1000;
  double     target_accept_     = 0.8;
  MetricKind metric_kind_       = MetricKind::kDense;
  double     initial_step_size_ = 1.0;
};

/**
 * @brief Class definition
 */
class Sampler {
public:
  // methods
  Sampler(TargetDensity& target, Transition& transition, RandomSource& rng, const SamplerSettings& settings);

  /**
   * @brief Set the starting metric, e.g. from the MPD covariance. Call before Initialise()
   * @return false, leaving the identity metric, if sigma is not positive definite
   */
  bool SetInitialCovariance(const Matrix& sigma) { return metric_.SetCovariance(sigma); }

  /**
   * @brief Evaluate the start point and find the initial step size
   * @return false if the start point is invalid
   */
  bool           Initialise(const Vector& y0);
  TransitionInfo Iterate();

  // accessors
  const PhasePoint& current() const { return current_; }
  const Metric&     metric() const { return metric_; }
  double            step_size() const { return step_size_; }
  unsigned          iteration() const { return iteration_; }
  bool              in_warmup() const { return iteration_ < settings_.num_warmup_; }
  const Adapter&    adapter() const { return adapter_; }

private:
  // members
  TargetDensity&  target_;
  Transition&     transition_;
  RandomSource&   rng_;
  SamplerSettings settings_;
  Metric          metric_;
  Adapter         adapter_;
  PhasePoint      current_;
  double          step_size_ = 1.0;
  unsigned        iteration_ = 0;
};

/**
 * @brief Draws and diagnostics from RunChain(). Only post-warmup iterations are kept
 */
struct ChainResult {
  bool                        initialised_ = false;
  std::vector<Vector>         draws_;
  std::vector<TransitionInfo> infos_;
  double                      step_size_ = 0.0;
  Matrix                      inverse_mass_;
};

ChainResult RunChain(TargetDensity& target, Transition& transition, RandomSource& rng, const SamplerSettings& settings, const Vector& y0, unsigned num_samples);

}  // namespace niwa::mcmcs::gradient

#endif  // SOURCE_MCMCS_GRADIENT_SAMPLER_H_
