/**
 * @file NUTS.Test.cpp
 * @author Scott Rasmussen (scott.rasmussen@zaita.com)
 * @github https://github.com/Zaita
 * @date 30/11/2026
 * @section LICENSE
 *
 * Copyright Casal2 Project 2024 - https://github.com/Casal2/
 *
 * @section DESCRIPTION
 *
 * Tests for @mcmc type nuts on the TwoSex model: validation, the GradientMCMC
 * chain driver, and the model target density (ModelTargetDensity).
 *
 * Driver tests inject an analytic Gaussian target in the unbounded space
 * through GradientMCMC::set_test_target_factory, so they are fast and the
 * chain mechanics (start point, bound transform, mcmc_fixed, keep, states,
 * reports) are tested on their own. Model target tests either run the real
 * target (gradients by finite differences in this build, where Double is
 * double), or probe it from inside the factory.
 */
#ifdef TESTMODE
#ifndef USE_AUTODIFF

// headers
#include "NUTS.h"

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <boost/algorithm/string/replace.hpp>

#include <cmath>
#include <functional>

#include "../../Estimates/Estimate.h"
#include "../../Estimates/Manager.h"
#include "../../MCMCs/Manager.h"
#include "../../Model/Managers.h"
#include "../../Model/Model.h"
#include "../../ObjectiveFunction/ObjectiveFunction.h"
#include "../../GlobalConfiguration/GlobalConfiguration.h"
#include "../../Utilities/Math.h"
#include "../../Utilities/RandomNumberGenerator.h"
#include "../Gradient/ModelTargetDensity.h"
#include "../../TestResources/TestCases/TwoSexModel.h"
#include "../../TestResources/TestFixtures/BaseThreaded.h"
#include "../Gradient/TestTargets.h"

// namespaces
namespace niwa {

using mcmcs::GradientMCMC;

namespace {
/**
 * The TwoSex estimates, in definition order, with values inside their bounds
 */
const string kEstimateLabels = "catchability[CPUEq].q process[Recruitment].R0 selectivity[FishingSel].a50 selectivity[FishingSel].ato95";
const vector<std::pair<double, double>> kBounds = {{1e-10, 1e-1}, {1e5, 1e10}, {1, 20}, {0.01, 50}};

string MakeMpd(const string& values) {
  return "*mpd\nestimate_values:\n" + kEstimateLabels + "\n" + values
         + "\ncovariance_matrix:\n"
           "1e-8 0 0 0\n"
           "0 1e12 0 0\n"
           "0 0 1 0.5\n"
           "0 0 0.5 1\n"
           "*end";
}

const string kMpdInsideBounds = MakeMpd("0.001 2000000 8 4");

/**
 * The unbounded y for natural values of the four TwoSex estimates
 */
mcmcs::gradient::Vector ToY(const vector<double>& x) {
  mcmcs::gradient::Vector y;
  for (unsigned i = 0; i < x.size(); ++i) y.push_back(utilities::math::scale_logit(x[i], kBounds[i].first, kBounds[i].second));
  return y;
}

/**
 * A Beta additional prior on a50 whose range (2 to 15) is narrower than the a50 bounds (1 to 20)
 */
const string kBetaPriorOnA50 = "@additional_prior a50_beta\ntype beta\nparameter selectivity[FishingSel].a50\nmu 8\nsigma 2\na 2\nb 15\n";

std::unique_ptr<mcmcs::gradient::TargetDensity> MakeGaussian(unsigned n) {
  mcmcs::gradient::Matrix identity(n, mcmcs::gradient::Vector(n, 0.0));
  for (unsigned i = 0; i < n; ++i) identity[i][i] = 1.0;
  return std::make_unique<mcmcs::gradient::testing::GaussianTarget>(mcmcs::gradient::Vector(n, 0.0), identity);
}
}  // namespace

/**
 * @brief Fixture. Runs the TwoSex model with an @mcmc block from an MPD string,
 * so no estimation is needed
 */
class NutsThreadedModel : public testfixtures::BaseThreaded {
public:
  void SetUp() override {
    BaseThreaded::SetUp();
    GradientMCMC::set_test_target_factory(nullptr);
  }
  void TearDown() override {
    GradientMCMC::set_test_target_factory(nullptr);
    BaseThreaded::TearDown();
  }

