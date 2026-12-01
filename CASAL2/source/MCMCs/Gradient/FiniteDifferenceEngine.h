/**
 * @file FiniteDifferenceEngine.h
 * @author Scott Rasmussen (scott.rasmussen@zaita.com)
 * @github https://github.com/Zaita
 * @date 01/12/2026
 * @section LICENSE
 *
 * Copyright Casal2 Project 2024 - https://github.com/Casal2/
 *
 * @section DESCRIPTION
 *
 * Gradient by central differences. Unit tests only (casal2_test, where Double
 * is double), so the production target code runs without ADOL-C. It costs
 * 2n + 1 function evaluations per gradient.
 */
#ifndef SOURCE_MCMCS_GRADIENT_FINITEDIFFERENCEENGINE_H_
#define SOURCE_MCMCS_GRADIENT_FINITEDIFFERENCEENGINE_H_
#if defined(TESTMODE) && !defined(USE_AUTODIFF)

// headers
#include "GradientEngine.h"

// namespaces
namespace niwa::mcmcs::gradient {

/**
 * @brief Class definition
 */
class FiniteDifferenceEngine : public GradientEngine {
public:
  explicit FiniteDifferenceEngine(double relative_step = 1e-6) : relative_step_(relative_step) {}
  Evaluation Evaluate(TapedFunction& function, const Vector& y) override;

private:
  double relative_step_;
};

}  // namespace niwa::mcmcs::gradient

#endif  // TESTMODE && !USE_AUTODIFF
#endif  // SOURCE_MCMCS_GRADIENT_FINITEDIFFERENCEENGINE_H_
