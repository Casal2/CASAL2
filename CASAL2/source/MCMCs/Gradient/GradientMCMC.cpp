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

#include <chrono>
#include <limits>
#include <cmath>
#include <sstream>

#include "../../DerivedQuantities/Age/BiomassIndex.h"
#include "../../DerivedQuantities/Manager.h"
#include "../../Estimates/Manager.h"
#include "../../GlobalConfiguration/GlobalConfiguration.h"
#include "../../Logging/Logging.h"
#include "../../Model/Managers.h"
#include "../../Model/Model.h"
#include "../../Reports/Manager.h"
#include "../../TimeVarying/Common/RandomDraw.h"
#include "../../TimeVarying/Common/RandomWalk.h"
#include "../../TimeVarying/Manager.h"
#include "../../Utilities/Math.h"
#include "../../Utilities/RandomNumberGenerator.h"
#include "AdolcGradientEngine.h"
#include "FiniteDifferenceEngine.h"
#include "ModelTargetDensity.h"
#include "RandomSource.h"
#include "Sampler.h"
#include "StepSizeHeuristic.h"

// namespaces
namespace niwa::mcmcs {

namespace math = niwa::utilities::math;
using gradient::Matrix;
using gradient::Vector;

using gradient::kMaxUnboundedValue;

namespace {
/**
 * The excursion used by the determinism check, and the largest |y| it may reach
 */
constexpr double kExcursion        = 1.0;
constexpr double kMaxExcursionValue = 30.0;
/**
 * A gradient element is flagged when |ad - fd| / max(1, |ad|) is above this
 */
constexpr double kGradientTolerance = 1e-4;

/**
 * @brief While a gradient sampler runs, the model tolerates invalid evaluations,
 * makes no random draws, and repeated warnings are suppressed. Restored on
 * destruction, including when a unit test's fatal error unwinds
 */
class SamplingScope {
public:
  explicit SamplingScope(shared_ptr<Model> model) : model_(model) {
    model_->set_tolerate_invalid_evaluations(true);
    model_->set_gradient_sampling(true);
    Logging::Instance().set_suppress_repeated_warnings(true);
  }
  ~SamplingScope() {
    model_->set_tolerate_invalid_evaluations(false);
    model_->set_gradient_sampling(false);
    model_->clear_invalid_evaluation();
    Logging::Instance().set_suppress_repeated_warnings(false);
  }

private:
  shared_ptr<Model> model_;
};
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

