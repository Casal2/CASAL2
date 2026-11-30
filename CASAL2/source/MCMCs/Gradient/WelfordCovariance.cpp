/**
 * @file WelfordCovariance.cpp
 * @author Scott Rasmussen (scott.rasmussen@zaita.com)
 * @github https://github.com/Zaita
 * @date 27/11/2026
 * @section LICENSE
 *
 * Copyright Casal2 Project 2024 - https://github.com/Casal2/
 *
 */

// headers
#include "WelfordCovariance.h"

// namespaces
namespace niwa::mcmcs::gradient {

WelfordCovariance::WelfordCovariance(unsigned dimension) : dimension_(dimension) {
  Reset();
}

void WelfordCovariance::Reset() {
  count_ = 0;
  mean_.assign(dimension_, 0.0);
  m2_.assign(dimension_, Vector(dimension_, 0.0));
}

void WelfordCovariance::Add(const Vector& x) {
  ++count_;
  Vector delta(dimension_);
  for (unsigned i = 0; i < dimension_; ++i) {
    delta[i] = x[i] - mean_[i];
    mean_[i] += delta[i] / static_cast<double>(count_);
  }
  // m2 += (x - old_mean)(x - new_mean)'
  for (unsigned i = 0; i < dimension_; ++i) {
    for (unsigned j = 0; j < dimension_; ++j) m2_[i][j] += delta[i] * (x[j] - mean_[j]);
  }
}

Matrix WelfordCovariance::Covariance() const {
  Matrix result(dimension_, Vector(dimension_, 0.0));
  if (count_ < 2)
    return result;
  double divisor = static_cast<double>(count_ - 1);
  for (unsigned i = 0; i < dimension_; ++i) {
    for (unsigned j = 0; j < dimension_; ++j) result[i][j] = m2_[i][j] / divisor;
  }
  return result;
}

Matrix WelfordCovariance::Regularised() const {
  Matrix result = Covariance();
  double n      = static_cast<double>(count_);
  double weight = n / (n + 5.0);
  double shrink = 1e-3 * 5.0 / (n + 5.0);
  for (unsigned i = 0; i < dimension_; ++i) {
    for (unsigned j = 0; j < dimension_; ++j) result[i][j] *= weight;
    result[i][i] += shrink;
  }
  return result;
}

}  // namespace niwa::mcmcs::gradient
