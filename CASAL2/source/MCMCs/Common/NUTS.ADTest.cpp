/**
 * @file NUTS.ADTest.cpp
 * @author Scott Rasmussen (scott.rasmussen@zaita.com)
 * @github https://github.com/Zaita
 * @date 01/12/2026
 * @section LICENSE
 *
 * Copyright Casal2 Project 2024 - https://github.com/Casal2/
 *
 * @section DESCRIPTION
 *
 * Auto-diff unit tests ('doBuild test adolc', where Double is adouble) for the
 * model target density of @mcmc type nuts on the TwoSex model, with ADOL-C
 * gradients. The target is probed from inside the chain's setup (through the
 * test hook), where the model is built and the sampling settings are in
 * force; the chain itself then runs on a Gaussian target.
 */
#if defined(TESTMODE) && defined(USE_ADOLC)

// headers
#include <gtest/gtest.h>

#include <cmath>
#include <functional>

#include "../../MCMCs/Manager.h"
#include "../../Model/Managers.h"
#include "../../Model/Model.h"
#include "../../TestResources/TestCases/TwoSexModel.h"
#include "../../TestResources/TestFixtures/BaseThreaded.h"
#include "../../Utilities/Math.h"
#include "../Gradient/ModelTargetDensity.h"
#include "../Gradient/RandomSource.h"
#include "../Gradient/TestTargets.h"
#include "NUTS.h"

// namespaces
namespace niwa {

using mcmcs::GradientMCMC;
using mcmcs::gradient::EvalStatus;
using mcmcs::gradient::ModelTargetDensity;
using mcmcs::gradient::Vector;

namespace {
const string kEstimateLabels = "catchability[CPUEq].q process[Recruitment].R0 selectivity[FishingSel].a50 selectivity[FishingSel].ato95";
const vector<std::pair<double, double>> kBounds = {{1e-10, 1e-1}, {1e5, 1e10}, {1, 20}, {0.01, 50}};
const string kMpd = "*mpd\nestimate_values:\n" + kEstimateLabels + "\n0.001 2000000 8 4\ncovariance_matrix:\n1e-8 0 0 0\n0 1e12 0 0\n0 0 1 0.5\n0 0 0.5 1\n*end";
const string kBetaPriorOnA50 = "@additional_prior a50_beta\ntype beta\nparameter selectivity[FishingSel].a50\nmu 8\nsigma 2\na 2\nb 15\n";

Vector ToY(const vector<double>& x) {
  Vector y;
  for (unsigned i = 0; i < x.size(); ++i) y.push_back(utilities::math::scale_logit(x[i], kBounds[i].first, kBounds[i].second));
  return y;
}
}  // namespace

/**
 * @brief Fixture
 */
class NutsAdolcModel : public testfixtures::BaseThreaded {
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
   * @brief Run probe on the ADOL-C model target, inside a short chain on TwoSex (plus extra configuration)
   */
  void Probe(std::function<void(ModelTargetDensity&, Model&)> probe, const string& extra = "") {
    bool probed = false;
    GradientMCMC::set_test_target_factory([&](GradientMCMC& mcmc) -> std::unique_ptr<mcmcs::gradient::TargetDensity> {
      std::unique_ptr<mcmcs::gradient::TargetDensity> target       = mcmc.CreateModelTargetDensity();
      auto*                                           model_target = dynamic_cast<ModelTargetDensity*>(target.get());
      EXPECT_NE(nullptr, model_target);
      if (model_target) {
        probe(*model_target, *runner_->model());
        probed = true;
      }
      unsigned                n = mcmc.free_count();
      mcmcs::gradient::Matrix identity(n, Vector(n, 0.0));
      for (unsigned i = 0; i < n; ++i) identity[i][i] = 1.0;
      return std::make_unique<mcmcs::gradient::testing::GaussianTarget>(Vector(n, 0.0), identity);
    });

    AddConfigurationLine(testcases::test_cases_two_sex_model_population + extra, __FILE__, 27);
    AddConfigurationLine("@mcmc nuts\ntype nuts\nlength 3\nburn_in 1\ncheck_gradient false", __FILE__, 100);
    LoadConfiguration();
    utilities::RunParameters parameters = runner_->run_parameters();
    parameters.estimate_before_mcmc_    = false;
    parameters.mpd_data_                = kMpd;
    runner_->set_run_parameters(parameters);
    ASSERT_NO_THROW(runner_->GoWithRunMode(RunMode::kMCMC));
    ASSERT_TRUE(probed);
  }

