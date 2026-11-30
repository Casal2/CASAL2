/**
 * @file WelfordCovariance.h
 * @author Scott Rasmussen (scott.rasmussen@zaita.com)
 * @github https://github.com/Zaita
 * @date 27/11/2026
 * @section LICENSE
 *
 * Copyright Casal2 Project 2024 - https://github.com/Casal2/
 *
 * @section DESCRIPTION
 *
 * Streaming (Welford) estimate of the mean and sample covariance of warmup
 * draws, used to adapt the metric.
 */
#ifndef SOURCE_MCMCS_GRADIENT_WELFORDCOVARIANCE_H_
#define SOURCE_MCMCS_GRADIENT_WELFORDCOVARIANCE_H_

// headers
#include "LinearAlgebra.h"

// namespaces
namespace niwa::mcmcs::gradient {

/**
 * @brief Class definition
 */
class WelfordCovariance {
public:
  // methods
  explicit WelfordCovariance(unsigned dimension);
  void   Reset();
  void   Add(const Vector& x);
  Matrix Covariance() const;   // divisor n - 1. Needs at least 2 samples
  Matrix Regularised() const;  // Stan: (n/(n+5)) Sigma + 1e-3 (5/(n+5)) I

  // accessors
  unsigned      count() const { return count_; }
  const Vector& mean() const { return mean_; }

private:
  // members
  unsigned dimension_;
  unsigned count_ = 0;
  Vector   mean_;
  Matrix   m2_;
};

}  // namespace niwa::mcmcs::gradient

#endif  // SOURCE_MCMCS_GRADIENT_WELFORDCOVARIANCE_H_
