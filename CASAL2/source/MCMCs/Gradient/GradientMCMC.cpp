/**
 * @file GradientMCMC.cpp
 * @author Scott Rasmussen (scott.rasmussen@zaita.com)
 * @github https://github.com/Zaita
 * @date 30/11/2026
 * @section LICENSE
 *
 * Copyright Casal2 Project 2024 - https://github.com/Casal2/
 *
 */
#if defined(USE_ADOLC) || (defined(TESTMODE) && !defined(USE_AUTODIFF))

// headers
#include "GradientMCMC.h"

#include <cmath>

#include "../../Estimates/Manager.h"
#include "../../GlobalConfiguration/GlobalConfiguration.h"
#include "../../Model/Managers.h"
#include "../../Model/Model.h"
#include "../../Reports/Manager.h"
#include "../../Utilities/Math.h"
#include "../../Utilities/RandomNumberGenerator.h"
#include "RandomSource.h"
#include "Sampler.h"
#include "StepSizeHeuristic.h"

// namespaces
namespace niwa::mcmcs {

namespace math = niwa::utilities::math;
using gradient::Matrix;
using gradient::Vector;

namespace {
/**
 * |y| above this is within about 1e-16 (relative to the range) of a bound
 */
constexpr double kMaxUnboundedValue = 36.0;
}  // namespace

#ifdef TESTMODE
GradientMCMC::TargetFactory GradientMCMC::test_target_factory_ = nullptr;
#endif

/**
 * @brief Constructor
 */
GradientMCMC::GradientMCMC(shared_ptr<Model> model) : MCMC(model) {
  // clang-format off
  parameters_.Bind<double>(PARAM_TARGET_ACCEPTANCE, &target_acceptance_, "The target mean acceptance statistic for step size adaptation during burn_in")
    ->set_default_value(0.8);
  parameters_.Bind<unsigned>(PARAM_MAX_TREE_DEPTH, &max_tree_depth_, "The maximum tree depth. A transition makes at most 2^max_tree_depth - 1 gradient evaluations")
    ->set_default_value(10u);
  parameters_.Bind<string>(PARAM_METRIC, &metric_, "The form of the metric (mass matrix) adapted during burn_in")
    ->set_default_value(PARAM_DENSE)
    ->set_allowed_values({PARAM_DENSE, PARAM_DIAG});
  parameters_.Bind<bool>(PARAM_CHECK_GRADIENT, &check_gradient_, "Check the gradient and determinism of the target at the start of the chain")
    ->set_default_value(true);
  // clang-format on
}

/**
 * @brief Validate the gradient sampler parameters
 *
 * burn_in is the warmup, when the step size and metric adapt, so it must be
 * positive. It must also leave at least one sampling iteration.
 */
void GradientMCMC::DoValidate() {
  if (burn_in_ == 0)
    LOG_ERROR_P(PARAM_BURN_IN) << "must be greater than zero for the MCMC of type " << type_ << ". It is the warmup, when the step size and metric adapt";
  if (burn_in_ >= length_)
    LOG_ERROR_P(PARAM_BURN_IN) << "(" << burn_in_ << ") must be less than " << PARAM_LENGTH << " (" << length_ << ") for the MCMC of type " << type_;
  if (!(target_acceptance_ > 0.0 && target_acceptance_ < 1.0))
    LOG_ERROR_P(PARAM_TARGET_ACCEPTANCE) << "(" << target_acceptance_ << ") must be between 0 and 1, exclusive";
  if (max_tree_depth_ < 1 || max_tree_depth_ > 30)
    LOG_ERROR_P(PARAM_MAX_TREE_DEPTH) << "(" << max_tree_depth_ << ") must be between 1 and 30";

  for (const char* parameter : {PARAM_STEP_SIZE, PARAM_ADAPT_STEPSIZE_AT, PARAM_ADAPT_STEPSIZE_METHOD, PARAM_ADAPT_COVARIANCE_AT, PARAM_PROPOSAL_DISTRIBUTION, PARAM_DF,
                                PARAM_MAX_CORRELATION, PARAM_COVARIANCE_ADJUSTMENT_METHOD, PARAM_CORRELATION_ADJUSTMENT_DIFF}) {
    if (parameters_.Get(parameter)->has_been_defined())
      LOG_WARNING() << parameters_.location(parameter) << " is not used by the MCMC of type " << type_ << " and will be ignored";
  }

  if (model()->global_configuration().resume_mcmc())
    LOG_FATAL() << "Resuming a chain (-R) is not yet supported for the MCMC of type " << type_ << ". Start a new chain instead";
}

/**
 * @brief Find the free estimates (those that are not mcmc_fixed)
 */
void GradientMCMC::DoBuild() {
  free_indices_.clear();
  lower_bounds_.clear();
  upper_bounds_.clear();
  for (unsigned i = 0; i < estimates_.size(); ++i) {
    lower_bounds_.push_back(AS_DOUBLE(estimates_[i]->lower_bound()));
    upper_bounds_.push_back(AS_DOUBLE(estimates_[i]->upper_bound()));
    if (!estimates_[i]->mcmc_fixed())
      free_indices_.push_back(i);
  }

  if (free_indices_.empty())
    LOG_FATAL() << "The MCMC of type " << type_ << " has no estimates to sample. They are all " << PARAM_MCMC_FIXED;
}

/**
 * @brief The density to sample. The model target is added in Phase 4 of the NUTS plan
 */
std::unique_ptr<gradient::TargetDensity> GradientMCMC::CreateTargetDensity() {
#ifdef TESTMODE
  if (test_target_factory_)
    return test_target_factory_(*this);
#endif
  return nullptr;
}

/**
 * @brief Map the free estimates to the unbounded space
 */
Vector GradientMCMC::ToUnbounded(const vector<double>& natural) const {
  Vector y(free_indices_.size(), 0.0);
  for (unsigned k = 0; k < free_indices_.size(); ++k) {
    unsigned i = free_indices_[k];
    y[k]       = math::scale_logit(natural[i], lower_bounds_[i], upper_bounds_[i]);
    if (!(std::fabs(y[k]) <= kMaxUnboundedValue)) {
      LOG_FATAL() << "The estimate " << estimates_[i]->parameter() << " (" << natural[i] << ") is at (or outside) a bound, so the MCMC of type " << type_
                  << " cannot move it. Set " << PARAM_START << " greater than zero and " << PARAM_PARAMETER_AT_BOUND << " to true to start it away from the bound";
    }
  }
  return y;
}

/**
 * @brief Natural values of every estimate for the unbounded point y
 */
vector<double> GradientMCMC::ToNatural(const Vector& y) const {
  vector<double> natural = start_values_;
  for (unsigned k = 0; k < free_indices_.size(); ++k) {
    unsigned i = free_indices_[k];
    natural[i] = math::unscale_logit(y[k], lower_bounds_[i], upper_bounds_[i]);
  }
  return natural;
}

/**
 * @brief Map the natural-space covariance of all estimates to the free estimates in y.
 * Sigma_y = D Sigma_x D, with D = diag(dy/dx) at y0.
 * @return an empty matrix if sigma_x does not cover every estimate
 */
Matrix GradientMCMC::StartingCovariance(const ublas::matrix<double>& sigma_x, const Vector& y0) const {
  if (sigma_x.size1() != estimates_.size() || sigma_x.size2() != estimates_.size())
    return Matrix();

  unsigned n = free_indices_.size();
  Vector   dy_dx(n, 0.0);
  for (unsigned k = 0; k < n; ++k) {
    unsigned i = free_indices_[k];
    dy_dx[k]   = 1.0 / math::unscale_logit_derivative(y0[k], lower_bounds_[i], upper_bounds_[i]);
  }

  Matrix sigma_y(n, Vector(n, 0.0));
  for (unsigned a = 0; a < n; ++a)
    for (unsigned b = 0; b < n; ++b) sigma_y[a][b] = dy_dx[a] * sigma_x(free_indices_[a], free_indices_[b]) * dy_dx[b];
  return sigma_y;
}

/**
 * @brief Run the chain
 *
 * This replaces MCMC::Execute, which builds the random walk proposal. The
 * steps are:
 *  1. the start point: the MPD, or a random start from its covariance when start > 0;
 *  2. the starting metric from the MPD covariance;
 *  3. warmup (burn_in iterations), adapting the step size and metric;
 *  4. sampling, recording every keep'th iteration in the chain and the reports.
 */
void GradientMCMC::Execute(shared_ptr<ThreadPool> thread_pool) {
  LOG_INFO() << "Starting MCMC " << type_;
  unsigned seed = model()->global_configuration().random_seed();
  utilities::RandomNumberGenerator::Instance().Reset(seed);  // used by GenerateRandomStart
  gradient::Mt19937RandomSource rng(seed);
  LOG_MEDIUM() << "Random number seed: " << seed;

  for (unsigned i = 0; i < estimates_.size(); ++i) candidates_[i] = AS_DOUBLE(estimates_[i]->value());
  start_values_ = candidates_;

  // The covariance from the MPD. BuildCovarianceMatrix() adjusts covariance_matrix_ in place for the random start
  ublas::matrix<double> mpd_covariance = covariance_matrix_;
  if (start_ > 0.0) {
    BuildCovarianceMatrix();
    if (!DoCholeskyDecomposition())
      LOG_FATAL() << "Cholesky decomposition failed. Cannot generate a random start for the MCMC";
    GenerateRandomStart();
    for (unsigned k : free_indices_) start_values_[k] = candidates_[k];
  }

  Vector y0 = ToUnbounded(start_values_);

  std::unique_ptr<gradient::TargetDensity> target = CreateTargetDensity();
  if (!target)
    LOG_FATAL() << "The model target density for the MCMC of type " << type_ << " is not yet implemented in this version of Casal2";
  if (target->dimension() != free_indices_.size())
    LOG_CODE_ERROR() << "The target dimension (" << target->dimension() << ") does not match the number of free estimates (" << free_indices_.size() << ")";

  std::unique_ptr<gradient::Transition> transition = CreateTransition();

  gradient::SamplerSettings settings;
  settings.num_warmup_    = burn_in_;
  settings.target_accept_ = target_acceptance_;
  settings.metric_kind_   = metric_ == PARAM_DIAG ? gradient::MetricKind::kDiag : gradient::MetricKind::kDense;
  gradient::Sampler sampler(*target, *transition, rng, settings);

  /**
   * Starting metric: the MPD covariance mapped to y. It comes from an approximate
   * Hessian, so it is only a starting guess. Fall back to its diagonal, then to
   * the identity
   */
  Matrix sigma_y = StartingCovariance(mpd_covariance, y0);
  if (sigma_y.empty()) {
    LOG_WARNING() << "No covariance matrix covering every estimate is available, so the MCMC of type " << type_ << " starts with an identity metric";
  } else if (!sampler.SetInitialCovariance(sigma_y)) {
    Matrix diagonal(sigma_y.size(), Vector(sigma_y.size(), 0.0));
    for (unsigned k = 0; k < sigma_y.size(); ++k) diagonal[k][k] = sigma_y[k][k];
    if (sampler.SetInitialCovariance(diagonal)) {
      LOG_WARNING() << "The MPD covariance matrix is not positive definite, so the MCMC of type " << type_ << " starts with its diagonal as the metric";
    } else {
      LOG_WARNING() << "The MPD covariance matrix and its diagonal are not positive definite, so the MCMC of type " << type_ << " starts with an identity metric";
    }
  }

  if (!sampler.Initialise(y0))
    LOG_FATAL() << "The MCMC of type " << type_ << " could not evaluate the target density at its start point";
  if (sampler.step_size() <= gradient::kMinStepSize || sampler.step_size() >= gradient::kMaxStepSize)
    LOG_FATAL() << "The MCMC of type " << type_ << " could not find a starting step size (" << sampler.step_size()
                << "). The objective function may be flat, or undefined around the start point";

  auto make_link = [&](unsigned iteration, const string& state, double acceptance, double acceptance_since_adapt) {
    const gradient::ScoreComponents& c = sampler.current().components_;
    return mcmc::ChainLink{.iteration_                   = iteration,
                           .mcmc_state_                  = state,
                           .score_                       = c.score_,
                           .likelihood_                  = c.likelihood_,
                           .prior_                       = c.prior_,
                           .penalty_                     = c.penalty_,
                           .additional_priors_           = c.additional_priors_,
                           .jacobians_                   = c.jacobians_,
                           .acceptance_rate_             = acceptance,
                           .acceptance_rate_since_adapt_ = acceptance_since_adapt,
                           .step_size_                   = sampler.step_size(),
                           .values_                      = ToNatural(sampler.current().y_)};
  };

  // The first link is the start point, matching the other MCMC types
  jumps_ = 1;
  chain_.push_back(make_link(1, PARAM_INITIALISATION, 0.0, 0.0));
  model()->managers()->report()->Execute(model(), State::kIterationComplete);

  divergences_         = 0;
  warmup_divergences_  = 0;
  max_tree_depth_hits_ = 0;
  if (length_ > 1) {
    double   sum_accept          = 0.0;
    double   sum_accept_sampling = 0.0;
    unsigned sampling_iterations = 0;

    for (jumps_ = 2; jumps_ <= length_; ++jumps_) {
      bool                     warmup = sampler.in_warmup();
      gradient::TransitionInfo info   = sampler.Iterate();

      sum_accept += info.accept_stat_;
      if (!warmup) {
        sum_accept_sampling += info.accept_stat_;
        ++sampling_iterations;
      }
      if (info.divergent_) {
        ++divergences_;
        if (warmup)
          ++warmup_divergences_;
      }
      if (info.tree_depth_ >= max_tree_depth_)
        ++max_tree_depth_hits_;

      if (jumps_ % keep_ == 0) {
        mcmc_state_                  = warmup ? PARAM_BURN_IN : PARAM_MCMC;
        double acceptance            = sum_accept / (double)(jumps_ - 1);
        double acceptance_since_adapt = sampling_iterations > 0 ? sum_accept_sampling / (double)sampling_iterations : 0.0;
        chain_.push_back(make_link(jumps_, mcmc_state_, acceptance, acceptance_since_adapt));
        model()->managers()->report()->Execute(model(), State::kIterationComplete);
      }
    }

    LOG_INFO() << "MCMC " << type_ << " finished. Step size after warmup: " << sampler.step_size() << ". Divergent transitions: " << divergences_ << " ("
               << warmup_divergences_ << " during " << PARAM_BURN_IN << "). Transitions at " << PARAM_MAX_TREE_DEPTH << ": " << max_tree_depth_hits_;
    if (divergences_ > warmup_divergences_)
      LOG_WARNING() << "The MCMC of type " << type_ << " had " << divergences_ - warmup_divergences_
                    << " divergent transitions after " << PARAM_BURN_IN << ". The samples may be biased. Increasing " << PARAM_TARGET_ACCEPTANCE << " may help";
  }

  final_step_size_ = sampler.step_size();
  LOG_INFO() << "MCMC execution complete";
}

}  // namespace niwa::mcmcs

#endif  // USE_ADOLC || (TESTMODE && !USE_AUTODIFF)
