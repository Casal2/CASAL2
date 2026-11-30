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
 * Tests for @mcmc type nuts: validation, and the GradientMCMC chain driver on
 * the TwoSex model. The model target density arrives in Phase 4 of the NUTS
 * plan, so these tests inject an analytic Gaussian target in the unbounded
 * space through GradientMCMC::set_test_target_factory. The chain mechanics
 * (start point, bound transform, mcmc_fixed, keep, states, reports) are real.
 */
#ifdef TESTMODE
#ifndef USE_AUTODIFF

// headers
#include "NUTS.h"

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <boost/algorithm/string/replace.hpp>

#include "../../MCMCs/Manager.h"
#include "../../Model/Managers.h"
#include "../../Model/Model.h"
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
    GradientMCMC::set_test_target_factory([](GradientMCMC& mcmc) -> std::unique_ptr<mcmcs::gradient::TargetDensity> {
      unsigned n = mcmc.free_count();
      mcmcs::gradient::Matrix identity(n, mcmcs::gradient::Vector(n, 0.0));
      for (unsigned i = 0; i < n; ++i) identity[i][i] = 1.0;
      return std::make_unique<mcmcs::gradient::testing::GaussianTarget>(mcmcs::gradient::Vector(n, 0.0), identity);
    });
  }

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
 * Without a target density (the model target is Phase 4) the run stops with a clear error
 */
TEST_F(NutsThreadedModel, NoTargetDensityIsFatal) {
  EXPECT_ANY_THROW(RunMcmc("@mcmc nuts\ntype nuts\nlength 50\nburn_in 25"));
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
