/**
 * @file NutsTransition.h
 * @author Scott Rasmussen (scott.rasmussen@zaita.com)
 * @github https://github.com/Zaita
 * @date 27/11/2026
 * @section LICENSE
 *
 * Copyright Casal2 Project 2024 - https://github.com/Casal2/
 *
 * @section DESCRIPTION
 *
 * The No-U-Turn Sampler transition, in its multinomial form (Betancourt 2017),
 * following Stan's base_nuts:
 *  - the trajectory doubles forwards or backwards in time at random, up to max_tree_depth;
 *  - the sample is drawn from the trajectory with weights exp(-H), using biased progressive
 *    sampling between the old tree and the new subtree, and uniform progressive sampling within subtrees;
 *  - the generalised U-turn criterion on p_sharp = Minv p, including the extra checks across
 *    each subtree merge;
 *  - a divergence (energy error over max_delta_h, or an invalid evaluation) stops the new subtree,
 *    which is then discarded.
 */
#ifndef SOURCE_MCMCS_GRADIENT_NUTSTRANSITION_H_
#define SOURCE_MCMCS_GRADIENT_NUTSTRANSITION_H_

// headers
#include "Transition.h"

// namespaces
namespace niwa::mcmcs::gradient {

/**
 * @brief Class definition
 */
class NutsTransition : public Transition {
public:
  // methods
  explicit NutsTransition(unsigned max_tree_depth = 10, double max_delta_h = 1000.0);
  TransitionInfo Step(PhasePoint& current, double step_size, TargetDensity& target, const Metric& metric, RandomSource& rng) override;

  // accessors
  unsigned max_tree_depth() const { return max_tree_depth_; }

private:
  struct Context;

  bool BuildTree(Context& context, unsigned depth, PhasePoint& z, PhasePoint& z_propose, Vector& p_sharp_beg, Vector& p_sharp_end, Vector& rho, Vector& p_beg, Vector& p_end,
                 double sign, double& log_sum_weight);

  // members
  unsigned max_tree_depth_;
  double   max_delta_h_;
};

}  // namespace niwa::mcmcs::gradient

#endif  // SOURCE_MCMCS_GRADIENT_NUTSTRANSITION_H_
