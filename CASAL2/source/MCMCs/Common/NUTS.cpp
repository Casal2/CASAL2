/**
 * @file NUTS.cpp
 * @author Scott Rasmussen (scott.rasmussen@zaita.com)
 * @github https://github.com/Zaita
 * @date 30/11/2026
 * @section LICENSE
 *
 * Copyright Casal2 Project 2024 - https://github.com/Casal2/
 *
 */

// headers
#include "NUTS.h"

#if defined(USE_ADOLC) || (defined(TESTMODE) && !defined(USE_AUTODIFF))

#include "../Gradient/NutsTransition.h"

// namespaces
namespace niwa::mcmcs {

/**
 * @brief The NUTS transition, with the configured maximum tree depth
 */
std::unique_ptr<gradient::Transition> NUTS::CreateTransition() {
  return std::make_unique<gradient::NutsTransition>(max_tree_depth_);
}

}  // namespace niwa::mcmcs

#endif  // USE_ADOLC || (TESTMODE && !USE_AUTODIFF)
