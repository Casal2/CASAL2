/**
 * @file GradientEngine.h
 * @author Scott Rasmussen (scott.rasmussen@zaita.com)
 * @github https://github.com/Zaita
 * @date 01/12/2026
 * @section LICENSE
 *
 * Copyright Casal2 Project 2024 - https://github.com/Casal2/
 *
 * @section DESCRIPTION
 *
 * Evaluates a TapedFunction and its gradient. AdolcGradientEngine uses
 * ADOL-C (the adolc library). FiniteDifferenceEngine uses central differences
 * (unit tests only, where Double is double).
 */
#ifndef SOURCE_MCMCS_GRADIENT_GRADIENTENGINE_H_
#define SOURCE_MCMCS_GRADIENT_GRADIENTENGINE_H_

// headers
#include "LinearAlgebra.h"
#include "TapedFunction.h"
#include "TargetDensity.h"

// namespaces
namespace niwa::mcmcs::gradient {

/**
 * @brief Abstract gradient engine
 */
class GradientEngine {
public:
  virtual ~GradientEngine() = default;
  /**
   * @return log p(y), d log p / dy and the components. kInvalid if the function flagged the point invalid
   */
  virtual Evaluation Evaluate(TapedFunction& function, const Vector& y) = 0;
};

}  // namespace niwa::mcmcs::gradient

#endif  // SOURCE_MCMCS_GRADIENT_GRADIENTENGINE_H_
