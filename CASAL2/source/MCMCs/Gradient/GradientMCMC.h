/**
 * @file GradientMCMC.h
 * @author Scott Rasmussen (scott.rasmussen@zaita.com)
 * @github https://github.com/Zaita
 * @date 30/11/2026
 * @section LICENSE
 *
 * Copyright Casal2 Project 2024 - https://github.com/Casal2/
 *
 * @section DESCRIPTION
 *
 * Base class for the gradient-based MCMC samplers (e.g. NUTS). It connects
 * the model-free kernel in this folder (Sampler, Transition) to Casal2:
 * estimates, the MPD start point and covariance, the chain, keep thinning and
 * the reports.
 *
 * The sampler works in an unbounded space y. Each free estimate (not
 * mcmc_fixed) maps to y with the logit bound transform
 * (math::scale_logit / unscale_logit). Estimates that are mcmc_fixed are not in
 * y and hold their start value.
 *
 * A subclass supplies the algorithm through CreateTransition(). The target
 * density comes from CreateTargetDensity(): the model (ModelTargetDensity),
 * differentiated by ADOL-C in the adolc library, and by finite differences in
 * the unit tests. The unit tests can also supply an analytic target through a
 * test hook.
 *
 * While sampling, the model tolerates invalid evaluations (they are rejected
 * trial points, see Model::FlagInvalidEvaluation), makes no random draws, and
 * repeated warnings are suppressed.
 *
 * Compiled in the adolc library (where the factory creates it) and the test
 * library only.
 */
#ifndef SOURCE_MCMCS_GRADIENT_GRADIENTMCMC_H_
#define SOURCE_MCMCS_GRADIENT_GRADIENTMCMC_H_
#if defined(USE_ADOLC) || (defined(TESTMODE) && !defined(USE_AUTODIFF))

// headers
#include <functional>
#include <memory>

#include "../../MCMCs/MCMC.h"
#include "LinearAlgebra.h"
#include "TargetDensity.h"
#include "Transition.h"

// namespaces
namespace niwa::mcmcs {

/**
 * @brief Class definition
 */
class GradientMCMC : public MCMC {
public:
  // methods
  explicit GradientMCMC(shared_ptr<Model> model);
  virtual ~GradientMCMC() = default;
  void Execute(shared_ptr<ThreadPool> thread_pool) override;

  // accessors
  unsigned                free_count() const { return free_indices_.size(); }
  const vector<unsigned>& free_indices() const { return free_indices_; }
  const vector<double>&   lower_bounds() const { return lower_bounds_; }
  const vector<double>&   upper_bounds() const { return upper_bounds_; }
  unsigned                divergences() const { return divergences_; }
  unsigned                sampling_divergences() const { return divergences_ - warmup_divergences_; }
  unsigned                max_tree_depth_hits() const { return max_tree_depth_hits_; }
  double                  final_step_size() const { return final_step_size_; }
  unsigned                gradient_check_flags() const { return gradient_check_flags_; }

  /**
   * @brief The model as the target density (ModelTargetDensity), with the gradient engine of
   * this build. Valid once the chain's start point is set (in Execute)
   * @return nullptr if this build has no gradient engine
   */
  std::unique_ptr<gradient::TargetDensity> CreateModelTargetDensity();

#ifdef TESTMODE
  using TargetFactory = std::function<std::unique_ptr<gradient::TargetDensity>(GradientMCMC&)>;
  /**
   * @brief Unit tests only: supply the target density instead of the model. Clear it with nullptr
   */
  static void set_test_target_factory(TargetFactory factory) { test_target_factory_ = std::move(factory); }
#endif

protected:
  // methods
  void         DoValidate() override final;
  void         DoBuild() override final;
  void         DoExecute(shared_ptr<ThreadPool> thread_pool) override final {};

  /**
   * @brief The algorithm, e.g. a NutsTransition
   */
  virtual std::unique_ptr<gradient::Transition> CreateTransition() = 0;

  /**
   * @brief The density to sample, in the unbounded space of the free estimates.
   * @return nullptr if none is available in this build
   */
  virtual std::unique_ptr<gradient::TargetDensity> CreateTargetDensity();

  /**
   * @brief Start-of-chain checks (check_gradient). Fatal if the density at y0 is invalid,
   * or differs after an excursion. Warns for each estimate whose gradient disagrees
   * with a central difference
   */
  void CheckTarget(gradient::TargetDensity& target, const gradient::Vector& y0);

  /**
   * @brief Unbounded y for the natural values of the free estimates, or a fatal
   * error if a free estimate is at (or outside) a bound
   */
  gradient::Vector ToUnbounded(const vector<double>& natural) const;
  /**
   * @brief Natural values of all estimates for y. mcmc_fixed estimates take their start value
   */
  vector<double> ToNatural(const gradient::Vector& y) const;
  /**
   * @brief Starting covariance in y: D Sigma_x D over the free estimates, with D = dy/dx at y0
   */
  gradient::Matrix StartingCovariance(const ublas::matrix<double>& sigma_x, const gradient::Vector& y0) const;

  // members
  double   target_acceptance_ = 0.8;
  unsigned max_tree_depth_    = 10;
  string   metric_            = "";
  bool     check_gradient_    = true;

  vector<unsigned> free_indices_;
  vector<double>   lower_bounds_;  // all estimates
  vector<double>   upper_bounds_;  // all estimates
  vector<double>   start_values_;  // all estimates, natural space

  unsigned gradient_check_flags_ = 0;
  unsigned divergences_         = 0;
  unsigned warmup_divergences_  = 0;
  unsigned max_tree_depth_hits_ = 0;
  double   final_step_size_     = 0.0;

#ifdef TESTMODE
  static TargetFactory test_target_factory_;
#endif
};

}  // namespace niwa::mcmcs

#endif  // USE_ADOLC || (TESTMODE && !USE_AUTODIFF)
#endif  // SOURCE_MCMCS_GRADIENT_GRADIENTMCMC_H_
