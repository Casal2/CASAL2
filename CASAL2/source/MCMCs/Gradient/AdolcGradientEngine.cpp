/**
 * @file AdolcGradientEngine.cpp
 * @author Scott Rasmussen (scott.rasmussen@zaita.com)
 * @github https://github.com/Zaita
 * @date 01/12/2026
 * @section LICENSE
 *
 * Copyright Casal2 Project 2024 - https://github.com/Casal2/
 *
 */
#ifdef USE_ADOLC

// headers
#include "AdolcGradientEngine.h"

#include <adolc/adolc.h>
#include <adolc/taping.h>

// namespaces
namespace niwa::mcmcs::gradient {

/**
 * @brief Record the function at y, then sweep the tape in reverse for the gradient
 *
 * The tape is always closed, because the function never stops part-way
 * (an invalid point is flagged instead)
 */
Evaluation AdolcGradientEngine::Evaluate(TapedFunction& function, const Vector& y) {
  const int  n = static_cast<int>(y.size());
  Evaluation evaluation;

  std::vector<adouble> independents(n);
  double               log_density = 0.0;

  trace_on(kGradientMcmcTapeTag, 1);
  for (int i = 0; i < n; ++i) independents[i] <<= y[i];
  adouble dependent = function(independents, evaluation.components_);
  dependent >>= log_density;
  trace_off();

  evaluation.log_density_ = log_density;
  if (function.invalid())
    return evaluation;  // kInvalid

  std::vector<double> weight(1, 1.0);
  evaluation.gradient_.assign(n, 0.0);
  int rc = fos_reverse(kGradientMcmcTapeTag, 1, n, weight.data(), evaluation.gradient_.data());
  if (rc < 0)
    return evaluation;  // kInvalid

  evaluation.status_ = EvalStatus::kValid;
  return evaluation;
}

}  // namespace niwa::mcmcs::gradient

#endif  // USE_ADOLC
