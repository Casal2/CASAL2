/**
 * @file ModelTargetDensity.cpp
 * @author Scott Rasmussen (scott.rasmussen@zaita.com)
 * @github https://github.com/Zaita
 * @date 01/12/2026
 * @section LICENSE
 *
 * Copyright Casal2 Project 2024 - https://github.com/Casal2/
 *
 */
#if defined(USE_ADOLC) || (defined(TESTMODE) && !defined(USE_AUTODIFF))

// headers
#include "ModelTargetDensity.h"

#include <cmath>

#include "../../Estimates/Estimate.h"
#include "../../Model/Model.h"
#include "../../ObjectiveFunction/ObjectiveFunction.h"
#include "../../Utilities/Math.h"

// namespaces
namespace niwa::mcmcs::gradient {

namespace math = niwa::utilities::math;

namespace {
const char* kReasonBound = "an estimate is within about 1e-16 of a bound";
}

/**
 * @brief Constructor
 */
ModelTargetDensity::ModelTargetDensity(std::shared_ptr<Model> model, std::vector<Estimate*> estimates, std::vector<unsigned> free_indices, std::vector<double> lower_bounds,
                                       std::vector<double> upper_bounds, std::vector<double> start_values, std::unique_ptr<GradientEngine> engine)
    : model_(model),
      estimates_(std::move(estimates)),
      free_indices_(std::move(free_indices)),
      lower_bounds_(std::move(lower_bounds)),
      upper_bounds_(std::move(upper_bounds)),
      start_values_(std::move(start_values)),
      engine_(std::move(engine)) {}

/**
 * @brief log p(y) and its gradient
 */
Evaluation ModelTargetDensity::Evaluate(const std::vector<double>& y) {
  ++evaluations_;
  last_invalid_reason_.clear();

  for (double value : y) {
    if (!(std::fabs(value) <= kMaxUnboundedValue)) {
      last_invalid_reason_ = kReasonBound;
      ++invalid_counts_[last_invalid_reason_];
      return Evaluation();  // kInvalid
    }
  }

  Evaluation evaluation = engine_->Evaluate(*this, y);
  if (model_->evaluation_invalid()) {
    evaluation.status_   = EvalStatus::kInvalid;
    last_invalid_reason_ = model_->invalid_evaluation_reason();
  } else if (evaluation.status_ != EvalStatus::kValid) {
    last_invalid_reason_ = "the gradient could not be evaluated";
  }
  if (!last_invalid_reason_.empty())
    ++invalid_counts_[last_invalid_reason_];
  return evaluation;
}

/**
 * @brief Run the model at x(y) and return -score + log |dx/dy|.
 * Under ADOL-C this is recorded on the tape, including the bound transform and its Jacobian
 */
Double ModelTargetDensity::operator()(const std::vector<Double>& y, ScoreComponents& components) {
  Double log_jacobian = 0.0;

  for (unsigned i = 0; i < estimates_.size(); ++i) {
    if (estimates_[i]->mcmc_fixed())
      estimates_[i]->set_value(start_values_[i]);
  }
  for (unsigned k = 0; k < free_indices_.size(); ++k) {
    unsigned i     = free_indices_[k];
    Double   lower = lower_bounds_[i];
    Double   upper = upper_bounds_[i];
    estimates_[i]->set_value(math::unscale_logit(y[k], lower, upper));
    log_jacobian += math::logit_log_jacobian(y[k], lower, upper);
  }

  model_->FullIteration();
  ObjectiveFunction& objective = model_->objective_function();
  objective.CalculateScore();

  components.score_             = AS_DOUBLE(objective.score());
  components.likelihood_        = AS_DOUBLE(objective.likelihoods());
  components.prior_             = AS_DOUBLE(objective.priors());
  components.penalty_           = AS_DOUBLE(objective.penalties());
  components.additional_priors_ = AS_DOUBLE(objective.additional_priors());
  components.jacobians_         = AS_DOUBLE(objective.jacobians());

  return -objective.score() + log_jacobian;
}

/**
 * @brief true if the model flagged the last evaluation invalid
 */
bool ModelTargetDensity::invalid() const {
  return model_->evaluation_invalid();
}

}  // namespace niwa::mcmcs::gradient

#endif  // USE_ADOLC || (TESTMODE && !USE_AUTODIFF)
