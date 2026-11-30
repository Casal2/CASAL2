/**
 * @file Sampler.Test.cpp
 * @author Scott Rasmussen (scott.rasmussen@zaita.com)
 * @github https://github.com/Zaita
 * @date 27/11/2026
 * @section LICENSE
 *
 * Copyright Casal2 Project 2024 - https://github.com/Casal2/
 *
 * End-to-end tests of warmup and sampling on analytic targets, with both
 * transitions and both metrics, at fixed seeds
 */
#ifdef TESTMODE

// headers
#include "Sampler.h"

#include <gtest/gtest.h>

#include <cmath>
#include <memory>

#include "NutsTransition.h"
#include "StaticHmcTransition.h"
#include "TestTargets.h"

// namespaces
namespace niwa::mcmcs::gradient {

using testing::BatchMeansSe;
using testing::Covariance2;
using testing::GaussianTarget;
using testing::SampleCovariance;
using testing::SampleMean;
using testing::StdGaussian;

namespace {

enum class Algorithm { kNuts, kStaticHmc };

struct Case {
  Algorithm  algorithm_;
  MetricKind metric_;
};

std::string Name(const Case& c) {
  return std::string(c.algorithm_ == Algorithm::kNuts ? "nuts" : "static_hmc") + (c.metric_ == MetricKind::kDense ? "/dense" : "/diag");
}

std::unique_ptr<Transition> MakeTransition(Algorithm algorithm) {
  if (algorithm == Algorithm::kNuts)
    return std::make_unique<NutsTransition>(10);
  return std::make_unique<StaticHmcTransition>(10);
}

const std::vector<Case> kCases = {
    {Algorithm::kNuts, MetricKind::kDense},
    {Algorithm::kNuts, MetricKind::kDiag},
    {Algorithm::kStaticHmc, MetricKind::kDense},
    {Algorithm::kStaticHmc, MetricKind::kDiag},
};

/**
 * Check mean within 5 Monte Carlo SE and covariance within a relative tolerance of the truth.
 *
 * The batch-means SE uses 25 batches, so (mean - truth) / SE is roughly t with 24 df; 5 SE keeps the
 * false-failure rate near 1e-4 per comparison. Over 300 seeds the sampler showed no bias and the
 * batch SE matched the across-seed spread of the means
 *
 * Tolerances are set from a 200-seed study on the correlated target with 4000 draws: the sample
 * variance has a relative SD of about 3% (NUTS, dense) to 5% (diag). 20% is over 4 SD, which keeps
 * the roughly 100 comparisons per test robust to the seed, and still catches a wrong target or a
 * missing Jacobian-scale error
 */
constexpr double kCovTolerance = 0.2;
void             ExpectRecovers(const ChainResult& result, const Vector& mean, const Matrix& sigma, double cov_tolerance, const std::string& name) {
  ASSERT_TRUE(result.initialised_) << name;
  Vector sample_mean = SampleMean(result.draws_);
  Matrix sample_cov  = SampleCovariance(result.draws_);
  for (size_t i = 0; i < mean.size(); ++i) {
    double se = BatchMeansSe(result.draws_, i);
    EXPECT_NEAR(mean[i], sample_mean[i], 5.0 * se + 1e-3) << name << " mean " << i;
    for (size_t j = 0; j < mean.size(); ++j) {
      double scale = std::sqrt(sigma[i][i] * sigma[j][j]);
      EXPECT_NEAR(sigma[i][j], sample_cov[i][j], cov_tolerance * scale) << name << " cov " << i << "," << j;
    }
  }
}

double MeanAcceptStat(const ChainResult& result) {
  double sum = 0.0;
  for (const auto& info : result.infos_) sum += info.accept_stat_;
  return sum / static_cast<double>(result.infos_.size());
}

/**
 * The final step size is exp(x_bar), the dual averaging average, which is smaller than the
 * adapting iterates. Sampling acceptance therefore sits above the target, as it does in Stan
 */
void ExpectSamplingAcceptance(const ChainResult& result, const std::string& name) {
  double accept = MeanAcceptStat(result);
  EXPECT_GT(accept, 0.75) << name;
  EXPECT_LT(accept, 0.98) << name;
}

}  // namespace

/**
 * While the step size adapts, dual averaging holds the mean acceptance statistic at the target.
 * The last metric update for 1000 warmup iterations is after iteration 449
 */
TEST(Gradient_Sampler, DualAveragingMeetsTargetDuringWarmup) {
  for (double target_accept : {0.65, 0.8, 0.9}) {
    for (const Case& c : kCases) {
      StdGaussian         target(5);
      auto                transition = MakeTransition(c.algorithm_);
      Mt19937RandomSource rng(31);
      SamplerSettings     settings;
      settings.metric_kind_   = c.metric_;
      settings.target_accept_ = target_accept;
      Sampler sampler(target, *transition, rng, settings);
      ASSERT_TRUE(sampler.Initialise(Vector(5, 1.0)));
      double   sum   = 0.0;
      unsigned count = 0;
      while (sampler.in_warmup()) {
        unsigned       iteration = sampler.iteration();
        TransitionInfo info      = sampler.Iterate();
        if (iteration >= 550) {
          sum += info.accept_stat_;
          ++count;
        }
      }
      EXPECT_NEAR(target_accept, sum / count, 0.05) << Name(c) << " target " << target_accept;
    }
  }
}

TEST(Gradient_Sampler, StandardGaussian5D) {
  for (const Case& c : kCases) {
    StdGaussian         target(5);
    auto                transition = MakeTransition(c.algorithm_);
    Mt19937RandomSource rng(2026);
    SamplerSettings     settings;
    settings.num_warmup_  = 1000;
    settings.metric_kind_ = c.metric_;

    ChainResult result = RunChain(target, *transition, rng, settings, {2.0, -2.0, 1.0, 0.0, 3.0}, 4000);
    ExpectRecovers(result, Vector(5, 0.0), Identity(5), kCovTolerance, Name(c));
    ExpectSamplingAcceptance(result, Name(c));
  }
}

/**
 * Strong correlation and a 10x scale difference: only a dense metric removes both
 */
TEST(Gradient_Sampler, CorrelatedGaussian2D) {
  const Vector mean  = {1.0, -5.0};
  const Matrix sigma = Covariance2(1.0, 10.0, 0.9);
  for (const Case& c : kCases) {
    GaussianTarget      target(mean, sigma);
    auto                transition = MakeTransition(c.algorithm_);
    Mt19937RandomSource rng(77);
    SamplerSettings     settings;
    settings.num_warmup_  = 1000;
    settings.metric_kind_ = c.metric_;

    ChainResult result = RunChain(target, *transition, rng, settings, {0.0, 0.0}, 4000);
    ExpectRecovers(result, mean, sigma, kCovTolerance, Name(c));
    ExpectSamplingAcceptance(result, Name(c));

    // The adapted metric approximates the posterior covariance (diagonal only for kDiag). It is estimated
    // from the 500 autocorrelated draws of the last warmup window: over 200 seeds its relative SD is about
    // 10% (dense) and 15% (diag), so allow 4 SD. The exact estimate is tested on iid draws in Adapter tests
    double metric_tolerance = c.metric_ == MetricKind::kDense ? 0.4 : 0.6;
    for (size_t i = 0; i < 2; ++i) {
      for (size_t j = 0; j < 2; ++j) {
        if (c.metric_ == MetricKind::kDiag && i != j) {
          EXPECT_EQ(0.0, result.inverse_mass_[i][j]) << Name(c);
          continue;
        }
        EXPECT_NEAR(sigma[i][j], result.inverse_mass_[i][j], metric_tolerance * std::sqrt(sigma[i][i] * sigma[j][j])) << Name(c) << " metric " << i << "," << j;
      }
    }
  }
}

/**
 * Dense adaptation makes the correlated target easy for NUTS: short trees and no divergences
 */
TEST(Gradient_Sampler, DenseMetricShortensTrees) {
  const Matrix sigma      = Covariance2(1.0, 10.0, 0.9);
  auto         mean_depth = [&](MetricKind kind) {
    GaussianTarget      target({0.0, 0.0}, sigma);
    NutsTransition      nuts(10);
    Mt19937RandomSource rng(5);
    SamplerSettings     settings;
    settings.metric_kind_ = kind;
    ChainResult result    = RunChain(target, nuts, rng, settings, {0.5, 0.5}, 1000);
    double      depth     = 0.0;
    unsigned    divergent = 0;
    for (const auto& info : result.infos_) {
      depth += info.tree_depth_;
      divergent += info.divergent_ ? 1 : 0;
    }
    EXPECT_EQ(0u, divergent);
    return depth / result.infos_.size();
  };
  double dense = mean_depth(MetricKind::kDense);
  double diag  = mean_depth(MetricKind::kDiag);
  EXPECT_LT(dense, 3.0);
  EXPECT_LT(dense, diag);
}

TEST(Gradient_Sampler, StartingMetricAndInvalidStart) {
  testing::HalfSpaceInvalid target(2, 0.0);
  NutsTransition            nuts(10);
  Mt19937RandomSource       rng(1);
  Sampler                   sampler(target, nuts, rng, SamplerSettings());
  EXPECT_FALSE(sampler.Initialise({1.0, 0.0}));  // past the wall
  EXPECT_FALSE(sampler.Initialise({-1.0}));      // wrong dimension
  EXPECT_TRUE(sampler.SetInitialCovariance(Covariance2(2.0, 1.0, 0.3)));
  EXPECT_DOUBLE_EQ(4.0, sampler.metric().inverse_mass()[0][0]);
  EXPECT_TRUE(sampler.Initialise({-1.0, 0.0}));
  EXPECT_TRUE(sampler.in_warmup());
  EXPECT_GT(sampler.step_size(), 0.0);
}

TEST(Gradient_Sampler, StepSizeFixedAfterWarmup) {
  StdGaussian         target(2);
  NutsTransition      nuts(10);
  Mt19937RandomSource rng(9);
  SamplerSettings     settings;
  settings.num_warmup_ = 200;
  Sampler sampler(target, nuts, rng, settings);
  ASSERT_TRUE(sampler.Initialise({0.0, 0.0}));
  while (sampler.in_warmup()) sampler.Iterate();
  EXPECT_EQ(200u, sampler.iteration());
  EXPECT_EQ(std::vector<unsigned>({99, 149}), sampler.adapter().schedule().window_ends());
  EXPECT_EQ(2u, sampler.adapter().metric_updates());
  double eps = sampler.step_size();
  for (int i = 0; i < 50; ++i) sampler.Iterate();
  EXPECT_EQ(eps, sampler.step_size());
}

}  // namespace niwa::mcmcs::gradient

#endif  // TESTMODE
