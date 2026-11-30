/**
 * @file Leapfrog.cpp
 * @author Scott Rasmussen (scott.rasmussen@zaita.com)
 * @github https://github.com/Zaita
 * @date 27/11/2026
 * @section LICENSE
 *
 * Copyright Casal2 Project 2024 - https://github.com/Casal2/
 *
 */

// headers
#include "Leapfrog.h"

#include <cmath>
#include <limits>

// namespaces
namespace niwa::mcmcs::gradient {

EvalStatus EvaluateAt(TargetDensity& target, PhasePoint& point) {
  Evaluation evaluation = target.Evaluate(point.y_);

  bool valid = evaluation.status_ == EvalStatus::kValid && std::isfinite(evaluation.log_density_) && evaluation.gradient_.size() == point.y_.size();
  if (valid) {
    for (double g : evaluation.gradient_) {
      if (!std::isfinite(g)) {
        valid = false;
        break;
      }
    }
  }

  point.log_density_ = evaluation.log_density_;
  point.gradient_    = std::move(evaluation.gradient_);
  point.components_  = evaluation.components_;
  point.status_      = valid ? EvalStatus::kValid : EvalStatus::kInvalid;
  return point.status_;
}

double Hamiltonian(const PhasePoint& point, const Metric& metric) {
  if (point.status_ != EvalStatus::kValid)
    return std::numeric_limits<double>::infinity();
  return -point.log_density_ + metric.KineticEnergy(point.p_);
}

EvalStatus Leapfrog(TargetDensity& target, const Metric& metric, double eps, PhasePoint& point) {
  const size_t n = point.y_.size();
  for (size_t i = 0; i < n; ++i) point.p_[i] += 0.5 * eps * point.gradient_[i];

  Vector velocity = metric.Velocity(point.p_);
  for (size_t i = 0; i < n; ++i) point.y_[i] += eps * velocity[i];

  if (EvaluateAt(target, point) != EvalStatus::kValid)
    return EvalStatus::kInvalid;

  for (size_t i = 0; i < n; ++i) point.p_[i] += 0.5 * eps * point.gradient_[i];
  return EvalStatus::kValid;
}

}  // namespace niwa::mcmcs::gradient
