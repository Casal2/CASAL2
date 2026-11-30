/**
 * @file Factory.cpp
 * @author Scott Rasmussen (scott.rasmussen@zaita.com)
 * @github https://github.com/Zaita
 * @date 20/05/2015
 * @section LICENSE
 *
 * Copyright Casal2 Project 2024 - https://github.com/Casal2/
 *
 */

// headers
#include "Factory.h"

#include "../MCMCs/Common/Dummy.h"
#include "../MCMCs/Common/HamiltonianMonteCarlo.h"
#include "../MCMCs/Common/IndependenceMetropolis.h"
#include "../MCMCs/Common/NUTS.h"
#include "../MCMCs/Common/RandomWalkMetropolisHastings.h"
#include "../MCMCs/Manager.h"
#include "../Model/Managers.h"
#include "../Model/Model.h"

// namespaces
namespace niwa {
namespace mcmcs {

/**
 * Factory method
 */
MCMC* Factory::Create(shared_ptr<Model> model, const string& object_type, const string& sub_type) {
  MCMC* object = nullptr;
  if (object_type != PARAM_MCMC)
    return nullptr;

  /**
   * Each MCMC type runs in one library: the gradient samplers (nuts) in
   * casal2_adolc, the others in casal2_release. In any other library the type
   * is a Dummy, so the configuration loads, and only executing it is an error.
   * The test library has every type.
   */
  bool is_classic_type = sub_type == PARAM_INDEPENDENCE_METROPOLIS || sub_type == PARAM_METROPOLIS_HASTINGS || sub_type == PARAM_HAMILTONIAN || sub_type == PARAM_RANDOMWALK;
  bool is_gradient_type = sub_type == PARAM_NUTS;

#ifndef USE_AUTODIFF
  if (!is_classic_type && !is_gradient_type)
    return nullptr;
  if (sub_type == PARAM_INDEPENDENCE_METROPOLIS || sub_type == PARAM_METROPOLIS_HASTINGS)
    object = new IndependenceMetropolis(model);
  else if (sub_type == PARAM_HAMILTONIAN)
    object = new HamiltonianMonteCarlo(model);
  else if (sub_type == PARAM_RANDOMWALK)
    object = new RandomWalkMetropolisHastings(model);
#ifdef TESTMODE
  else
    object = new NUTS(model);
#else
  else
    object = new Dummy(model);
#endif
#elif defined(USE_ADOLC)
  if (is_gradient_type)
    object = new NUTS(model);
  else if (is_classic_type)
    object = new Dummy(model);
#else
  if (is_classic_type || is_gradient_type)
    object = new Dummy(model);
#endif

  if (object)
    model->managers()->mcmc()->AddObject(object);
  return object;
}

}  // namespace mcmcs
} /* namespace niwa */
