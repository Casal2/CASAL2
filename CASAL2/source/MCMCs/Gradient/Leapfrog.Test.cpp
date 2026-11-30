/**
 * @file Leapfrog.Test.cpp
 * @author Scott Rasmussen (scott.rasmussen@zaita.com)
 * @github https://github.com/Zaita
 * @date 27/11/2026
 * @section LICENSE
 *
 * Copyright Casal2 Project 2024 - https://github.com/Casal2/
 *
 */
#ifdef TESTMODE

// headers
#include "Leapfrog.h"

#include <gtest/gtest.h>

#include <cmath>

#include "TestTargets.h"

// namespaces
namespace niwa::mcmcs::gradient {

using testing::Covariance2;
using testing::GaussianTarget;
using testing::HalfSpaceInvalid;
using testing::StdGaussian;

namespace {
PhasePoint StartPoint(TargetDensity& target, const Vector& y, const Vector& p) {
  PhasePoint z;
  z.y_ = y;
  z.p_ = p;
  EvaluateAt(target, z);
  return z;
}

double MaxEnergyError(TargetDensity& target, const Metric& metric, double eps, double duration) {
  PhasePoint z     = StartPoint(target, {1.0, -0.5}, {0.3, 0.8});
  double     h0    = Hamiltonian(z, metric);
  double     error = 0.0;
  unsigned   steps = static_cast<unsigned>(std::lround(duration / eps));
  for (unsigned i = 0; i < steps; ++i) {
    Leapfrog(target, metric, eps, z);
    error = std::max(error, std::fabs(Hamiltonian(z, metric) - h0));
  }
  return error;
}
}  // namespace

TEST(Gradient_Leapfrog, EvaluateAt_FlagsNonFiniteAndInvalid) {
  StdGaussian target(2);
  PhasePoint  z = StartPoint(target, {1.0, 2.0}, {0.0, 0.0});
  EXPECT_EQ(EvalStatus::kValid, z.status_);
  EXPECT_DOUBLE_EQ(-2.5, z.log_density_);
  EXPECT_DOUBLE_EQ(2.5, z.components_.score_);

  z.y_ = {std::nan(""), 0.0};
  EXPECT_EQ(EvalStatus::kInvalid, EvaluateAt(target, z));
  EXPECT_TRUE(std::isinf(Hamiltonian(z, Metric(2, MetricKind::kDiag))));

  HalfSpaceInvalid wall(2, 0.0);
  z.y_ = {0.5, 0.0};
  EXPECT_EQ(EvalStatus::kInvalid, EvaluateAt(wall, z));
}

/**
 * Leapfrog is time reversible: integrate, negate momentum, integrate again, and the start is recovered
 */
TEST(Gradient_Leapfrog, IsReversible) {
  Matrix         sigma = Covariance2(1.0, 3.0, 0.7);
  GaussianTarget target({0.5, -1.0}, sigma);
  Metric         metric(2, MetricKind::kDense);
  ASSERT_TRUE(metric.SetCovariance(Covariance2(1.2, 2.5, 0.5)));

  PhasePoint start = StartPoint(target, {1.0, 2.0}, {0.4, -0.3});
  PhasePoint z     = start;
  for (int i = 0; i < 50; ++i) ASSERT_EQ(EvalStatus::kValid, Leapfrog(target, metric, 0.1, z));
  EXPECT_GT(std::fabs(z.y_[0] - start.y_[0]), 0.1);  // it did move
  for (double& p : z.p_) p = -p;
  for (int i = 0; i < 50; ++i) ASSERT_EQ(EvalStatus::kValid, Leapfrog(target, metric, 0.1, z));

  for (size_t i = 0; i < 2; ++i) {
    EXPECT_NEAR(start.y_[i], z.y_[i], 1e-10);
    EXPECT_NEAR(-start.p_[i], z.p_[i], 1e-10);
  }
}

/**
 * Integrating backwards (negative step) is the inverse of integrating forwards
 */
TEST(Gradient_Leapfrog, NegativeStepIsInverse) {
  StdGaussian target(2);
  Metric      metric(2, MetricKind::kDiag);
  PhasePoint  start = StartPoint(target, {1.0, -2.0}, {0.5, 0.5});
  PhasePoint  z     = start;
  Leapfrog(target, metric, 0.3, z);
  Leapfrog(target, metric, -0.3, z);
  for (size_t i = 0; i < 2; ++i) {
    EXPECT_NEAR(start.y_[i], z.y_[i], 1e-12);
    EXPECT_NEAR(start.p_[i], z.p_[i], 1e-12);
  }
}

/**
 * Leapfrog is second order: halving the step size cuts the energy error by about 4
 */
TEST(Gradient_Leapfrog, EnergyErrorIsSecondOrder) {
  StdGaussian target(2);
  Metric      metric(2, MetricKind::kDiag);
  double      coarse = MaxEnergyError(target, metric, 0.1, 2.0);
  double      fine   = MaxEnergyError(target, metric, 0.05, 2.0);
  EXPECT_LT(coarse, 0.02);
  EXPECT_NEAR(4.0, coarse / fine, 0.5);
}

TEST(Gradient_Leapfrog, InvalidEvaluationPropagates) {
  HalfSpaceInvalid target(2, 0.5);
  Metric           metric(2, MetricKind::kDiag);
  PhasePoint       z = StartPoint(target, {0.4, 0.0}, {10.0, 0.0});
  EXPECT_EQ(EvalStatus::kInvalid, Leapfrog(target, metric, 0.1, z));
  EXPECT_EQ(EvalStatus::kInvalid, z.status_);
}

}  // namespace niwa::mcmcs::gradient

#endif  // TESTMODE
