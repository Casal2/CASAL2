/**
 * @file NutsTransition.Test.cpp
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
#include "NutsTransition.h"

#include <gtest/gtest.h>

#include <cmath>

#include "TestTargets.h"

// namespaces
namespace niwa::mcmcs::gradient {

using testing::HalfSpaceInvalid;
using testing::StdGaussian;

namespace {
PhasePoint Start(TargetDensity& target, const Vector& y) {
  PhasePoint z;
  z.y_ = y;
  z.p_.assign(y.size(), 0.0);
  EvaluateAt(target, z);
  return z;
}
}  // namespace

/**
 * A tiny step never turns around, so the tree grows to the maximum depth: 1 + 2 + 4 leapfrog steps
 */
TEST(Gradient_Nuts, TinyStepReachesMaxDepth) {
  StdGaussian         target(2);
  Metric              metric(2, MetricKind::kDiag);
  Mt19937RandomSource rng(11);
  NutsTransition      nuts(3);
  for (int i = 0; i < 10; ++i) {
    PhasePoint     z    = Start(target, {1.0, 1.0});
    TransitionInfo info = nuts.Step(z, 1e-4, target, metric, rng);
    EXPECT_EQ(3u, info.tree_depth_);
    EXPECT_EQ(7u, info.leapfrog_steps_);
    EXPECT_FALSE(info.divergent_);
    EXPECT_NEAR(1.0, info.accept_stat_, 1e-6);
  }
}

/**
 * On a 1D standard normal the trajectory is a circle of period 2 pi. With step 0.2 it
 * turns around well before 2^10 steps
 */
TEST(Gradient_Nuts, StopsOnUTurn) {
  StdGaussian         target(1);
  Metric              metric(1, MetricKind::kDiag);
  Mt19937RandomSource rng(5);
  NutsTransition      nuts(10);
  PhasePoint          z = Start(target, {0.3});
  for (int i = 0; i < 200; ++i) {
    TransitionInfo info = nuts.Step(z, 0.2, target, metric, rng);
    EXPECT_GE(info.tree_depth_, 1u);
    EXPECT_LE(info.tree_depth_, 6u);
    EXPECT_LT(info.leapfrog_steps_, 64u);
    EXPECT_FALSE(info.divergent_);
    EXPECT_GT(info.accept_stat_, 0.9);
  }
}

/**
 * Trial points past the wall cannot be evaluated. They are divergences, and the sample is never one of them
 */
TEST(Gradient_Nuts, InvalidRegionIsDivergentAndNeverSelected) {
  HalfSpaceInvalid    target(2, 0.2);
  Metric              metric(2, MetricKind::kDense);
  Mt19937RandomSource rng(21);
  NutsTransition      nuts(10);
  PhasePoint          z         = Start(target, {0.0, 0.0});
  unsigned            divergent = 0;
  for (int i = 0; i < 500; ++i) {
    TransitionInfo info = nuts.Step(z, 0.5, target, metric, rng);
    if (info.divergent_)
      ++divergent;
    ASSERT_EQ(EvalStatus::kValid, z.status_);
    ASSERT_LE(z.y_[0], 0.2);
    ASSERT_TRUE(std::isfinite(info.energy_));
  }
  EXPECT_GT(divergent, 50u);
}

/**
 * A huge step size blows up the energy, which counts as a divergence
 */
TEST(Gradient_Nuts, EnergyBlowUpIsDivergent) {
  StdGaussian         target(2);
  Metric              metric(2, MetricKind::kDiag);
  Mt19937RandomSource rng(8);
  NutsTransition      nuts(10);
  PhasePoint          z    = Start(target, {0.5, 0.5});
  PhasePoint          z0   = z;
  TransitionInfo      info = nuts.Step(z, 200.0, target, metric, rng);
  EXPECT_TRUE(info.divergent_);
  EXPECT_EQ(0u, info.tree_depth_);
  EXPECT_EQ(1u, info.leapfrog_steps_);
  EXPECT_EQ(z0.y_, z.y_);  // stays put
}

TEST(Gradient_Nuts, SameSeedSameChain) {
  StdGaussian    target(3);
  Metric         metric(3, MetricKind::kDense);
  NutsTransition nuts(10);
  auto           run = [&](unsigned seed) {
    Mt19937RandomSource rng(seed);
    PhasePoint          z = Start(target, {0.1, 0.2, 0.3});
    std::vector<Vector> chain;
    for (int i = 0; i < 100; ++i) {
      nuts.Step(z, 0.7, target, metric, rng);
      chain.push_back(z.y_);
    }
    return chain;
  };
  EXPECT_EQ(run(42), run(42));
  EXPECT_NE(run(42), run(43));
}

/**
 * The selected point carries the score components it was evaluated with
 */
TEST(Gradient_Nuts, SelectedPointCarriesItsComponents) {
  StdGaussian         target(2);
  Metric              metric(2, MetricKind::kDiag);
  Mt19937RandomSource rng(4);
  NutsTransition      nuts(10);
  PhasePoint          z = Start(target, {1.0, 1.0});
  for (int i = 0; i < 50; ++i) {
    nuts.Step(z, 0.6, target, metric, rng);
    double expected = 0.5 * (z.y_[0] * z.y_[0] + z.y_[1] * z.y_[1]);
    EXPECT_DOUBLE_EQ(expected, z.components_.score_);
    EXPECT_DOUBLE_EQ(-expected, z.log_density_);
  }
}

}  // namespace niwa::mcmcs::gradient

#endif  // TESTMODE
