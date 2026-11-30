/**
 * @file StepSizeHeuristic.h
 * @author Scott Rasmussen (scott.rasmussen@zaita.com)
 * @github https://github.com/Zaita
 * @date 27/11/2026
 * @section LICENSE
 *
 * Copyright Casal2 Project 2024 - https://github.com/Casal2/
 *
 * @section DESCRIPTION
 *
 * Initial step size search (Hoffman and Gelman 2014, Algorithm 4, in Stan's
 * form). Doubles or halves the step size until the acceptance probability of a
 * single leapfrog step from start crosses 0.8, drawing fresh momentum each try.
 */
#ifndef SOURCE_MCMCS_GRADIENT_STEPSIZEHEURISTIC_H_
#define SOURCE_MCMCS_GRADIENT_STEPSIZEHEURISTIC_H_

// headers
#include "Leapfrog.h"
#include "RandomSource.h"

// namespaces
namespace niwa::mcmcs::gradient {

constexpr double kMinStepSize = 1e-12;
constexpr double kMaxStepSize = 1e7;

/**
 * @brief Find a reasonable starting step size.
 *
 * @param start A valid, evaluated point. Not modified
 * @param step_size Starting guess. Replaced by 1 if not positive and finite
 * @return The step size, clamped to [kMinStepSize, kMaxStepSize]. A result at either limit means the
 * search failed (a flat target, or a start point where every step is invalid)
 */
double FindReasonableStepSize(TargetDensity& target, const Metric& metric, const PhasePoint& start, double step_size, RandomSource& rng);

}  // namespace niwa::mcmcs::gradient

#endif  // SOURCE_MCMCS_GRADIENT_STEPSIZEHEURISTIC_H_
