/**
 * @file TapedFunction.h
 * @author Scott Rasmussen (scott.rasmussen@zaita.com)
 * @github https://github.com/Zaita
 * @date 01/12/2026
 * @section LICENSE
 *
 * Copyright Casal2 Project 2024 - https://github.com/Casal2/
 *
 * @section DESCRIPTION
 *
 * A log density written in Double, so an auto-differentiation library can
 * record it. A GradientEngine evaluates it and its gradient. The model target
 * (ModelTargetDensity) is one; the AD unit tests use analytic ones.
 */
#ifndef SOURCE_MCMCS_GRADIENT_TAPEDFUNCTION_H_
#define SOURCE_MCMCS_GRADIENT_TAPEDFUNCTION_H_

// headers
#include <vector>

#include "../../Utilities/Types.h"
#include "TargetDensity.h"

// namespaces
namespace niwa::mcmcs::gradient {

using niwa::utilities::Double;

/**
 * @brief Abstract log density in Double
 */
class TapedFunction {
public:
  virtual ~TapedFunction()   = default;
  virtual unsigned dimension() const = 0;
  /**
   * @brief log p(y). Sets components for reporting. Must never stop part-way:
   * a point it cannot evaluate is reported through invalid()
   */
  virtual Double operator()(const std::vector<Double>& y, ScoreComponents& components) = 0;
  /**
   * @brief true if the last call could not evaluate its point
   */
  virtual bool invalid() const { return false; }
};

}  // namespace niwa::mcmcs::gradient

#endif  // SOURCE_MCMCS_GRADIENT_TAPEDFUNCTION_H_
