/**
 * @file TargetDensity.h
 * @author Scott Rasmussen (scott.rasmussen@zaita.com)
 * @github https://github.com/Zaita
 * @date 27/11/2026
 * @section LICENSE
 *
 * Copyright Casal2 Project 2024 - https://github.com/Casal2/
 *
 * @section DESCRIPTION
 *
 * The density a gradient-based sampler draws from. The sampler works in an
 * unbounded space y. An implementation returns log p(y), its gradient, and the
 * objective function components that produced it, so a chain can report them
 * without re-running the model.
 *
 * This header has no model or auto-differentiation dependency. It compiles in
 * every build.
 */
#ifndef SOURCE_MCMCS_GRADIENT_TARGETDENSITY_H_
#define SOURCE_MCMCS_GRADIENT_TARGETDENSITY_H_

// headers
#include <vector>

// namespaces
namespace niwa::mcmcs::gradient {

/**
 * @brief Whether an evaluation can be used by the sampler
 *
 * kInvalid marks a trial point the target could not evaluate (for example a
 * model error at that point). The sampler treats it as a divergence.
 */
enum class EvalStatus { kValid, kInvalid };

/**
 * @brief Objective function components at an evaluated point.
 * Mirrors the score fields of mcmc::ChainLink
 */
struct ScoreComponents {
  double score_             = 0.0;
  double likelihood_        = 0.0;
  double prior_             = 0.0;
  double penalty_           = 0.0;
  double additional_priors_ = 0.0;
  double jacobians_         = 0.0;
};

/**
 * @brief The result of one target evaluation
 */
struct Evaluation {
  EvalStatus          status_      = EvalStatus::kInvalid;
  double              log_density_ = 0.0;
  std::vector<double> gradient_;  // d log_density / dy
  ScoreComponents     components_;
};

/**
 * @brief Abstract target density in the sampler's unbounded space
 */
class TargetDensity {
public:
  virtual ~TargetDensity()                                  = default;
  virtual unsigned   dimension() const                      = 0;
  virtual Evaluation Evaluate(const std::vector<double>& y) = 0;
};

}  // namespace niwa::mcmcs::gradient

#endif  // SOURCE_MCMCS_GRADIENT_TARGETDENSITY_H_
