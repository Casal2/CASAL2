/**
 * @file Adapter.h
 * @author Scott Rasmussen (scott.rasmussen@zaita.com)
 * @github https://github.com/Zaita
 * @date 27/11/2026
 * @section LICENSE
 *
 * Copyright Casal2 Project 2024 - https://github.com/Casal2/
 *
 * @section DESCRIPTION
 *
 * Warmup adaptation of step size and metric, as in Stan's adapt_*_e_nuts:
 * dual averaging every warmup iteration, plus a metric update from the slow
 * window draws at the end of each window.
 */
#ifndef SOURCE_MCMCS_GRADIENT_ADAPTER_H_
#define SOURCE_MCMCS_GRADIENT_ADAPTER_H_

// headers
#include "DualAveraging.h"
#include "Metric.h"
#include "WarmupSchedule.h"
#include "WelfordCovariance.h"

// namespaces
namespace niwa::mcmcs::gradient {

/**
 * @brief Class definition
 */
class Adapter {
public:
  // methods
  Adapter(unsigned dimension, unsigned num_warmup, double target_accept);
  void Restart(double step_size);

  /**
   * @brief Adapt after warmup iteration `iteration` (0-based).
   *
   * @param step_size Receives the dual averaging step size for the next iteration
   * @return true if the metric was replaced. The caller then searches for a new step size and calls Restart()
   */
  bool   Update(unsigned iteration, double accept_stat, const Vector& y, Metric& metric, double& step_size);
  double FinalStepSize() const { return dual_averaging_.FinalStepSize(); }

  // accessors
  const WarmupSchedule& schedule() const { return schedule_; }
  unsigned              metric_updates() const { return metric_updates_; }

private:
  // members
  DualAveraging     dual_averaging_;
  WarmupSchedule    schedule_;
  WelfordCovariance welford_;
  unsigned          metric_updates_ = 0;
};

}  // namespace niwa::mcmcs::gradient

#endif  // SOURCE_MCMCS_GRADIENT_ADAPTER_H_
