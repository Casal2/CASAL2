/**
 * @file Beta.cpp
 * @author Scott Rasmussen (scott.rasmussen@zaita.com)
 * @github https://github.com/Zaita
 * @date 21/10/2014
 * @section LICENSE
 *
 * Copyright Casal2 Project 2024 - https://github.com/Casal2/
 *
 */

// headers
#include "Beta.h"

#include "../../Estimates/Manager.h"
#include "../../Model/Model.h"
#include "../../Model/Objects.h"

// namespaces
namespace niwa {
namespace additionalpriors {

/**
 * Default constructor
 *
 * Bind any parameters that are allowed to be loaded from the configuration files.
 * Set bounds on registered parameters
 * Register any parameters that can be an estimated or utilised in other run modes (e.g., profiling, yields, projections, etc.)
 * Set some initial values
 *
 * Note: The constructor is parsed to generate LaTeX for the documentation.
 */
Beta::Beta(shared_ptr<Model> model) : AdditionalPrior(model) {
  parameters_.Bind<string>(PARAM_PARAMETER, &parameter_, "The name of the parameter for the additional prior", "");
  parameters_.Bind<Double>(PARAM_MU, &mu_, "Beta distribution mean (mu) parameter");
  parameters_.Bind<Double>(PARAM_SIGMA, &sigma_, "Beta distribution variance (sigma) parameter");
  parameters_.Bind<Double>(PARAM_A, &a_, "Beta distribution lower bound, of the range (A) parameter");
  parameters_.Bind<Double>(PARAM_B, &b_, "Beta distribution upper bound of the range (B) parameter");
}

/**
 * Populate any parameters,
 * Validate that values are within expected ranges when bind<>() overloads cannot be used
 *
 * Note: all parameters are populated from configuration files
 */
void Beta::DoValidate() {
  parameters_.Validate(PARAM_SIGMA)->GreaterThanOrEqualTo(0.0);
  parameters_.Validate(PARAM_A)->LessThanParameter(PARAM_B);

  Double max_sigma = ((((mu_ - a_) * (b_ - mu_)) / (sigma_ * sigma_)) - 1);
  if (max_sigma <= 0.0)
    LOG_ERROR_P(PARAM_SIGMA) << "value (" << AS_DOUBLE(sigma_) << ") is invalid. (" << mu_ << " - " << a_ << ") * (" << b_ << " - " << mu_ << ") / (" << sigma_ << " * " << sigma_
                             << ") - 1.0 == " << max_sigma << " <= 0.0";
}

/**
 * Build the parameters
 */
void Beta::DoBuild() {
  string error = "";
  if (!model()->objects().VerifyAddressableForUse(parameter_, addressable::kLookup, error)) {
    LOG_FATAL_P(PARAM_PARAMETER) << "could not be found. Error: " << error;
  }

  addressable::Type addressable_type = model()->objects().GetAddressableType(parameter_);
  LOG_FINEST() << "type = " << addressable_type;
  switch (addressable_type) {
    case addressable::kInvalid:
      LOG_CODE_ERROR() << "Invalid addressable type: " << parameter_;
      break;
    case addressable::kSingle:
      addressable_ = model()->objects().GetAddressable(parameter_);
      break;
    default:
      LOG_ERROR() << "The addressable provided for use in additional priors '" << parameter_ << "' has a type that is not supported for Beta additional priors";
      break;
  }
}

/**
 * Get the score
 * @return The score
 */
Double Beta::GetScore() {
  Double value = (*addressable_);
  if (b_ < value || a_ > value) {
    if (!model()->FlagInvalidEvaluation("the target parameter of the additional prior " + label_ + " was outside its range A to B"))
      LOG_FATAL_P(PARAM_B) << "parameter B cannot be less than the target parameter (" << value << "), and parameter A cannot be greater than the target parameter";
    return 0.0;  // the evaluation is invalid; a safe value lets the iteration complete
  }

  Double score_ = 0.0;
  v_            = (mu_ - a_) / (b_ - a_);
  t_            = (((mu_ - a_) * (b_ - mu_)) / (sigma_ * sigma_)) - 1.0;
  m_            = t_ * v_;
  n_            = t_ * (1.0 - v_);
  score_        = ((1.0 - m_) * log(value - a_)) + ((1.0 - n_) * log(b_ - value));
  LOG_FINEST() << "score = " << score_ << " value = " << value << " t = " << t_ << " m_ = " << m_;

  return score_;
}

} /* namespace additionalpriors */
} /* namespace niwa */
