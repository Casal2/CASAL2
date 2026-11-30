/**
 * @file Metric.h
 * @author Scott Rasmussen (scott.rasmussen@zaita.com)
 * @github https://github.com/Zaita
 * @date 27/11/2026
 * @section LICENSE
 *
 * Copyright Casal2 Project 2024 - https://github.com/Casal2/
 *
 * @section DESCRIPTION
 *
 * Euclidean metric for Hamiltonian samplers. The metric is held as the inverse
 * mass matrix Minv, which plays the role of the posterior covariance Sigma.
 *
 *   p ~ N(0, Minv^-1)      K(p) = 0.5 p' Minv p      dK/dp = Minv p
 *
 * A diagonal metric ignores the off-diagonal elements.
 */
#ifndef SOURCE_MCMCS_GRADIENT_METRIC_H_
#define SOURCE_MCMCS_GRADIENT_METRIC_H_

// headers
#include "LinearAlgebra.h"
#include "RandomSource.h"

// namespaces
namespace niwa::mcmcs::gradient {

enum class MetricKind { kDiag, kDense };

/**
 * @brief Class definition
 */
class Metric {
public:
  // methods
  Metric(unsigned dimension, MetricKind kind);  // identity
  bool   SetCovariance(const Matrix& sigma);
  bool   SetDiagonal(const Vector& variances);
  Vector SampleMomentum(RandomSource& rng) const;
  Vector Velocity(const Vector& p) const;
  double KineticEnergy(const Vector& p) const;

  // accessors
  unsigned      dimension() const { return dimension_; }
  MetricKind    kind() const { return kind_; }
  const Matrix& inverse_mass() const { return inverse_mass_; }

private:
  // members
  unsigned   dimension_;
  MetricKind kind_;
  Matrix     inverse_mass_;  // always n x n; zero off-diagonal for kDiag
  Matrix     cholesky_;      // lower factor of inverse_mass_ (dense only)
  Vector     sd_;            // sqrt of the diagonal (diagonal only)
};

}  // namespace niwa::mcmcs::gradient

#endif  // SOURCE_MCMCS_GRADIENT_METRIC_H_
