/**
 * @file DualAveraging.cpp
 * @author Scott Rasmussen (scott.rasmussen@zaita.com)
 * @github https://github.com/Zaita
 * @date 27/11/2026
 * @section LICENSE
 *
 * Copyright Casal2 Project 2024 - https://github.com/Casal2/
 *
 */

// headers
#include "DualAveraging.h"

#include <cmath>

// namespaces
namespace niwa::mcmcs::gradient {

DualAveraging::DualAveraging(double target_accept, double gamma, double t0, double kappa) : target_accept_(target_accept), gamma_(gamma), t0_(t0), kappa_(kappa) {}

void DualAveraging::Restart(double step_size) {
  mu_      = std::log(10.0 * step_size);
  s_bar_   = 0.0;
  x_bar_   = 0.0;
  counter_ = 0;
}

double DualAveraging::Learn(double accept_stat) {
  ++counter_;
  // Cap at 1 as Stan does. A NaN statistic counts as no acceptance, which shrinks the step size
  if (std::isnan(accept_stat))
    accept_stat = 0.0;
  else if (accept_stat > 1.0)
    accept_stat = 1.0;

  double count = static_cast<double>(counter_);
  double eta   = 1.0 / (count + t0_);
  s_bar_       = (1.0 - eta) * s_bar_ + eta * (target_accept_ - accept_stat);

  double x     = mu_ - s_bar_ * std::sqrt(count) / gamma_;
  double x_eta = std::pow(count, -kappa_);
  x_bar_       = (1.0 - x_eta) * x_bar_ + x_eta * x;
  return std::exp(x);
}

double DualAveraging::FinalStepSize() const {
  return std::exp(x_bar_);
}

}  // namespace niwa::mcmcs::gradient