  /**
   * @brief Inject a standard Gaussian in y, of the dimension of the free estimates
   */
  void UseGaussianTarget() {
    GradientMCMC::set_test_target_factory([](GradientMCMC& mcmc) -> std::unique_ptr<mcmcs::gradient::TargetDensity> { return MakeGaussian(mcmc.free_count()); });
  }

  /**
   * @brief Probe the model target density from inside the chain's setup, where the
   * model is built and the sampling settings are in force. The chain then runs on
   * a Gaussian target
   */
  void ProbeModelTarget(std::function<void(mcmcs::gradient::ModelTargetDensity&, Model&)> probe) {
    probed_ = false;
    GradientMCMC::set_test_target_factory([this, probe](GradientMCMC& mcmc) -> std::unique_ptr<mcmcs::gradient::TargetDensity> {
      std::unique_ptr<mcmcs::gradient::TargetDensity> target       = mcmc.CreateModelTargetDensity();
      auto*                                           model_target = dynamic_cast<mcmcs::gradient::ModelTargetDensity*>(target.get());
      if (model_target) {
        probe(*model_target, *runner_->model());
        probed_ = true;
      }
      return MakeGaussian(mcmc.free_count());
    });
  }

  /**
   * @brief -score + log |dx/dy| for y, computed directly from the model
   */
  double DirectLogDensity(const mcmcs::gradient::Vector& y) {
    auto   model     = runner_->model();
    auto   estimates = model->managers()->estimate()->GetIsEstimated();
    double jacobian  = 0.0;
    for (unsigned i = 0; i < estimates.size(); ++i) {
      estimates[i]->set_value(utilities::math::unscale_logit(y[i], kBounds[i].first, kBounds[i].second));
      jacobian += utilities::math::logit_log_jacobian(y[i], kBounds[i].first, kBounds[i].second);
    }
    model->FullIteration();
    model->objective_function().CalculateScore();
    return -model->objective_function().score() + jacobian;
  }

  bool probed_ = false;

  /**
   * @brief Load TwoSex (optionally modified) and the @mcmc block, then run the MCMC from mpd
   */
  void RunMcmc(const string& mcmc_definition, const string& mpd = kMpdInsideBounds, const string& model_definition = testcases::test_cases_two_sex_model_population) {
    AddConfigurationLine(model_definition, __FILE__, 27);
    AddConfigurationLine(mcmc_definition, __FILE__, 100);
    LoadConfiguration();

    utilities::RunParameters parameters = runner_->run_parameters();
    parameters.estimate_before_mcmc_    = false;
    parameters.mpd_data_                = mpd;
    runner_->set_run_parameters(parameters);
    runner_->GoWithRunMode(RunMode::kMCMC);
  }

