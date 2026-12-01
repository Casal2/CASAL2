/**
 * @file FiniteDifferenceEngine.cpp
 * @author Scott Rasmussen (scott.rasmussen@zaita.com)
 * @github https://github.com/Zaita
 * @date 01/12/2026
 * @section LICENSE
 *
 * Copyright Casal2 Project 2024 - https://github.com/Casal2/
 *
 */
#if defined(TESTMODE) && !defined(USE_AUTODIFF)

// headers
#include "FiniteDifferenceEngine.h"

#include <algorithm>
#include <cmath>

// namespaces
namespace niwa::mcmcs::gradient {

/**
 * @brief Evaluate at y, then a central difference per coordinate. The
 * function is evaluated at y last, so its side effects (e.g. the model state)
 * match y on return
 */
Evaluation FiniteDifferenceEngine::Evaluate(TapedFunction& function, const Vector& y) {
  const size_t    n = y.size();
  Evaluation      evaluation;
  ScoreComponents ignored;
  Vector          gradient(n, 0.0);

  for (size_t i = 0; i < n; ++i) {
    double h     = relative_step_ * std::max(1.0, std::fabs(y[i]));
    Vector point = y;
    point[i]     = y[i] + h;
    double plus  = function(point, ignored);
    bool   bad   = function.invalid();
    point[i]     = y[i] - h;
    double minus = function(point, ignored);
    bad          = bad || function.invalid();
    gradient[i]  = bad ? std::nan("") : (plus - minus) / (2.0 * h);
  }

  evaluation.log_density_ = function(y, evaluation.components_);
  if (function.invalid())
    return evaluation;  // kInvalid

  evaluation.gradient_ = gradient;
  evaluation.status_   = EvalStatus::kValid;
  return evaluation;
}

}  // namespace niwa::mcmcs::gradient

#endif  // TESTMODE && !USE_AUTODIFF
