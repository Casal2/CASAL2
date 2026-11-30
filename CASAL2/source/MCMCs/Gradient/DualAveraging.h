/**
 * @file DualAveraging.h
 * @author Scott Rasmussen (scott.rasmussen@zaita.com)
 * @github https://github.com/Zaita
 * @date 27/11/2026
 * @section LICENSE
 *
 * Copyright Casal2 Project 2024 - https://github.com/Casal2/
 *
 * @section DESCRIPTION
 *
 * Nesterov dual averaging of the log step size towards a target acceptance
 * statistic (Hoffman and Gelman 2014, Algorithm 5), with Stan's defaults.
 */
#ifndef SOURCE_MCMCS_GRADIENT_DUALAVERAGING_H_
#define SOURCE_MCMCS_GRADIENT_DUALAVERAGING_H_

// namespaces
namespace niwa::mcmcs::gradient {

/**
 * @brief Class definition
 */
class DualAveraging {
public:
  // methods
  explicit DualAveraging(double target_accept, double gamma = 0.05, double t0 = 10.0, double kappa = 0.75);
  void   Restart(double step_size);  // mu = log(10 * step_size)
  double Learn(double accept_stat);  // returns the step size to use next
  double FinalStepSize() const;      // exp(x_bar)
  double target_accept() const { return target_accept_; }

private:
  // members
  double   target_accept_;
  double   gamma_;
  double   t0_;
  double   kappa_;
  double   mu_      = 0.0;
  double   s_bar_   = 0.0;
  double   x_bar_   = 0.0;
  unsigned counter_ = 0;
};

}  // namespace niwa::mcmcs::gradient

#endif  // SOURCE_MCMCS_GRADIENT_DUALAVERAGING_H_
