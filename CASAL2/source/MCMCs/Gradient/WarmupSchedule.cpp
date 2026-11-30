/**
 * @file WarmupSchedule.cpp
 * @author Scott Rasmussen (scott.rasmussen@zaita.com)
 * @github https://github.com/Zaita
 * @date 27/11/2026
 * @section LICENSE
 *
 * Copyright Casal2 Project 2024 - https://github.com/Casal2/
 *
 */

// headers
#include "WarmupSchedule.h"

#include <algorithm>

// namespaces
namespace niwa::mcmcs::gradient {

/**
 * @brief Build the window layout, following Stan's windowed_adaptation
 *
 * Fewer than 20 warmup iterations: the metric is not adapted (step size only).
 * Buffers that do not fit: 15% initial buffer, 10% terminal buffer and one slow window between them.
 */
WarmupSchedule::WarmupSchedule(unsigned num_warmup, unsigned init_buffer, unsigned term_buffer, unsigned base_window) :
    num_warmup_(num_warmup), init_buffer_(init_buffer), term_buffer_(term_buffer), base_window_(base_window) {
  if (num_warmup_ < 20) {
    adapts_metric_ = false;
    return;
  }

  if (init_buffer_ + base_window_ + term_buffer_ > num_warmup_) {
    init_buffer_ = static_cast<unsigned>(0.15 * num_warmup_);
    term_buffer_ = static_cast<unsigned>(0.1 * num_warmup_);
    base_window_ = num_warmup_ - (init_buffer_ + term_buffer_);
  }

  const unsigned last = num_warmup_ - term_buffer_ - 1;
  unsigned       size = base_window_;
  unsigned       next = std::min(init_buffer_ + size - 1, last);
  while (true) {
    window_ends_.push_back(next);
    if (next == last)
      break;
    size *= 2;
    next += size;
    if (next != last && next + 2 * size >= last + 1)
      next = last;
  }
}

/**
 * @brief Whether the draw at this iteration contributes to the metric estimate
 */
bool WarmupSchedule::InMetricWindow(unsigned iteration) const {
  return adapts_metric_ && iteration >= init_buffer_ && iteration < num_warmup_ - term_buffer_;
}

/**
 * @brief Whether the metric is replaced after this iteration
 */
bool WarmupSchedule::EndOfMetricWindow(unsigned iteration) const {
  return adapts_metric_ && std::find(window_ends_.begin(), window_ends_.end(), iteration) != window_ends_.end();
}

}  // namespace niwa::mcmcs::gradient
