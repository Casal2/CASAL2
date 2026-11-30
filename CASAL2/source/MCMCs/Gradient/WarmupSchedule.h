/**
 * @file WarmupSchedule.h
 * @author Scott Rasmussen (scott.rasmussen@zaita.com)
 * @github https://github.com/Zaita
 * @date 27/11/2026
 * @section LICENSE
 *
 * Copyright Casal2 Project 2024 - https://github.com/Casal2/
 *
 * @section DESCRIPTION
 *
 * Stan's windowed warmup layout. Iterations are 0-based.
 *
 *   [ init buffer | slow window | 2x | 4x | ... | term buffer ]
 *
 * The step size adapts throughout. Draws inside the slow windows feed the
 * metric estimate, which is replaced at the end of each window. The last slow
 * window is stretched to meet the term buffer when the next doubling would
 * not fit.
 */
#ifndef SOURCE_MCMCS_GRADIENT_WARMUPSCHEDULE_H_
#define SOURCE_MCMCS_GRADIENT_WARMUPSCHEDULE_H_

// headers
#include <vector>

// namespaces
namespace niwa::mcmcs::gradient {

/**
 * @brief Class definition
 */
class WarmupSchedule {
public:
  // methods
  explicit WarmupSchedule(unsigned num_warmup, unsigned init_buffer = 75, unsigned term_buffer = 50, unsigned base_window = 25);
  bool InMetricWindow(unsigned iteration) const;
  bool EndOfMetricWindow(unsigned iteration) const;

  // accessors
  unsigned                     num_warmup() const { return num_warmup_; }
  bool                         adapts_metric() const { return adapts_metric_; }
  unsigned                     init_buffer() const { return init_buffer_; }
  unsigned                     term_buffer() const { return term_buffer_; }
  unsigned                     base_window() const { return base_window_; }
  const std::vector<unsigned>& window_ends() const { return window_ends_; }

private:
  // members
  unsigned              num_warmup_;
  unsigned              init_buffer_;
  unsigned              term_buffer_;
  unsigned              base_window_;
  bool                  adapts_metric_ = true;
  std::vector<unsigned> window_ends_;
};

}  // namespace niwa::mcmcs::gradient

#endif  // SOURCE_MCMCS_GRADIENT_WARMUPSCHEDULE_H_
