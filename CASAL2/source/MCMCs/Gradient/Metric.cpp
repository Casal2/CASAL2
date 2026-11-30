/**
 * @file Metric.cpp
 * @author Scott Rasmussen (scott.rasmussen@zaita.com)
 * @github https://github.com/Zaita
 * @date 27/11/2026
 * @section LICENSE
 *
 * Copyright Casal2 Project 2024 - https://github.com/Casal2/
 *
 */

// headers
#include "Metric.h"

#include <cmath>

// namespaces
namespace niwa::mcmcs::gradient {

Metric::Metric(unsigned dimension, MetricKind kind) : dimension_(dimension), kind_(kind) {
  inverse_mass_ = Identity(dimension);
  cholesky_     = Identity(dimension);
  sd_.assign(dimension, 1.0);
}

/**
 * @brief Set the inverse mass matrix to sigma. A diagonal metric uses only the diagonal.
 *
 * @return false, leaving the metric unchanged, if sigma (or its diagonal) is not positive definite
 */
bool Metric::SetCovariance(const Matrix& sigma) {
  if (sigma.size() != dimension_)
    return false;
  if (kind_ == MetricKind::kDiag) {
    Vector diagonal(dimension_);
    for (unsigned i = 0; i < dimension_; ++i) {
      if (sigma[i].size() != dimension_)
        return false;
      diagonal[i] = sigma[i][i];
    }
    return SetDiagonal(diagonal);
  }

  Matrix l;
  if (!Cholesky(sigma, l))
    return false;
  inverse_mass_ = sigma;
  cholesky_     = l;
  for (unsigned i = 0; i < dimension_; ++i) sd_[i] = l[i][i];
  return true;
}

/**
 * @brief Set a diagonal inverse mass matrix. For a dense metric this is a dense matrix with zero correlations
 *
 * @return false, leaving the metric unchanged, if any variance is not positive and finite
 */
bool Metric::SetDiagonal(const Vector& variances) {
  if (variances.size() != dimension_)
    return false;
  for (double v : variances) {
    if (!(v > 0.0) || !std::isfinite(v))
      return false;
  }
  inverse_mass_.assign(dimension_, Vector(dimension_, 0.0));
  cholesky_.assign(dimension_, Vector(dimension_, 0.0));
  for (unsigned i = 0; i < dimension_; ++i) {
    inverse_mass_[i][i] = variances[i];
    sd_[i]              = std::sqrt(variances[i]);
    cholesky_[i][i]     = sd_[i];
  }
  return true;
}

/**
 * @brief Draw p ~ N(0, Minv^-1). With Minv = L L', p = L'^-1 z has covariance (L L')^-1
 */
Vector Metric::SampleMomentum(RandomSource& rng) const {
  Vector z(dimension_);
  for (unsigned i = 0; i < dimension_; ++i) z[i] = rng.normal();
  if (kind_ == MetricKind::kDiag) {
    for (unsigned i = 0; i < dimension_; ++i) z[i] /= sd_[i];
    return z;
  }
  return SolveLowerTranspose(cholesky_, z);
}

/**
 * @brief dK/dp = Minv p, the rate of change of position
 */
Vector Metric::Velocity(const Vector& p) const {
  if (kind_ == MetricKind::kDiag) {
    Vector v(p);
    for (unsigned i = 0; i < dimension_; ++i) v[i] *= inverse_mass_[i][i];
    return v;
  }
  return MatVec(inverse_mass_, p);
}

double Metric::KineticEnergy(const Vector& p) const {
  return 0.5 * Dot(p, Velocity(p));
}

}  // namespace niwa::mcmcs::gradient
