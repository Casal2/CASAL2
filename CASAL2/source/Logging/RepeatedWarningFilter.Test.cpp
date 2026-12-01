/**
 * @file RepeatedWarningFilter.Test.cpp
 * @author Scott Rasmussen (scott.rasmussen@zaita.com)
 * @github https://github.com/Zaita
 * @date 01/12/2026
 * @section LICENSE
 *
 * Copyright Casal2 Project 2024 - https://github.com/Casal2/
 *
 * @section DESCRIPTION
 *
 * The filter that bounds warning growth while a gradient-based MCMC runs the
 * model many thousands of times
 */
#ifdef TESTMODE

// headers
#include <gtest/gtest.h>

#include "Logging.h"

// namespaces
namespace niwa {

/**
 * The first warning from each source location is kept; repeats are counted
 */
TEST(Logging_RepeatedWarningFilter, KeepsFirstWarningPerLocation) {
  RepeatedWarningFilter filter;
  EXPECT_TRUE(filter.Accept("Nuisance.cpp", 150));
  EXPECT_FALSE(filter.Accept("Nuisance.cpp", 150));
  EXPECT_FALSE(filter.Accept("Nuisance.cpp", 150));
  EXPECT_TRUE(filter.Accept("Nuisance.cpp", 151));
  EXPECT_TRUE(filter.Accept("TagByLength.cpp", 150));
  EXPECT_EQ(2u, filter.suppressed());
}

/**
 * Past the cap on distinct locations, nothing more is kept
 */
TEST(Logging_RepeatedWarningFilter, CapsDistinctLocations) {
  RepeatedWarningFilter filter(3);
  for (unsigned line = 1; line <= 3; ++line) EXPECT_TRUE(filter.Accept("a.cpp", line));
  for (unsigned line = 4; line <= 10; ++line) EXPECT_FALSE(filter.Accept("a.cpp", line));
  EXPECT_FALSE(filter.Accept("a.cpp", 1));
  EXPECT_EQ(8u, filter.suppressed());

  filter.Clear();
  EXPECT_EQ(0u, filter.suppressed());
  EXPECT_TRUE(filter.Accept("a.cpp", 10));
}

}  // namespace niwa
#endif  // TESTMODE
