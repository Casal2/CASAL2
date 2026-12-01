/**
 * @file AdolcGradientEngine.ADTest.cpp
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
 * ADOL-C gradient engine on analytic functions, including the logit bound
 * transform and its log-Jacobian recorded on the tape.
 */
#if defined(TESTMODE) && defined(USE_ADOLC)

// headers
#include <gtest/gtest.h>

#include <cmath>
#include <functional>

#include "../../Utilities/Math.h"
#include "AdolcGradientEngine.h"

// namespaces
namespace niwa::mcmcs::gradient {

namespace math = niwa::utilities::math;

namespace {
/**
 * A function given as a lambda
 */
class LambdaFunction : public TapedFunction {
public:
  using Body = std::function<Double(const std::vector<Double>&)>;
  LambdaFunction(unsigned n, Body body) : n_(n), body_(std::move(body)) {}
  unsigned dimension() const override { return n_; }
  Double   operator()(const std::vector<Double>& y, ScoreComponents& components) override {
    Double value      = body_(y);
    components.score_ = -AS_DOUBLE(value);
    return value;
  }
  bool invalid() const override { return invalid_; }
  bool invalid_ = false;

private:
  unsigned n_;
  Body     body_;
};

double Logistic(double y) {
  return 1.0 / (1.0 + std::exp(-y));
}
}  // namespace

/**
 * A correlated Gaussian, log p = -0.5 y' P y, has gradient -P y exactly
 */
TEST(AD_AdolcGradientEngine, CorrelatedGaussianGradientIsExact) {
  const std::vector<std::vector<double>> precision = {{2.0, -0.7, 0.1}, {-0.7, 1.5, 0.3}, {0.1, 0.3, 0.9}};
  LambdaFunction                         function(3, [&](const std::vector<Double>& y) {
    Double sum = 0.0;
    for (unsigned i = 0; i < 3; ++i)
      for (unsigned j = 0; j < 3; ++j) sum += y[i] * precision[i][j] * y[j];
    return -0.5 * sum;
  });

  AdolcGradientEngine engine;
  for (const Vector& y : {Vector{0.0, 0.0, 0.0}, Vector{0.3, -1.2, 2.5}, Vector{-4.0, 0.01, 7.0}}) {
    Evaluation evaluation = engine.Evaluate(function, y);
    ASSERT_EQ(EvalStatus::kValid, evaluation.status_);
    ASSERT_EQ(3u, evaluation.gradient_.size());
    double log_density = 0.0;
    for (unsigned i = 0; i < 3; ++i) {
      double expected = 0.0;
      for (unsigned j = 0; j < 3; ++j) {
        expected -= precision[i][j] * y[j];
        log_density -= 0.5 * y[i] * precision[i][j] * y[j];
      }
      EXPECT_NEAR(expected, evaluation.gradient_[i], 1e-13) << i;
    }
    EXPECT_NEAR(log_density, evaluation.log_density_, 1e-13);
    EXPECT_NEAR(-log_density, evaluation.components_.score_, 1e-13);
  }
}

/**
 * The logit bound transform on the tape: dx/dy = (u - l) s (1 - s), and
 * d/dy log |dx/dy| = 1 - 2 s, for small and large |y|
 */
TEST(AD_AdolcGradientEngine, LogitTransformAndJacobianDerivatives) {
  const double        lower = 0.01, upper = 50.0;
  AdolcGradientEngine engine;
  LambdaFunction      unscale(1, [&](const std::vector<Double>& y) { return math::unscale_logit(y[0], Double(lower), Double(upper)); });
  LambdaFunction      jacobian(1, [&](const std::vector<Double>& y) { return math::logit_log_jacobian(y[0], Double(lower), Double(upper)); });

  for (double y : {-30.0, -3.0, -0.5, 0.0, 0.5, 3.0, 30.0}) {
    double     s = Logistic(y);
    Evaluation a = engine.Evaluate(unscale, {y});
    ASSERT_EQ(EvalStatus::kValid, a.status_);
    EXPECT_NEAR(lower + (upper - lower) * s, a.log_density_, 1e-12 * upper) << y;
    EXPECT_NEAR(math::unscale_logit_derivative(y, lower, upper), a.gradient_[0], 1e-12 * upper) << y;

    Evaluation b = engine.Evaluate(jacobian, {y});
    ASSERT_EQ(EvalStatus::kValid, b.status_);
    EXPECT_NEAR(std::log(math::unscale_logit_derivative(y, lower, upper)), b.log_density_, 1e-10) << y;
    EXPECT_NEAR(1.0 - 2.0 * s, b.gradient_[0], 1e-12) << y;
  }
}

/**
 * A function that flags its point invalid gives kInvalid, and the engine is
 * unaffected afterwards (the tape was closed)
 */
TEST(AD_AdolcGradientEngine, InvalidPointThenValidPoint) {
  LambdaFunction      function(2, [](const std::vector<Double>& y) { return -(y[0] * y[0] + y[1] * y[1]); });
  AdolcGradientEngine engine;

  function.invalid_ = true;
  EXPECT_EQ(EvalStatus::kInvalid, engine.Evaluate(function, {1.0, 2.0}).status_);

  function.invalid_     = false;
  Evaluation evaluation = engine.Evaluate(function, {1.0, 2.0});
  ASSERT_EQ(EvalStatus::kValid, evaluation.status_);
  EXPECT_DOUBLE_EQ(-2.0, evaluation.gradient_[0]);
  EXPECT_DOUBLE_EQ(-4.0, evaluation.gradient_[1]);
}

}  // namespace niwa::mcmcs::gradient
#endif  // TESTMODE && USE_ADOLC
