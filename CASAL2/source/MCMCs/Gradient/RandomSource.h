/**
 * @file RandomSource.h
 * @author Scott Rasmussen (scott.rasmussen@zaita.com)
 * @github https://github.com/Zaita
 * @date 27/11/2026
 * @section LICENSE
 *
 * Copyright Casal2 Project 2024 - https://github.com/Casal2/
 *
 * @section DESCRIPTION
 *
 * Random numbers for the gradient sampler kernel.
 *
 * The kernel takes its randomness through this interface rather than from
 * utilities::RandomNumberGenerator. That singleton records every value it
 * draws, which grows without limit over the millions of draws a NUTS chain
 * makes, and a local stream lets unit tests run reproducibly in isolation.
 */
#ifndef SOURCE_MCMCS_GRADIENT_RANDOMSOURCE_H_
#define SOURCE_MCMCS_GRADIENT_RANDOMSOURCE_H_

// headers
#include <boost/random/mersenne_twister.hpp>
#include <boost/random/normal_distribution.hpp>
#include <boost/random/uniform_01.hpp>

// namespaces
namespace niwa::mcmcs::gradient {

/**
 * @brief Interface for the kernel's random numbers
 */
class RandomSource {
public:
  virtual ~RandomSource()  = default;
  virtual double normal()  = 0;  // standard normal
  virtual double uniform() = 0;  // uniform on [0, 1)
};

/**
 * @brief Self-contained Mersenne Twister stream. Boost distributions give the
 * same sequence on every platform for a given seed
 */
class Mt19937RandomSource : public RandomSource {
public:
  explicit Mt19937RandomSource(unsigned seed) : generator_(seed) {}
  double normal() override { return normal_(generator_); }
  double uniform() override { return uniform_(generator_); }

private:
  boost::random::mt19937                     generator_;
  boost::random::normal_distribution<double> normal_{0.0, 1.0};
  boost::random::uniform_01<double>          uniform_;
};

}  // namespace niwa::mcmcs::gradient

#endif  // SOURCE_MCMCS_GRADIENT_RANDOMSOURCE_H_
