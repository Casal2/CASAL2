/**
 * @file Adaptation.Test.cpp
 * @author Scott Rasmussen (scott.rasmussen@zaita.com)
 * @github https://github.com/Zaita
 * @date 27/11/2026
 * @section LICENSE
 *
 * Copyright Casal2 Project 2024 - https://github.com/Casal2/
 *
 * Unit tests for DualAveraging, WelfordCovariance, WarmupSchedule, Adapter and StepSizeHeuristic
 */
#ifdef TESTMODE

// headers
#include <gtest/gtest.h>

#include <cmath>

#include "Adapter.h"
#include "DualAveraging.h"
#include "StepSizeHeuristic.h"
#include "TestTargets.h"
#include "WarmupSchedule.h"
#include "WelfordCovariance.h"

// namespaces
namespace niwa::mcmcs::gradient {

using testing::SampleCovariance;
using testing::SampleMean;
using testing::StdGaussian;

/**
 * With accept(eps) = exp(-eps), the target 0.8 is met at eps = -log(0.8)
 */
TEST(Gradient_DualAveraging, ConvergesToTargetAcceptance) {
  DualAveraging da(0.8);
  da.Restart(1.0);
  double eps = 1.0;
  for (int i = 0; i < 2000; ++i) eps = da.Learn(std::exp(-eps));
  EXPECT_NEAR(-std::log(0.8), da.FinalStepSize(), 0.02 * -std::log(0.8));
}

TEST(Gradient_DualAveraging, NonFiniteAcceptanceShrinksStepSize) {
  DualAveraging da(0.8);
  da.Restart(1.0);
  double eps = da.Learn(std::nan(""));
  EXPECT_LT(eps, 10.0);  // mu = log(10). A full acceptance would push above it
}

TEST(Gradient_DualAveraging, AcceptanceAboveOneIsCapped) {
  DualAveraging at_one(0.8);
  DualAveraging above_one(0.8);
  at_one.Restart(1.0);
  above_one.Restart(1.0);
  EXPECT_DOUBLE_EQ(at_one.Learn(1.0), above_one.Learn(5.0));
}

TEST(Gradient_WelfordCovariance, MatchesTwoPass) {
  Mt19937RandomSource rng(99);
  std::vector<Vector> draws;
  WelfordCovariance   welford(3);
  for (int i = 0; i < 500; ++i) {
    double a = rng.normal(), b = rng.normal(), c = rng.normal();
    Vector x = {10.0 + a, 2.0 * a + b, -0.5 * b + 3.0 * c};
    draws.push_back(x);
    welford.Add(x);
  }
  Vector mean = SampleMean(draws);
  Matrix cov  = SampleCovariance(draws);
  Matrix w    = welford.Covariance();
  EXPECT_EQ(500u, welford.count());
  for (size_t i = 0; i < 3; ++i) {
    EXPECT_NEAR(mean[i], welford.mean()[i], 1e-12);
    for (size_t j = 0; j < 3; ++j) EXPECT_NEAR(cov[i][j], w[i][j], 1e-12);
  }

  Matrix reg = welford.Regularised();
  for (size_t i = 0; i < 3; ++i) {
    for (size_t j = 0; j < 3; ++j) EXPECT_DOUBLE_EQ((500.0 / 505.0) * w[i][j] + (i == j ? 1e-3 * 5.0 / 505.0 : 0.0), reg[i][j]);
  }

  welford.Reset();
  EXPECT_EQ(0u, welford.count());
  EXPECT_EQ(0.0, welford.Covariance()[0][0]);
}

/**
 * Stan's layout for 1000 warmup iterations: buffer 75, windows 25, 50, 100, 200, 500 (stretched), buffer 50
 */
TEST(Gradient_WarmupSchedule, StanLayoutFor1000) {
  WarmupSchedule schedule(1000);
  EXPECT_TRUE(schedule.adapts_metric());
  EXPECT_EQ(std::vector<unsigned>({99, 149, 249, 449, 949}), schedule.window_ends());
  EXPECT_FALSE(schedule.InMetricWindow(74));
  EXPECT_TRUE(schedule.InMetricWindow(75));
  EXPECT_TRUE(schedule.InMetricWindow(949));
  EXPECT_FALSE(schedule.InMetricWindow(950));
  EXPECT_TRUE(schedule.EndOfMetricWindow(449));
  EXPECT_FALSE(schedule.EndOfMetricWindow(450));
}

TEST(Gradient_WarmupSchedule, ShortWarmupUsesProportionalBuffers) {
  WarmupSchedule schedule(100);
  EXPECT_EQ(15u, schedule.init_buffer());
  EXPECT_EQ(10u, schedule.term_buffer());
  EXPECT_EQ(75u, schedule.base_window());
  EXPECT_EQ(std::vector<unsigned>({89}), schedule.window_ends());

  WarmupSchedule tiny(19);
  EXPECT_FALSE(tiny.adapts_metric());
  EXPECT_TRUE(tiny.window_ends().empty());
  EXPECT_FALSE(tiny.InMetricWindow(10));
}

TEST(Gradient_WarmupSchedule, LastWindowAlwaysMeetsTermBuffer) {
  for (unsigned warmup = 20; warmup < 3000; warmup += 37) {
    WarmupSchedule schedule(warmup);
    ASSERT_FALSE(schedule.window_ends().empty()) << warmup;
    EXPECT_EQ(warmup - schedule.term_buffer() - 1, schedule.window_ends().back()) << warmup;
    for (size_t i = 1; i < schedule.window_ends().size(); ++i) EXPECT_LT(schedule.window_ends()[i - 1], schedule.window_ends()[i]);
  }
}

TEST(Gradient_Adapter, UpdatesMetricAtEachWindowEnd) {
  Adapter             adapter(2, 1000, 0.8);
  Metric              metric(2, MetricKind::kDense);
  Mt19937RandomSource rng(7);
  adapter.Restart(1.0);
  double   eps     = 1.0;
  unsigned updates = 0;
  for (unsigned i = 0; i < 1000; ++i) {
    double a = rng.normal(), b = rng.normal();
    if (adapter.Update(i, 0.8, {3.0 * a, a + 0.5 * b}, metric, eps)) {
      ++updates;
      adapter.Restart(eps);
    }
  }
  EXPECT_EQ(5u, updates);
  EXPECT_EQ(5u, adapter.metric_updates());
  // The last window had 500 draws from covariance {{9, 3}, {3, 1.25}}
  EXPECT_NEAR(9.0, metric.inverse_mass()[0][0], 1.5);
  EXPECT_NEAR(3.0, metric.inverse_mass()[0][1], 0.6);
  EXPECT_NEAR(1.25, metric.inverse_mass()[1][1], 0.25);
}

TEST(Gradient_StepSizeHeuristic, MovesTowardsReasonableScale) {
  StdGaussian         target(3);
  Metric              metric(3, MetricKind::kDiag);
  Mt19937RandomSource rng(3);
  PhasePoint          start;
  start.y_ = {0.5, -0.5, 0.2};
  start.p_.assign(3, 0.0);
  ASSERT_EQ(EvalStatus::kValid, EvaluateAt(target, start));

  double from_small = FindReasonableStepSize(target, metric, start, 1e-4, rng);
  double from_large = FindReasonableStepSize(target, metric, start, 100.0, rng);
  EXPECT_GT(from_small, 0.1);
  EXPECT_LT(from_small, 10.0);
  EXPECT_GT(from_large, 0.1);
  EXPECT_LT(from_large, 10.0);
  EXPECT_GT(FindReasonableStepSize(target, metric, start, -1.0, rng), 0.1);  // bad guess replaced
}

}  // namespace niwa::mcmcs::gradient

#endif  // TESTMODE
