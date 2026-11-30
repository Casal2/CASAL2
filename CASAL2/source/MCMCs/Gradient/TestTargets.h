/**
 * @file TestTargets.h
 * @author Scott Rasmussen (scott.rasmussen@zaita.com)
 * @github https://github.com/Zaita
 * @date 27/11/2026
 * @section LICENSE
 *
 * Copyright Casal2 Project 2024 - https://github.com/Casal2/
 *
 * @section DESCRIPTION
 *
 * Analytic target densities and statistics helpers for the kernel unit tests.
 */
#ifndef SOURCE_MCMCS_GRADIENT_TESTTARGETS_H_
#define SOURCE_MCMCS_GRADIENT_TESTTARGETS_H_
#ifdef TESTMODE

// headers
#include <cmath>

#include "LinearAlgebra.h"
#include "TargetDensity.h"

// namespaces
namespace niwa::mcmcs::gradient::testing {

/**
 * @brief Inverse of a symmetric positive definite matrix via Cholesky
 */
inline Matrix InverseSpd(const Matrix& a) {
  Matrix l;
  Cholesky(a, l);
  const size_t n = a.size();
  Matrix       result(n, Vector(n, 0.0));
  for (size_t j = 0; j < n; ++j) {
    Vector e(n, 0.0);
    e[j]     = 1.0;
    Vector x = SolveLowerTranspose(l, SolveLower(l, e));
    for (size_t i = 0; i < n; ++i) result[i][j] = x[i];
  }
  return result;
}

/**
 * @brief Multivariate normal N(mean, sigma), unnormalised
 */
class GaussianTarget : public TargetDensity {
public:
  GaussianTarget(const Vector& mean, const Matrix& sigma) : mean_(mean), precision_(InverseSpd(sigma)) {}
  unsigned   dimension() const override { return static_cast<unsigned>(mean_.size()); }
  Evaluation Evaluate(const Vector& y) override {
    ++evaluations_;
    Vector diff(y);
    for (size_t i = 0; i < y.size(); ++i) diff[i] -= mean_[i];
    Vector     pd = MatVec(precision_, diff);
    Evaluation e;
    e.status_      = EvalStatus::kValid;
    e.log_density_ = -0.5 * Dot(diff, pd);
    e.gradient_.resize(y.size());
    for (size_t i = 0; i < y.size(); ++i) e.gradient_[i] = -pd[i];
    e.components_.score_      = -e.log_density_;
    e.components_.likelihood_ = -e.log_density_;
    return e;
  }
  unsigned evaluations_ = 0;

private:
  Vector mean_;
  Matrix precision_;
};

/**
 * @brief Standard normal in n dimensions
 */
class StdGaussian : public GaussianTarget {
public:
  explicit StdGaussian(unsigned n) : GaussianTarget(Vector(n, 0.0), Identity(n)) {}
};

/**
 * @brief Standard normal that cannot be evaluated where y[0] > limit
 */
class HalfSpaceInvalid : public StdGaussian {
public:
  HalfSpaceInvalid(unsigned n, double limit) : StdGaussian(n), limit_(limit) {}
  Evaluation Evaluate(const Vector& y) override {
    if (y[0] > limit_) {
      Evaluation e;
      e.status_ = EvalStatus::kInvalid;
      return e;
    }
    return StdGaussian::Evaluate(y);
  }

private:
  double limit_;
};

/**
 * @brief 2D correlated normal with standard deviations sd1, sd2 and correlation rho
 */
inline Matrix Covariance2(double sd1, double sd2, double rho) {
  return {{sd1 * sd1, rho * sd1 * sd2}, {rho * sd1 * sd2, sd2 * sd2}};
}

inline Vector SampleMean(const std::vector<Vector>& draws) {
  Vector mean(draws.front().size(), 0.0);
  for (const auto& d : draws) AddInPlace(mean, d);
  for (double& m : mean) m /= static_cast<double>(draws.size());
  return mean;
}

inline Matrix SampleCovariance(const std::vector<Vector>& draws) {
  Vector       mean = SampleMean(draws);
  const size_t n    = mean.size();
  Matrix       cov(n, Vector(n, 0.0));
  for (const auto& d : draws) {
    for (size_t i = 0; i < n; ++i) {
      for (size_t j = 0; j < n; ++j) cov[i][j] += (d[i] - mean[i]) * (d[j] - mean[j]);
    }
  }
  for (auto& row : cov) {
    for (double& c : row) c /= static_cast<double>(draws.size() - 1);
  }
  return cov;
}

/**
 * @brief Monte Carlo standard error of the mean of dimension i, by batch means
 */
inline double BatchMeansSe(const std::vector<Vector>& draws, size_t i, size_t batches = 25) {
  size_t batch_size = draws.size() / batches;
  Vector means(batches, 0.0);
  for (size_t b = 0; b < batches; ++b) {
    for (size_t k = 0; k < batch_size; ++k) means[b] += draws[b * batch_size + k][i];
    means[b] /= static_cast<double>(batch_size);
  }
  double grand = 0.0;
  for (double m : means) grand += m;
  grand /= static_cast<double>(batches);
  double var = 0.0;
  for (double m : means) var += (m - grand) * (m - grand);
  var /= static_cast<double>(batches - 1);
  return std::sqrt(var / static_cast<double>(batches));
}

}  // namespace niwa::mcmcs::gradient::testing

#endif  // TESTMODE
#endif  // SOURCE_MCMCS_GRADIENT_TESTTARGETS_H_
