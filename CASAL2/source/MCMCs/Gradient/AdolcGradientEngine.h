/**
 * @file AdolcGradientEngine.h
 * @author Scott Rasmussen (scott.rasmussen@zaita.com)
 * @github https://github.com/Zaita
 * @date 01/12/2026
 * @section LICENSE
 *
 * Copyright Casal2 Project 2024 - https://github.com/Casal2/
 *
 * @section DESCRIPTION
 *
 * Gradient by ADOL-C reverse mode. The function is retaped at every
 * evaluation, because the model branches on values, so a tape is only valid at
 * the point it was recorded at. The tape keeps its Taylor coefficients
 * (trace_on(tag, 1)), so one fos_reverse sweep gives the gradient without
 * another forward sweep (NUTS plan, Phase 0).
 *
 * The minimiser records to tape 0. This engine uses its own tag.
 */
#ifndef SOURCE_MCMCS_GRADIENT_ADOLCGRADIENTENGINE_H_
#define SOURCE_MCMCS_GRADIENT_ADOLCGRADIENTENGINE_H_
#ifdef USE_ADOLC

// headers
#include "GradientEngine.h"

// namespaces
namespace niwa::mcmcs::gradient {

/**
 * The ADOL-C tape tag used by the gradient-based MCMC
 */
constexpr short kGradientMcmcTapeTag = 1;

/**
 * @brief Class definition
 */
class AdolcGradientEngine : public GradientEngine {
public:
  Evaluation Evaluate(TapedFunction& function, const Vector& y) override;
};

}  // namespace niwa::mcmcs::gradient

#endif  // USE_ADOLC
#endif  // SOURCE_MCMCS_GRADIENT_ADOLCGRADIENTENGINE_H_
