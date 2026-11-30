/**
 * @file Metric.Test.cpp
 * @author Scott Rasmussen (scott.rasmussen@zaita.com)
 * @github https://github.com/Zaita
 * @date 27/11/2026
 * @section LICENSE
 *
 * Copyright Casal2 Project 2024 - https://github.com/Casal2/
 *
 * Unit tests for LinearAlgebra and Metric
 */
#ifdef TESTMODE

// headers
#include "Metric.h"

#include <gtest/gtest.h>

#include <cmath>

#include "TestTargets.h"

// namespaces
namespace niwa::mcmcs::gradient {

using testing::Covariance2;
using testing::InverseSpd;
using testing::SampleCovariance;

namespace {
const Matrix kSigma3 = {{4.0, 1.2, -0.6}, {1.2, 2.0, 0.3}, {-0.6, 0.3, 1.0}};
}

TEST(Gradient_LinearAlgebra, Cholesky_ReproducesMatrix) {
  Matrix l;
  ASSERT_TRUE(Cholesky(kSigma3, l));
  for (size_t i = 0; i < 3; ++i) {
    for (size_t j = 0; j < 3; ++j) {
      EXPECT_EQ(0.0, j > i ? l[i][j] : 0.0);
      double sum = 0.0;
      for (size_t k = 0; k < 3; ++k) sum += l[i][k] * l[j][k];
      EXPECT_NEAR(kSigma3[i][j], sum, 1e-12);
    }
  }
}

TEST(Gradient_LinearAlgebra, Cholesky_RejectsNonPositiveDefinite) {
  Matrix l;
  EXPECT_FALSE(Cholesky({{1.0, 2.0}, {2.0, 1.0}}, l));              // indefinite
  EXPECT_FALSE(Cholesky({{1.0, 0.5}, {0.4, 1.0}}, l));              // not symmetric
  EXPECT_FALSE(Cholesky({{1.0, 0.0}, {0.0, std::nan("")}}, l));     // not finite
  EXPECT_FALSE(Cholesky({{1.0, 0.0, 0.0}, {0.0, 1.0}, {0.0}}, l));  // not square
}

TEST(Gradient_LinearAlgebra, TriangularSolves) {
  Matrix l;
  ASSERT_TRUE(Cholesky(kSigma3, l));
  Vector b = {1.0, -2.0, 0.5};
  Vector x = SolveLower(l, b);
  Vector y = SolveLowerTranspose(l, b);
  for (size_t i = 0; i < 3; ++i) {
    double lx = 0.0, lty = 0.0;
    for (size_t k = 0; k < 3; ++k) {
      lx += l[i][k] * x[k];
      lty += l[k][i] * y[k];
    }
    EXPECT_NEAR(b[i], lx, 1e-12);
    EXPECT_NEAR(b[i], lty, 1e-12);
  }
}

TEST(Gradient_Metric, DefaultsToIdentity) {
  Metric metric(3, MetricKind::kDense);
  Vector p = {1.0, 2.0, 3.0};
  EXPECT_DOUBLE_EQ(7.0, metric.KineticEnergy(p));
  EXPECT_EQ(p, metric.Velocity(p));
}

TEST(Gradient_Metric, KineticEnergy_ClosedForm) {
  Vector p              = {0.5, -1.0, 2.0};
  double expected_dense = 0.0, expected_diag = 0.0;
  for (size_t i = 0; i < 3; ++i) {
    expected_diag += 0.5 * p[i] * kSigma3[i][i] * p[i];
    for (size_t j = 0; j < 3; ++j) expected_dense += 0.5 * p[i] * kSigma3[i][j] * p[j];
  }

  Metric dense(3, MetricKind::kDense);
  ASSERT_TRUE(dense.SetCovariance(kSigma3));
  EXPECT_NEAR(expected_dense, dense.KineticEnergy(p), 1e-14);

  Metric diag(3, MetricKind::kDiag);
  ASSERT_TRUE(diag.SetCovariance(kSigma3));
  EXPECT_NEAR(expected_diag, diag.KineticEnergy(p), 1e-14);
  EXPECT_EQ(0.0, diag.inverse_mass()[0][1]);
}

TEST(Gradient_Metric, SetCovariance_RejectsNonPositiveDefiniteAndKeepsMetric) {
  Metric metric(2, MetricKind::kDense);
  ASSERT_TRUE(metric.SetCovariance(Covariance2(2.0, 1.0, 0.5)));
  Matrix before = metric.inverse_mass();
  EXPECT_FALSE(metric.SetCovariance({{1.0, 2.0}, {2.0, 1.0}}));
  EXPECT_EQ(before, metric.inverse_mass());
  EXPECT_FALSE(metric.SetDiagonal({1.0, 0.0}));
  EXPECT_FALSE(metric.SetDiagonal({1.0}));
  EXPECT_EQ(before, metric.inverse_mass());
}

/**
 * Momentum must be drawn from N(0, Minv^-1)
 */
TEST(Gradient_Metric, SampleMomentum_HasInverseCovariance) {
  for (MetricKind kind : {MetricKind::kDense, MetricKind::kDiag}) {
    Metric metric(3, kind);
    ASSERT_TRUE(metric.SetCovariance(kSigma3));
    Matrix expected = InverseSpd(metric.inverse_mass());

    Mt19937RandomSource rng(1234);
    std::vector<Vector> draws;
    for (unsigned i = 0; i < 20000; ++i) draws.push_back(metric.SampleMomentum(rng));
    Matrix cov = SampleCovariance(draws);
    for (size_t i = 0; i < 3; ++i) {
      for (size_t j = 0; j < 3; ++j) EXPECT_NEAR(expected[i][j], cov[i][j], 0.03 * std::sqrt(expected[i][i] * expected[j][j])) << i << "," << j;
    }
  }
}

}  // namespace niwa::mcmcs::gradient

#endif  // TESTMODE
