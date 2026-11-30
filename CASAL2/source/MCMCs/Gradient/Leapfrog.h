/**
 * @file Leapfrog.h
 * @author Scott Rasmussen (scott.rasmussen@zaita.com)
 * @github https://github.com/Zaita
 * @date 27/11/2026
 * @section LICENSE
 *
 * Copyright Casal2 Project 2024 - https://github.com/Casal2/
 *
 * @section DESCRIPTION
 *
 * Phase-space points, evaluation and the leapfrog integrator.
 *
 * Potential energy is U(y) = -log p(y), so H(y, p) = -log p(y) + K(p).
 */
#ifndef SOURCE_MCMCS_GRADIENT_LEAPFROG_H_
#define SOURCE_MCMCS_GRADIENT_LEAPFROG_H_

// headers
#include "Metric.h"
#include "TargetDensity.h"

// namespaces
namespace niwa::mcmcs::gradient {

/**
 * @brief A position and momentum, with the evaluation at that position.
 * The score components travel with the point through tree building, so the
 * selected sample reports the components it was evaluated with
 */
struct PhasePoint {
  Vector          y_;
  Vector          p_;
  Vector          gradient_;
  double          log_density_ = 0.0;
  ScoreComponents components_;
  EvalStatus      status_ = EvalStatus::kInvalid;
};

/**
 * @brief Evaluate the target at point.y_ and store the result in point.
 * A non-finite log density or gradient, or a gradient of the wrong size, marks the point invalid
 */
EvalStatus EvaluateAt(TargetDensity& target, PhasePoint& point);

/**
 * @brief H = -log p(y) + K(p). +infinity for an invalid point
 */
double Hamiltonian(const PhasePoint& point, const Metric& metric);

/**
 * @brief One leapfrog step of size eps (negative to integrate backwards in time).
 * point must hold a valid evaluation on entry. Stops after the evaluation if it is invalid
 */
EvalStatus Leapfrog(TargetDensity& target, const Metric& metric, double eps, PhasePoint& point);

}  // namespace niwa::mcmcs::gradient

#endif  // SOURCE_MCMCS_GRADIENT_LEAPFROG_H_