  /**
   * @brief Central difference of log p, the better of two step sizes against the AD value
   */
  static double CentralDifference(ModelTargetDensity& target, const Vector& y, unsigned k, double ad) {
    double best = std::nan(""), best_error = INFINITY;
    for (double relative_step : {1e-4, 1e-6}) {
      double h     = relative_step * std::fmax(1.0, std::fabs(y[k]));
      Vector point = y;
      point[k]     = y[k] + h;
      double plus  = target.Evaluate(point).log_density_;
      point[k]     = y[k] - h;
      double minus = target.Evaluate(point).log_density_;
      double fd    = (plus - minus) / (2.0 * h);
      if (std::fabs(fd - ad) < best_error) {
        best_error = std::fabs(fd - ad);
        best       = fd;
      }
    }
    return best;
  }
};

/**
 * The ADOL-C gradient of the model target agrees with a central difference, per parameter
 */
TEST_F(NutsAdolcModel, GradientMatchesFiniteDifference) {
  Probe([](ModelTargetDensity& target, Model&) {
    for (const Vector& y : {ToY({0.001, 2000000, 8, 4}), ToY({0.002, 3000000, 6, 5})}) {
      auto evaluation = target.Evaluate(y);
      ASSERT_EQ(EvalStatus::kValid, evaluation.status_);
      ASSERT_EQ(4u, evaluation.gradient_.size());
      for (unsigned k = 0; k < 4; ++k) {
        double ad = evaluation.gradient_[k];
        double fd = CentralDifference(target, y, k, ad);
        EXPECT_LE(std::fabs(ad - fd) / std::fmax(1.0, std::fabs(ad)), 1e-4) << "parameter " << k << " ad " << ad << " fd " << fd;
      }
    }
  });
}

/**
 * log p and its gradient are identical (bitwise) after an excursion and after an invalid
 * evaluation (a50 outside its Beta additional prior's range)
 */
TEST_F(NutsAdolcModel, DeterministicAfterExcursionAndInvalidPoint) {
  Probe(
      [](ModelTargetDensity& target, Model& model) {
        Vector y0 = ToY({0.001, 2000000, 8, 4});
        auto   e0 = target.Evaluate(y0);
        ASSERT_EQ(EvalStatus::kValid, e0.status_);

        EXPECT_EQ(EvalStatus::kValid, target.Evaluate(ToY({0.05, 9e9, 3, 40})).status_);
        auto e1 = target.Evaluate(y0);
        EXPECT_EQ(e0.log_density_, e1.log_density_);
        EXPECT_EQ(e0.gradient_, e1.gradient_);

        EXPECT_EQ(EvalStatus::kInvalid, target.Evaluate(ToY({0.001, 2000000, 18, 4})).status_);
        EXPECT_NE(string::npos, target.last_invalid_reason().find("a50_beta"));
        auto e2 = target.Evaluate(y0);
        ASSERT_EQ(EvalStatus::kValid, e2.status_);
        EXPECT_FALSE(model.evaluation_invalid());
        EXPECT_EQ(e0.log_density_, e2.log_density_);
        EXPECT_EQ(e0.gradient_, e2.gradient_);
      },
      kBetaPriorOnA50);
}

/**
 * Many consecutive retapes at random points near the MPD all succeed, and the
 * density at the MPD is unchanged afterwards
 */
TEST_F(NutsAdolcModel, RepeatedRetaping) {
  Probe([](ModelTargetDensity& target, Model&) {
    Vector y0 = ToY({0.001, 2000000, 8, 4});
    auto   e0 = target.Evaluate(y0);
    ASSERT_EQ(EvalStatus::kValid, e0.status_);

    mcmcs::gradient::Mt19937RandomSource rng(4321);
    unsigned                             valid = 0;
    for (unsigned i = 0; i < 1000; ++i) {
      Vector y = y0;
      for (double& value : y) value += 0.5 * rng.normal();
      if (target.Evaluate(y).status_ == EvalStatus::kValid)
        ++valid;
    }
    EXPECT_EQ(1000u, valid);

    auto e1 = target.Evaluate(y0);
    EXPECT_EQ(e0.log_density_, e1.log_density_);
    EXPECT_EQ(e0.gradient_, e1.gradient_);
  });
}

}  // namespace niwa
#endif  // TESTMODE && USE_ADOLC
