/**
 * @file NUTS.h
 * @author Scott Rasmussen (scott.rasmussen@zaita.com)
 * @github https://github.com/Zaita
 * @date 30/11/2026
 * @section LICENSE
 *
 * Copyright Casal2 Project 2024 - https://github.com/Casal2/
 *
 * @section DESCRIPTION
 *
 * The No-U-Turn Sampler (@mcmc type nuts): multinomial NUTS with the
 * generalised U-turn criterion, and Stan-style warmup of the step size and
 * metric. The algorithm is gradient::NutsTransition; the chain, warmup and
 * reports come from GradientMCMC.
 */
#ifndef SOURCE_MCMCS_COMMON_NUTS_H_
#define SOURCE_MCMCS_COMMON_NUTS_H_

// headers
#include "../Gradient/GradientMCMC.h"

#if defined(USE_ADOLC) || (defined(TESTMODE) && !defined(USE_AUTODIFF))

// namespaces
namespace niwa::mcmcs {

/**
 * @brief Class definition
 */
class NUTS : public GradientMCMC {
public:
  explicit NUTS(shared_ptr<Model> model) : GradientMCMC(model) {}
  virtual ~NUTS() = default;

protected:
  std::unique_ptr<gradient::Transition> CreateTransition() override final;
};

}  // namespace niwa::mcmcs

#endif  // USE_ADOLC || (TESTMODE && !USE_AUTODIFF)
#endif  // SOURCE_MCMCS_COMMON_NUTS_H_
