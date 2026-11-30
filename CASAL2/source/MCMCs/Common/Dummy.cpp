/**
 * @file Dummy.cpp
 * @author Scott Rasmussen (scott.rasmussen@zaita.com)
 * @github https://github.com/Zaita
 * @date 30/11/2026
 * @section LICENSE
 *
 * Copyright Casal2 Project 2024 - https://github.com/Casal2/
 *
 */

// headers
#include "Dummy.h"

#include "../../Utilities/To.h"

// namespaces
namespace niwa::mcmcs {

/**
 * @brief Constructor
 *
 * All parameters are ignored, as the real type's parameters are only
 * defined in the library that implements it.
 */
Dummy::Dummy(shared_ptr<Model> model) : MCMC(model) {
  parameters_.set_ignore_all_parameters();
}

/**
 * @brief Read only the label, type and active flag. The rest belong to
 * the real type and are validated in the library that implements it
 */
void Dummy::Validate() {
  auto read_string = [this](const char* name, string& target) {
    auto parameter = parameters_.Get(name);
    if (parameter != nullptr && parameter->values().size() == 1)
      target = utilities::ToLowercase(parameter->values()[0]);
  };
  read_string(PARAM_LABEL, label_);
  read_string(PARAM_TYPE, type_);

  auto active_parameter = parameters_.Get(PARAM_ACTIVE);
  if (active_parameter != nullptr && active_parameter->values().size() == 1) {
    bool active = true;
    if (utilities::To<bool>(active_parameter->values()[0], active))
      active_ = active;
  }
}

/**
 * @brief A Dummy cannot run. Say which library the type needs
 */
void Dummy::Execute(shared_ptr<ThreadPool> thread_pool) {
  string library = type_ == PARAM_NUTS ? "casal2_adolc" : "casal2_release";
  LOG_FATAL() << "The @" << PARAM_MCMC << " of type " << type_ << " is not available in this library. It runs in the " << library
              << " library. Run it through the casal2 front end, which loads the library the MCMC type needs";
}

}  // namespace niwa::mcmcs
