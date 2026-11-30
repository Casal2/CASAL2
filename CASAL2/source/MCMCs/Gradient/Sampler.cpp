/**
 * @file Sampler.cpp
 * @author Scott Rasmussen (scott.rasmussen@zaita.com)
 * @github https://github.com/Zaita
 * @date 27/11/2026
 * @section LICENSE
 *
 * Copyright Casal2 Project 2024 - https://github.com/Casal2/
 *
 */

// headers
#include "Sampler.h"

#include "StepSizeHeuristic.h"

// namespaces
namespace niwa::mcmcs::gradient {

Sampler::Sampler(TargetDensity& target, Transition& transition, RandomSource& rng, const SamplerSettings& settings) :
    target_(target),
    transition_(transition),
    rng_(rng),
    settings_(settings),
    metric_(target.dimension(), settings.metric_kind_),
    adapter_(target.dimension(), settings.num_warmup_, settings.target_accept_) {}

bool Sampler::Initialise(const Vector& y0) {
  iteration_  = 0;
  current_    = PhasePoint();
  current_.y_ = y0;
  current_.p_.assign(y0.size(), 0.0);
  if (y0.size() != target_.dimension() || EvaluateAt(target_, current_) != EvalStatus::kValid)
    return false;

  step_size_ = FindReasonableStepSize(target_, metric_, current_, settings_.initial_step_size_, rng_);
  adapter_.Restart(step_size_);
  return true;
}

TransitionInfo Sampler::Iterate() {
  TransitionInfo info = transition_.Step(current_, step_size_, target_, metric_, rng_);

  if (in_warmup()) {
    if (adapter_.Update(iteration_, info.accept_stat_, current_.y_, metric_, step_size_)) {
      step_size_ = FindReasonableStepSize(target_, metric_, current_, step_size_, rng_);
      adapter_.Restart(step_size_);
    }
    if (iteration_ + 1 == settings_.num_warmup_)
      step_size_ = adapter_.FinalStepSize();
  }

  ++iteration_;
  return info;
}

ChainResult RunChain(TargetDensity& target, Transition& transition, RandomSource& rng, const SamplerSettings& settings, const Vector& y0, unsigned num_samples) {
  ChainResult result;
  Sampler     sampler(target, transition, rng, settings);
  if (!sampler.Initialise(y0))
    return result;
  result.initialised_ = true;

  while (sampler.in_warmup()) sampler.Iterate();

  result.draws_.reserve(num_samples);
  result.infos_.reserve(num_samples);
  for (unsigned i = 0; i < num_samples; ++i) {
    result.infos_.push_back(sampler.Iterate());
    result.draws_.push_back(sampler.current().y_);
  }
  result.step_size_    = sampler.step_size();
  result.inverse_mass_ = sampler.metric().inverse_mass();
  return result;
}

}  // namespace niwa::mcmcs::gradient
