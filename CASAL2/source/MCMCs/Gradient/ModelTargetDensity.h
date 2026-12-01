/**
 * @file ModelTargetDensity.h
 * @author Scott Rasmussen (scott.rasmussen@zaita.com)
 * @github https://github.com/Zaita
 * @date 01/12/2026
 * @section LICENSE
 *
 * Copyright Casal2 Project 2024 - https://github.com/Casal2/
 *
 * @section DESCRIPTION
 *
 * The Casal2 model as the target density of a gradient-based MCMC.
 *
 * The sampler works in an unbounded space y, one coordinate per free estimate
 * (not mcmc_fixed). With bounds l and u:
 *
 *   x = l + (u - l) / (1 + exp(-y))                (math::unscale_logit)
 *   log p(y) = -score(x) + sum log |dx/dy|          (math::logit_log_jacobian)
 *
 * score is the objective function, the same target as the random walk MCMC.
 * mcmc_fixed estimates hold their start value.
 *
 * The density is written in Double, so a GradientEngine can record it with
 * ADOL-C. A point the model cannot evaluate (e.g. a negative partition) is
 * flagged through Model::FlagInvalidEvaluation; the iteration still completes,
 * and the point is returned as kInvalid.
 */
#ifndef SOURCE_MCMCS_GRADIENT_MODELTARGETDENSITY_H_
#define SOURCE_MCMCS_GRADIENT_MODELTARGETDENSITY_H_
#if defined(USE_ADOLC) || (defined(TESTMODE) && !defined(USE_AUTODIFF))

// headers
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "GradientEngine.h"
#include "TapedFunction.h"
#include "TargetDensity.h"

// forward declarations
namespace niwa {
class Model;
class Estimate;
}  // namespace niwa

// namespaces
namespace niwa::mcmcs::gradient {

/**
 * |y| above this is within about 1e-16 (relative to the range) of a bound, so
 * the point is treated as invalid
 */
constexpr double kMaxUnboundedValue = 36.0;

/**
 * @brief Class definition
 */
class ModelTargetDensity : public TargetDensity, public TapedFunction {
public:
  /**
   * @param model The model
   * @param estimates All estimates, in MCMC order
   * @param free_indices The indices into estimates of those that are sampled (not mcmc_fixed)
   * @param lower_bounds Lower bounds of all estimates
   * @param upper_bounds Upper bounds of all estimates
   * @param start_values Natural values of all estimates; mcmc_fixed estimates hold these
   * @param engine The gradient engine
   */
  ModelTargetDensity(std::shared_ptr<Model> model, std::vector<Estimate*> estimates, std::vector<unsigned> free_indices, std::vector<double> lower_bounds,
                     std::vector<double> upper_bounds, std::vector<double> start_values, std::unique_ptr<GradientEngine> engine);

  // TargetDensity
  unsigned   dimension() const override { return free_indices_.size(); }
  Evaluation Evaluate(const std::vector<double>& y) override;

  // TapedFunction
  Double operator()(const std::vector<Double>& y, ScoreComponents& components) override;
  bool   invalid() const override;

  // accessors
  /**
   * @brief Why the last call to Evaluate was invalid ("" if it was valid)
   */
  const std::string&                         last_invalid_reason() const { return last_invalid_reason_; }
  /**
   * @brief The number of invalid evaluations, by reason
   */
  const std::map<std::string, unsigned>&     invalid_counts() const { return invalid_counts_; }
  unsigned                                   evaluations() const { return evaluations_; }

private:
  // members
  std::shared_ptr<Model>          model_;
  std::vector<Estimate*>          estimates_;
  std::vector<unsigned>           free_indices_;
  std::vector<double>             lower_bounds_;
  std::vector<double>             upper_bounds_;
  std::vector<double>             start_values_;
  std::unique_ptr<GradientEngine> engine_;
  std::string                     last_invalid_reason_;
  std::map<std::string, unsigned> invalid_counts_;
  unsigned                        evaluations_ = 0;
};

}  // namespace niwa::mcmcs::gradient

#endif  // USE_ADOLC || (TESTMODE && !USE_AUTODIFF)
#endif  // SOURCE_MCMCS_GRADIENT_MODELTARGETDENSITY_H_
