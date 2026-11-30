/**
 * @file Dummy.h
 * @author Scott Rasmussen (scott.rasmussen@zaita.com)
 * @github https://github.com/Zaita
 * @date 30/11/2026
 * @section LICENSE
 *
 * Copyright Casal2 Project 2024 - https://github.com/Casal2/
 *
 * @section DESCRIPTION
 *
 * Placeholder for an @mcmc type that runs in a different shared library
 * (e.g. random_walk in casal2_adolc, or nuts in casal2_release). It accepts any
 * parameters, so the configuration still loads (an estimation run with an @mcmc
 * block present works in every library). Executing it is a fatal error naming
 * the library the type needs. Mirrors minimisers::Dummy.
 */
#ifndef SOURCE_MCMCS_COMMON_DUMMY_H_
#define SOURCE_MCMCS_COMMON_DUMMY_H_

// headers
#include "../../MCMCs/MCMC.h"

// namespaces
namespace niwa::mcmcs {

/**
 * @brief Class definition
 */
class Dummy : public MCMC {
public:
  explicit Dummy(shared_ptr<Model> model);
  virtual ~Dummy() = default;
  void Validate() override final;
  void Execute(shared_ptr<ThreadPool> thread_pool) override final;

protected:
  void DoValidate() override final {};
  void DoBuild() override final {};
  void DoExecute(shared_ptr<ThreadPool> thread_pool) override final {};
};

}  // namespace niwa::mcmcs

#endif /* SOURCE_MCMCS_COMMON_DUMMY_H_ */
