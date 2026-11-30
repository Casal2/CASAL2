/**
 * @file Adapter.cpp
 * @author Scott Rasmussen (scott.rasmussen@zaita.com)
 * @github https://github.com/Zaita
 * @date 27/11/2026
 * @section LICENSE
 *
 * Copyright Casal2 Project 2024 - https://github.com/Casal2/
 *
 */

// headers
#include "Adapter.h"

// namespaces
namespace niwa::mcmcs::gradient {

Adapter::Adapter(unsigned dimension, unsigned num_warmup, double target_accept) : dual_averaging_(target_accept), schedule_(num_warmup), welford_(dimension) {}

void Adapter::Restart(double step_size) {
  dual_averaging_.Restart(step_size);
}

bool Adapter::Update(unsigned iteration, double accept_stat, const Vector& y, Metric& metric, double& step_size) {
  step_size = dual_averaging_.Learn(accept_stat);

  if (schedule_.InMetricWindow(iteration))
    welford_.Add(y);

  if (!schedule_.EndOfMetricWindow(iteration))
    return false;

  // A dense estimate that is not positive definite falls back to its diagonal.
  // The regularisation keeps the diagonal positive, so that cannot fail.
  Matrix covariance = welford_.Regularised();
  if (!metric.SetCovariance(covariance)) {
    Vector variances(covariance.size());
    for (size_t i = 0; i < covariance.size(); ++i) variances[i] = covariance[i][i];
    metric.SetDiagonal(variances);
  }
  welford_.Reset();
  ++metric_updates_;
  return true;
}

}  // namespace niwa::mcmcs::gradient