  GradientMCMC* mcmc() { return dynamic_cast<GradientMCMC*>(runner_->model()->managers()->mcmc()->active_mcmc()); }
};

/**
 * Validation. Each invalid definition must stop the run
 */
TEST_F(NutsThreadedModel, Validate_RejectsInvalidParameters) {
  vector<string> invalid_lines = {"burn_in 0", "burn_in 100", "burn_in 150", "metric foo", "target_acceptance 1.5", "target_acceptance 0", "max_tree_depth 0"};
  for (const string& line : invalid_lines) {
    SetUp();
    string definition = "@mcmc nuts\ntype nuts\nlength 100\n" + line + (line.substr(0, 7) == "burn_in" ? "" : "\nburn_in 50");
    UseGaussianTarget();
    EXPECT_ANY_THROW(RunMcmc(definition)) << line;
    TearDown();
  }
}

/**
 * A valid definition with defaults runs end to end, and records the
 * initial link plus one link per keep'th iteration, in burn_in then mcmc order
 */
TEST_F(NutsThreadedModel, Chain_LengthStatesAndBounds) {
  UseGaussianTarget();
  ASSERT_NO_THROW(RunMcmc("@mcmc nuts\ntype nuts\nlength 300\nburn_in 100\nkeep 10"));

  auto* nuts = mcmc();
  ASSERT_NE(nullptr, nuts);
  auto& chain = nuts->chain();
  ASSERT_EQ(31u, chain.size());  // the start point, then iterations 10, 20, ..., 300

  EXPECT_EQ(PARAM_INITIALISATION, chain[0].mcmc_state_);
  EXPECT_EQ(1u, chain[0].iteration_);
  for (unsigned k = 1; k < chain.size(); ++k) {
    EXPECT_EQ(k * 10, chain[k].iteration_);
    // iterations 2..100 are warmup (burn_in 100 counted from iteration 2)
    EXPECT_EQ(chain[k].iteration_ <= 100 ? PARAM_BURN_IN : PARAM_MCMC, chain[k].mcmc_state_) << "iteration " << chain[k].iteration_;
    ASSERT_EQ(4u, chain[k].values_.size());
    for (unsigned i = 0; i < 4; ++i) {
      EXPECT_GE(chain[k].values_[i], kBounds[i].first);
      EXPECT_LE(chain[k].values_[i], kBounds[i].second);
    }
    EXPECT_GT(chain[k].step_size_, 0.0);
    EXPECT_GE(chain[k].acceptance_rate_, 0.0);
    EXPECT_LE(chain[k].acceptance_rate_, 1.0);
  }
  EXPECT_EQ(0.0, chain[10].acceptance_rate_since_adapt_);  // iteration 100, still warmup
  EXPECT_GT(chain[30].acceptance_rate_since_adapt_, 0.5);

  // The start link is the MPD
  EXPECT_DOUBLE_EQ(0.001, chain[0].values_[0]);
  EXPECT_DOUBLE_EQ(8.0, chain[0].values_[2]);

  // A Gaussian target: no divergences once adapted (early warmup may diverge, as the
  // starting metric comes from the MPD covariance, not this target), and the chain moves
  EXPECT_EQ(0u, nuts->sampling_divergences());
  EXPECT_NE(chain[0].values_[2], chain.back().values_[2]);
}

/**
 * The same seed gives the same chain
 */
TEST_F(NutsThreadedModel, Chain_SameSeedSameChain) {
  string definition = "@mcmc nuts\ntype nuts\nlength 60\nburn_in 30\nmetric diag";
  UseGaussianTarget();
  ASSERT_NO_THROW(RunMcmc(definition));
  vector<mcmc::ChainLink> first = mcmc()->chain();

  TearDown();
  SetUp();
  UseGaussianTarget();
  ASSERT_NO_THROW(RunMcmc(definition));
  vector<mcmc::ChainLink> second = mcmc()->chain();

  ASSERT_EQ(60u, first.size());
  ASSERT_EQ(first.size(), second.size());
  for (unsigned k = 0; k < first.size(); ++k) {
    EXPECT_EQ(first[k].values_, second[k].values_) << "link " << k;
    EXPECT_EQ(first[k].step_size_, second[k].step_size_) << "link " << k;
  }
}

/**
 * An mcmc_fixed estimate is not sampled: it holds its MPD value, and the target has one dimension fewer
 */
TEST_F(NutsThreadedModel, Chain_McmcFixedEstimateHoldsItsValue) {
  string model_definition = testcases::test_cases_two_sex_model_population;
  string a50_block        = "parameter selectivity[FishingSel].a50\nlower_bound 1\nupper_bound 20\n";
  ASSERT_NE(string::npos, model_definition.find(a50_block));
  boost::replace_first(model_definition, a50_block, a50_block + "mcmc_fixed true\n");

  unsigned target_dimension = 0;
  GradientMCMC::set_test_target_factory([&target_dimension](GradientMCMC& mcmc) -> std::unique_ptr<mcmcs::gradient::TargetDensity> {
    target_dimension = mcmc.free_count();
    mcmcs::gradient::Matrix identity(target_dimension, mcmcs::gradient::Vector(target_dimension, 0.0));
    for (unsigned i = 0; i < target_dimension; ++i) identity[i][i] = 1.0;
    return std::make_unique<mcmcs::gradient::testing::GaussianTarget>(mcmcs::gradient::Vector(target_dimension, 0.0), identity);
  });
  ASSERT_NO_THROW(RunMcmc("@mcmc nuts\ntype nuts\nlength 50\nburn_in 25", kMpdInsideBounds, model_definition));

  EXPECT_EQ(3u, target_dimension);
  for (auto& link : mcmc()->chain()) EXPECT_DOUBLE_EQ(8.0, link.values_[2]);
  EXPECT_NE(mcmc()->chain()[0].values_[3], mcmc()->chain().back().values_[3]);
}

/**
 * A free estimate at a bound has an infinite unbounded value, so the chain cannot start
 */
TEST_F(NutsThreadedModel, Start_AtBoundIsFatal) {
  UseGaussianTarget();
  EXPECT_ANY_THROW(RunMcmc("@mcmc nuts\ntype nuts\nlength 50\nburn_in 25", MakeMpd("0.001 2000000 20 4")));
}

/**
 * The model target: log p(y) is -score at x(y) plus the log-Jacobian of the bound transform,
 * and the components are those of the objective function
 */
TEST_F(NutsThreadedModel, ModelTarget_MatchesObjectiveAndJacobian) {
  mcmcs::gradient::Vector y = ToY({0.002, 3000000, 6, 5});
  double                  log_density = 0.0, score = 0.0, likelihood = 0.0, prior = 0.0;
  ProbeModelTarget([&](mcmcs::gradient::ModelTargetDensity& target, Model& model) {
    EXPECT_EQ(4u, target.dimension());
    auto evaluation = target.Evaluate(y);
    ASSERT_EQ(mcmcs::gradient::EvalStatus::kValid, evaluation.status_);
    ASSERT_EQ(4u, evaluation.gradient_.size());
    log_density = evaluation.log_density_;
    score       = evaluation.components_.score_;
    likelihood  = evaluation.components_.likelihood_;
    prior       = evaluation.components_.prior_;
    EXPECT_TRUE(model.gradient_sampling());
    EXPECT_TRUE(model.tolerate_invalid_evaluations());
  });
  ASSERT_NO_THROW(RunMcmc("@mcmc nuts\ntype nuts\nlength 3\nburn_in 1\ncheck_gradient false"));
  ASSERT_TRUE(probed_);

  EXPECT_DOUBLE_EQ(DirectLogDensity(y), log_density);
  EXPECT_DOUBLE_EQ(runner_->model()->objective_function().score(), score);
  EXPECT_DOUBLE_EQ(runner_->model()->objective_function().likelihoods(), likelihood);
  EXPECT_DOUBLE_EQ(runner_->model()->objective_function().priors(), prior);
  EXPECT_NE(0.0, likelihood);

  // The sampling settings end with the chain
  EXPECT_FALSE(runner_->model()->gradient_sampling());
  EXPECT_FALSE(runner_->model()->tolerate_invalid_evaluations());
}

/**
 * log p and its gradient at a point are identical (bitwise) after the model is run elsewhere
 */
TEST_F(NutsThreadedModel, ModelTarget_DeterministicAfterExcursion) {
  ProbeModelTarget([&](mcmcs::gradient::ModelTargetDensity& target, Model&) {
    mcmcs::gradient::Vector y0  = ToY({0.001, 2000000, 8, 4});
    auto                    e0  = target.Evaluate(y0);
    auto                    far = target.Evaluate(ToY({0.05, 9e9, 2, 40}));
    auto                    e1  = target.Evaluate(y0);
    ASSERT_EQ(mcmcs::gradient::EvalStatus::kValid, e0.status_);
    EXPECT_EQ(mcmcs::gradient::EvalStatus::kValid, far.status_);
    EXPECT_NE(e0.log_density_, far.log_density_);
    EXPECT_EQ(e0.log_density_, e1.log_density_);
    EXPECT_EQ(e0.gradient_, e1.gradient_);
  });
  ASSERT_NO_THROW(RunMcmc("@mcmc nuts\ntype nuts\nlength 3\nburn_in 1\ncheck_gradient false"));
  ASSERT_TRUE(probed_);
}

/**
 * A point the model cannot evaluate (a50 outside the range of its Beta additional prior)
 * is returned invalid with a reason, not a fatal error, while sampling. The density
 * afterwards is unchanged (bitwise), so an invalid evaluation leaves no trace in the
 * model. Without the sampler's tolerance the same point is still fatal
 */
TEST_F(NutsThreadedModel, ModelTarget_InvalidPointIsFlaggedNotFatal) {
  ProbeModelTarget([&](mcmcs::gradient::ModelTargetDensity& target, Model& model) {
    mcmcs::gradient::Vector y0 = ToY({0.001, 2000000, 8, 4});
    auto                    e0 = target.Evaluate(y0);
    ASSERT_EQ(mcmcs::gradient::EvalStatus::kValid, e0.status_);

    mcmcs::gradient::Vector bad = ToY({0.001, 2000000, 18, 4});
    auto                    e1  = target.Evaluate(bad);
    EXPECT_EQ(mcmcs::gradient::EvalStatus::kInvalid, e1.status_);
    EXPECT_NE(string::npos, target.last_invalid_reason().find("a50_beta")) << target.last_invalid_reason();
    EXPECT_TRUE(model.evaluation_invalid());
    ASSERT_EQ(1u, target.invalid_counts().size());

    auto e2 = target.Evaluate(y0);
    ASSERT_EQ(mcmcs::gradient::EvalStatus::kValid, e2.status_);
    EXPECT_EQ("", target.last_invalid_reason());
    EXPECT_FALSE(model.evaluation_invalid());
    EXPECT_EQ(e0.log_density_, e2.log_density_);
    EXPECT_EQ(e0.gradient_, e2.gradient_);

    // Beyond |y| = 36 the point is invalid without running the model
    mcmcs::gradient::Vector edge = y0;
    edge[2]                      = 37.0;
    EXPECT_EQ(mcmcs::gradient::EvalStatus::kInvalid, target.Evaluate(edge).status_);
    EXPECT_NE(string::npos, target.last_invalid_reason().find("bound"));

    // Last, as the fatal error stops the model part-way
    model.set_tolerate_invalid_evaluations(false);
    EXPECT_ANY_THROW(target.Evaluate(bad));
    model.set_tolerate_invalid_evaluations(true);
  });
  ASSERT_NO_THROW(RunMcmc("@mcmc nuts\ntype nuts\nlength 3\nburn_in 1\ncheck_gradient false", kMpdInsideBounds,
                          testcases::test_cases_two_sex_model_population + kBetaPriorOnA50));
  ASSERT_TRUE(probed_);
}

/**
 * The model flag: only a gradient sampler tolerates invalid evaluations, and every model run clears the flag
 */
TEST_F(NutsThreadedModel, Model_FlagInvalidEvaluation) {
  UseGaussianTarget();
  ASSERT_NO_THROW(RunMcmc("@mcmc nuts\ntype nuts\nlength 3\nburn_in 1"));
  auto model = runner_->model();

  EXPECT_FALSE(model->FlagInvalidEvaluation("not tolerated"));
  EXPECT_FALSE(model->evaluation_invalid());

  model->set_tolerate_invalid_evaluations(true);
  EXPECT_TRUE(model->FlagInvalidEvaluation("first"));
  EXPECT_TRUE(model->FlagInvalidEvaluation("second"));
  EXPECT_TRUE(model->evaluation_invalid());
  EXPECT_EQ("first", model->invalid_evaluation_reason());

  model->FullIteration();
  EXPECT_FALSE(model->evaluation_invalid());
  EXPECT_EQ("", model->invalid_evaluation_reason());
  model->set_tolerate_invalid_evaluations(false);
}

/**
 * A chain on the real model target. Each link's objective function components are those
 * of the model at the link's values, and the start-of-chain checks pass
 */
TEST_F(NutsThreadedModel, Chain_RealModelTarget) {
  ASSERT_NO_THROW(RunMcmc("@mcmc nuts\ntype nuts\nlength 30\nburn_in 15\nmax_tree_depth 4"));
  auto* nuts = mcmc();
  ASSERT_NE(nullptr, nuts);
  EXPECT_EQ(0u, nuts->gradient_check_flags());

  auto chain = nuts->chain();
  ASSERT_EQ(30u, chain.size());
  for (auto& link : chain) {
    for (unsigned i = 0; i < 4; ++i) {
      EXPECT_GT(link.values_[i], kBounds[i].first);
      EXPECT_LT(link.values_[i], kBounds[i].second);
    }
    EXPECT_TRUE(std::isfinite(link.score_));
  }
  EXPECT_NE(chain[0].values_[2], chain.back().values_[2]);

  // Re-run the model at the last link's values
  auto model     = runner_->model();
  auto estimates = model->managers()->estimate()->GetIsEstimated();
  for (unsigned i = 0; i < estimates.size(); ++i) estimates[i]->set_value(chain.back().values_[i]);
  model->FullIteration();
  model->objective_function().CalculateScore();
  EXPECT_NEAR(model->objective_function().score(), chain.back().score_, 1e-8 * std::fabs(chain.back().score_));
  EXPECT_NEAR(model->objective_function().likelihoods(), chain.back().likelihood_, 1e-8 * std::fabs(chain.back().likelihood_));
}

/**
 * A random time-varying parameter makes the density random, so the model is rejected
 */
TEST_F(NutsThreadedModel, Build_RandomTimeVaryingIsRejected) {
  string time_varying = "@time_varying random_draw\ntype random_draw\nparameter selectivity[Maturation].a50\nyears 1994 1995 1996\nmean 5.0\nsigma 1.0\n"
                        "lower_bound 1\nupper_bound 8\ndistribution normal\n";
  UseGaussianTarget();
  EXPECT_ANY_THROW(RunMcmc("@mcmc nuts\ntype nuts\nlength 3\nburn_in 1", kMpdInsideBounds, testcases::test_cases_two_sex_model_population + time_varying));
}

/**
 * A biomass_index derived quantity draws a random number on each model run (default
 * distribution lognormal), but not while a gradient sampler samples, so the
 * determinism check passes and the chain runs
 */
TEST_F(NutsThreadedModel, Chain_BiomassIndexMakesNoDrawWhileSampling) {
  string biomass_index = "@derived_quantity biomass_index\ntype biomass_index\ntime_step step_one\ncategories *\n"
                         "selectivities One One One One\ntime_step_proportion 0.5\n";
  ASSERT_NO_THROW(RunMcmc("@mcmc nuts\ntype nuts\nlength 4\nburn_in 2\nmax_tree_depth 3", kMpdInsideBounds,
                          testcases::test_cases_two_sex_model_population + biomass_index));
  EXPECT_EQ(4u, mcmc()->chain().size());

  // The chain reseeds the random number generator and (with start 0) draws nothing from it,
  // so its next value is the first after a reseed: the biomass index made no draw
  auto&    rng  = utilities::RandomNumberGenerator::Instance();
  unsigned seed = runner_->model()->global_configuration().random_seed();
  double   next = rng.uniform();
  rng.Reset(seed);
  double first = rng.uniform();
  EXPECT_EQ(first, next);

  // Outside sampling, a model run draws
  rng.Reset(seed);
  runner_->model()->FullIteration();
  EXPECT_NE(first, rng.uniform());
}

/**
 * The configuration loader reports the @mcmc type, so the front end can load the library it needs
 */
TEST_F(NutsThreadedModel, Loader_FindsMcmcType) {
  AddConfigurationLine(testcases::test_cases_two_sex_model_population, __FILE__, 27);
  AddConfigurationLine("@mcmc nuts\ntype NUTS\nlength 50\nburn_in 25", __FILE__, 100);
  LoadConfiguration();
  ASSERT_TRUE(runner_->config_loader().LoadFromDiskToMemory(runner_->global_configuration()));
  EXPECT_EQ(PARAM_NUTS, runner_->config_loader().mcmc_type());

  TearDown();
  SetUp();
  AddConfigurationLine(testcases::test_cases_two_sex_model_population, __FILE__, 27);
  AddConfigurationLine("@mcmc chain\nlength 50", __FILE__, 100);
  LoadConfiguration();
  ASSERT_TRUE(runner_->config_loader().LoadFromDiskToMemory(runner_->global_configuration()));
  EXPECT_EQ(PARAM_RANDOMWALK, runner_->config_loader().mcmc_type());

  TearDown();
  SetUp();
  AddConfigurationLine(testcases::test_cases_two_sex_model_population, __FILE__, 27);
  LoadConfiguration();
  ASSERT_TRUE(runner_->config_loader().LoadFromDiskToMemory(runner_->global_configuration()));
  EXPECT_EQ("", runner_->config_loader().mcmc_type());
}

}  // namespace niwa
#endif  // USE_AUTODIFF
#endif  // TESTMODE