  /**
   * The density must be deterministic: the sampler's reversibility depends on it.
   * These time-varying types draw random numbers on every model run
   */
  for (TimeVarying* time_varying : model()->managers()->time_varying()->objects()) {
    if (dynamic_cast<timevarying::RandomDraw*>(time_varying) || dynamic_cast<timevarying::RandomWalk*>(time_varying))
      LOG_ERROR() << "The @time_varying block " << time_varying->label() << " draws random values on every model run, so the MCMC of type " << type_
                  << " cannot sample this model. The types " << PARAM_RANDOMDRAW << " and " << PARAM_RANDOMWALK << " are not supported with it";
  }
  for (DerivedQuantity* derived_quantity : model()->managers()->derived_quantity()->objects()) {
    auto biomass_index = dynamic_cast<derivedquantities::age::BiomassIndex*>(derived_quantity);
    if (biomass_index && biomass_index->distribution() != PARAM_NONE)
      LOG_INFO() << "The derived quantity " << derived_quantity->label() << " makes no random draw while the MCMC of type " << type_ << " samples (its "
                 << PARAM_DISTRIBUTION << " is treated as " << PARAM_NONE << ")";
  }
}

/**
 * @brief The density to sample: the model, in the unbounded space of the free estimates
 */
std::unique_ptr<gradient::TargetDensity> GradientMCMC::CreateTargetDensity() {
#ifdef TESTMODE
  if (test_target_factory_)
    return test_target_factory_(*this);
#endif
  return CreateModelTargetDensity();
}

/**
 * @brief The model target density, with ADOL-C gradients (or finite differences in the unit tests)
 */
std::unique_ptr<gradient::TargetDensity> GradientMCMC::CreateModelTargetDensity() {
  std::unique_ptr<gradient::GradientEngine> engine;
#ifdef USE_ADOLC
  engine = std::make_unique<gradient::AdolcGradientEngine>();
#elif defined(TESTMODE)
  engine = std::make_unique<gradient::FiniteDifferenceEngine>();
#endif
  if (!engine)
    return nullptr;

  return std::make_unique<gradient::ModelTargetDensity>(model(), estimates_, free_indices_, lower_bounds_, upper_bounds_, start_values_, std::move(engine));
}

/**
 * @brief Start-of-chain checks of the target
 *
 * 1. Determinism. log p and its gradient at y0 must be identical before and
 *    after an evaluation somewhere else. This catches random draws and any
 *    state carried from one model run to the next, which would bias the chain
 *    without any other sign.
 * 2. Gradient. Each element is compared with a central difference of log p.
 *    A disagreement usually means a derivative is lost in the model code (a
 *    value converted to double), or a kink at y0.
 */
void GradientMCMC::CheckTarget(gradient::TargetDensity& target, const Vector& y0) {
  auto start = std::chrono::steady_clock::now();
  auto label = [&](unsigned k) { return estimates_[free_indices_[k]]->parameter(); };

  gradient::Evaluation first = target.Evaluate(y0);
  if (first.status_ != gradient::EvalStatus::kValid || !std::isfinite(first.log_density_) || first.gradient_.size() != y0.size()) {
    string reason = model()->invalid_evaluation_reason();
    LOG_FATAL() << "The MCMC of type " << type_ << " could not evaluate the objective function and its gradient at the start point"
                << (reason.empty() ? string("") : ": " + reason);
  }

  Vector excursion = y0;
  for (double& value : excursion) value = std::fmin(kMaxExcursionValue, std::fmax(-kMaxExcursionValue, value + kExcursion));
  target.Evaluate(excursion);

  gradient::Evaluation second = target.Evaluate(y0);
  bool                 same   = second.status_ == first.status_ && second.log_density_ == first.log_density_ && second.gradient_.size() == first.gradient_.size();
  string               differs;
  if (!same) {
    differs = "the objective function (" + std::to_string(first.log_density_) + " then " + std::to_string(second.log_density_) + ")";
  } else {
    for (unsigned k = 0; k < first.gradient_.size(); ++k) {
      if (first.gradient_[k] != second.gradient_[k]) {
        differs = "the gradient for " + label(k);
        break;
      }
    }
  }
  if (!differs.empty())
    LOG_FATAL() << "The MCMC of type " << type_ << " requires the objective function to be the same every time it is evaluated at the same point. At the start point, "
                << differs << " changed after the model was run at another point. Likely causes are random draws during the model run (e.g. projections or "
                << "random time-varying parameters) or values carried from one model run to the next";

  gradient_check_flags_ = 0;
  for (unsigned k = 0; k < y0.size(); ++k) {
    double ad         = first.gradient_[k];
    double best_error = std::numeric_limits<double>::infinity();
    double best_fd    = std::nan("");
    for (double relative_step : {1e-4, 1e-6}) {
      double h     = relative_step * std::fmax(1.0, std::fabs(y0[k]));
      Vector point = y0;
      point[k]     = y0[k] + h;
      auto plus    = target.Evaluate(point);
      point[k]     = y0[k] - h;
      auto minus   = target.Evaluate(point);
      if (plus.status_ != gradient::EvalStatus::kValid || minus.status_ != gradient::EvalStatus::kValid)
        continue;
      double fd    = (plus.log_density_ - minus.log_density_) / (2.0 * h);
      double error = std::fabs(ad - fd) / std::fmax(1.0, std::fabs(ad));
      if (error < best_error) {
        best_error = error;
        best_fd    = fd;
      }
    }
    if (!(best_error <= kGradientTolerance)) {
      ++gradient_check_flags_;
      LOG_WARNING() << "The MCMC of type " << type_ << " gradient check: the derivative for " << label(k) << " is " << ad
                    << ", but a finite difference gives " << best_fd << ". The derivative may be lost in the model code, or the objective function may have a kink "
                    << "or discontinuity at the start point. Sampling will be less efficient for this parameter";
    }
  }

  // Leave the model at y0
  target.Evaluate(y0);

  double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
  LOG_INFO() << "MCMC " << type_ << " start-of-chain checks passed: the objective function is deterministic. The gradient check flagged " << gradient_check_flags_ << " of "
             << y0.size() << " parameters (" << seconds << " seconds)";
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

  SamplingScope sampling_scope(model());

  std::unique_ptr<gradient::TargetDensity> target = CreateTargetDensity();
  if (!target)
    LOG_CODE_ERROR() << "No target density is available for the MCMC of type " << type_ << " in this build";
  if (target->dimension() != free_indices_.size())
    LOG_CODE_ERROR() << "The target dimension (" << target->dimension() << ") does not match the number of free estimates (" << free_indices_.size() << ")";
  auto* model_target = dynamic_cast<gradient::ModelTargetDensity*>(target.get());

  if (check_gradient_)
    CheckTarget(*target, y0);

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

  if (!sampler.Initialise(y0)) {
    string reason = model_target ? model_target->last_invalid_reason() : "";
    LOG_FATAL() << "The MCMC of type " << type_ << " could not evaluate the objective function and its gradient at the start point"
                << (reason.empty() ? string("") : ": " + reason);
  }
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
  if (model_target && !model_target->invalid_counts().empty()) {
    std::ostringstream counts;
    for (auto& [reason, count] : model_target->invalid_counts()) counts << "\n  " << count << ": " << reason;
    LOG_INFO() << "MCMC " << type_ << " trial points that could not be evaluated (each ends its trajectory, as a divergence), by reason, out of "
               << model_target->evaluations() << " evaluations:" << counts.str();
  }
  LOG_INFO() << "MCMC execution complete";
}

}  // namespace niwa::mcmcs

#endif  // USE_ADOLC || (TESTMODE && !USE_AUTODIFF)
