/**
 * @file NutsTransition.cpp
 * @author Scott Rasmussen (scott.rasmussen@zaita.com)
 * @github https://github.com/Zaita
 * @date 27/11/2026
 * @section LICENSE
 *
 * Copyright Casal2 Project 2024 - https://github.com/Casal2/
 *
 * References:
 *   Hoffman, M.D. and Gelman, A. (2014). The No-U-Turn Sampler. JMLR 15: 1593-1623.
 *   Betancourt, M. (2017). A Conceptual Introduction to Hamiltonian Monte Carlo. arXiv:1701.02434.
 *   Stan: src/stan/mcmc/hmc/nuts/base_nuts.hpp (BSD-3-Clause). This file follows its structure.
 */

// headers
#include "NutsTransition.h"

#include <cmath>
#include <limits>

// namespaces
namespace niwa::mcmcs::gradient {

namespace {
constexpr double kNegInf = -std::numeric_limits<double>::infinity();

double LogSumExp(double a, double b) {
  if (a == kNegInf)
    return b;
  if (b == kNegInf)
    return a;
  double m = a > b ? a : b;
  return m + std::log(std::exp(a - m) + std::exp(b - m));
}

/**
 * @brief Generalised no-U-turn criterion: the trajectory keeps going while both
 * ends still move along the summed momentum rho
 */
bool Criterion(const Vector& p_sharp_minus, const Vector& p_sharp_plus, const Vector& rho) {
  return Dot(p_sharp_plus, rho) > 0 && Dot(p_sharp_minus, rho) > 0;
}
}  // namespace

/**
 * @brief State shared by one transition's tree building
 */
struct NutsTransition::Context {
  TargetDensity& target_;
  const Metric&  metric_;
  RandomSource&  rng_;
  double         step_size_;
  double         h0_             = 0.0;
  unsigned       n_leapfrog_     = 0;
  double         sum_metro_prob_ = 0.0;
  bool           divergent_      = false;
};

NutsTransition::NutsTransition(unsigned max_tree_depth, double max_delta_h) : max_tree_depth_(max_tree_depth), max_delta_h_(max_delta_h) {}

TransitionInfo NutsTransition::Step(PhasePoint& current, double step_size, TargetDensity& target, const Metric& metric, RandomSource& rng) {
  Context context{target, metric, rng, step_size};

  PhasePoint z = current;
  z.p_         = metric.SampleMomentum(rng);

  PhasePoint z_fwd     = z;  // forward end of the trajectory
  PhasePoint z_bck     = z;  // backward end of the trajectory
  PhasePoint z_sample  = z;
  PhasePoint z_propose = z;

  Vector p_sharp         = metric.Velocity(z.p_);
  Vector p_fwd_fwd       = z.p_;
  Vector p_sharp_fwd_fwd = p_sharp;
  Vector p_fwd_bck       = z.p_;
  Vector p_sharp_fwd_bck = p_sharp;
  Vector p_bck_fwd       = z.p_;
  Vector p_sharp_bck_fwd = p_sharp;
  Vector p_bck_bck       = z.p_;
  Vector p_sharp_bck_bck = p_sharp;

  Vector rho            = z.p_;
  double log_sum_weight = 0.0;  // log exp(H0 - H0)
  context.h0_           = Hamiltonian(z, metric);

  const size_t n     = z.p_.size();
  unsigned     depth = 0;
  while (depth < max_tree_depth_) {
    Vector rho_fwd(n, 0.0);
    Vector rho_bck(n, 0.0);
    bool   valid_subtree          = false;
    double log_sum_weight_subtree = kNegInf;

    if (rng.uniform() > 0.5) {
      // Extend forwards. The old tree becomes the backward part
      z               = z_fwd;
      rho_bck         = rho;
      p_bck_fwd       = p_fwd_bck;
      p_sharp_bck_fwd = p_sharp_fwd_bck;
      valid_subtree   = BuildTree(context, depth, z, z_propose, p_sharp_fwd_bck, p_sharp_fwd_fwd, rho_fwd, p_fwd_bck, p_fwd_fwd, 1.0, log_sum_weight_subtree);
      z_fwd           = z;
    } else {
      // Extend backwards. The old tree becomes the forward part
      z               = z_bck;
      rho_fwd         = rho;
      p_fwd_bck       = p_bck_fwd;
      p_sharp_fwd_bck = p_sharp_bck_fwd;
      valid_subtree   = BuildTree(context, depth, z, z_propose, p_sharp_bck_fwd, p_sharp_bck_bck, rho_bck, p_bck_fwd, p_bck_bck, -1.0, log_sum_weight_subtree);
      z_bck           = z;
    }

    if (!valid_subtree)
      break;
    ++depth;

    // Biased progressive sampling: favour the new subtree
    if (log_sum_weight_subtree > log_sum_weight) {
      z_sample = z_propose;
    } else {
      double accept_prob = std::exp(log_sum_weight_subtree - log_sum_weight);
      if (rng.uniform() < accept_prob)
        z_sample = z_propose;
    }
    log_sum_weight = LogSumExp(log_sum_weight, log_sum_weight_subtree);

    // U-turn across the whole trajectory, and across the merge
    rho          = Add(rho_bck, rho_fwd);
    bool persist = Criterion(p_sharp_bck_bck, p_sharp_fwd_fwd, rho);

    Vector rho_extended = Add(rho_bck, p_fwd_bck);
    persist             = persist && Criterion(p_sharp_bck_bck, p_sharp_fwd_bck, rho_extended);

    rho_extended = Add(rho_fwd, p_bck_fwd);
    persist      = persist && Criterion(p_sharp_bck_fwd, p_sharp_fwd_fwd, rho_extended);

    if (!persist)
      break;
  }

  current = z_sample;

  TransitionInfo info;
  info.tree_depth_     = depth;
  info.leapfrog_steps_ = context.n_leapfrog_;
  info.divergent_      = context.divergent_;
  info.accept_stat_    = context.n_leapfrog_ > 0 ? context.sum_metro_prob_ / static_cast<double>(context.n_leapfrog_) : 0.0;
  info.energy_         = Hamiltonian(current, metric);
  return info;
}

/**
 * @brief Build a subtree of 2^depth leapfrog steps from z in direction sign.
 *
 * @param z Integrator state. Moves to the far end of the subtree
 * @param z_propose Receives the subtree's sample
 * @param p_sharp_beg, p_beg Receive p_sharp and p at the subtree end nearest the existing tree
 * @param p_sharp_end, p_end Receive p_sharp and p at the far end
 * @param rho Accumulates the subtree's summed momentum
 * @param log_sum_weight Accumulates the log sum of exp(H0 - H) over the subtree
 * @return false if the subtree diverged or made a U-turn, in which case it is discarded
 */
bool NutsTransition::BuildTree(Context& context, unsigned depth, PhasePoint& z, PhasePoint& z_propose, Vector& p_sharp_beg, Vector& p_sharp_end, Vector& rho, Vector& p_beg,
                               Vector& p_end, double sign, double& log_sum_weight) {
  const size_t n = z.p_.size();

  if (depth == 0) {
    Leapfrog(context.target_, context.metric_, sign * context.step_size_, z);
    ++context.n_leapfrog_;

    double h = Hamiltonian(z, context.metric_);
    if (std::isnan(h))
      h = std::numeric_limits<double>::infinity();
    if (!(h - context.h0_ <= max_delta_h_))
      context.divergent_ = true;

    log_sum_weight = LogSumExp(log_sum_weight, context.h0_ - h);
    context.sum_metro_prob_ += (context.h0_ - h > 0) ? 1.0 : std::exp(context.h0_ - h);

    z_propose   = z;
    p_sharp_beg = context.metric_.Velocity(z.p_);
    p_sharp_end = p_sharp_beg;
    AddInPlace(rho, z.p_);
    p_beg = z.p_;
    p_end = p_beg;
    return !context.divergent_;
  }

  // First half of the subtree
  double log_sum_weight_init = kNegInf;
  Vector p_init_end(n, 0.0);
  Vector p_sharp_init_end(n, 0.0);
  Vector rho_init(n, 0.0);
  if (!BuildTree(context, depth - 1, z, z_propose, p_sharp_beg, p_sharp_init_end, rho_init, p_beg, p_init_end, sign, log_sum_weight_init))
    return false;

  // Second half
  PhasePoint z_propose_final      = z;
  double     log_sum_weight_final = kNegInf;
  Vector     p_final_beg(n, 0.0);
  Vector     p_sharp_final_beg(n, 0.0);
  Vector     rho_final(n, 0.0);
  if (!BuildTree(context, depth - 1, z, z_propose_final, p_sharp_final_beg, p_sharp_end, rho_final, p_final_beg, p_end, sign, log_sum_weight_final))
    return false;

  // Uniform progressive sampling between the halves
  double log_sum_weight_subtree = LogSumExp(log_sum_weight_init, log_sum_weight_final);
  log_sum_weight                = LogSumExp(log_sum_weight, log_sum_weight_subtree);
  if (log_sum_weight_final > log_sum_weight_subtree) {
    z_propose = z_propose_final;
  } else {
    double accept_prob = std::exp(log_sum_weight_final - log_sum_weight_subtree);
    if (context.rng_.uniform() < accept_prob)
      z_propose = z_propose_final;
  }

  Vector rho_subtree = Add(rho_init, rho_final);
  AddInPlace(rho, rho_subtree);

  bool persist = Criterion(p_sharp_beg, p_sharp_end, rho_subtree);

  Vector rho_extended = Add(rho_init, p_final_beg);
  persist             = persist && Criterion(p_sharp_beg, p_sharp_final_beg, rho_extended);

  rho_extended = Add(rho_final, p_init_end);
  persist      = persist && Criterion(p_sharp_init_end, p_sharp_end, rho_extended);

  return persist;
}

}  // namespace niwa::mcmcs::gradient
