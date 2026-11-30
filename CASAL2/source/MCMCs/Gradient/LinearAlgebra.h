/**
 * @file LinearAlgebra.h
 * @author Scott Rasmussen (scott.rasmussen@zaita.com)
 * @github https://github.com/Zaita
 * @date 27/11/2026
 * @section LICENSE
 *
 * Copyright Casal2 Project 2024 - https://github.com/Casal2/
 *
 * @section DESCRIPTION
 *
 * Small dense linear algebra helpers for the gradient sampler kernel.
 * Matrices are row-major vectors of rows.
 */
#ifndef SOURCE_MCMCS_GRADIENT_LINEARALGEBRA_H_
#define SOURCE_MCMCS_GRADIENT_LINEARALGEBRA_H_

// headers
#include <vector>

// namespaces
namespace niwa::mcmcs::gradient {

using Vector = std::vector<double>;
using Matrix = std::vector<std::vector<double>>;

Matrix Identity(unsigned n);
double Dot(const Vector& a, const Vector& b);
Vector Add(const Vector& a, const Vector& b);
void   AddInPlace(Vector& a, const Vector& b);
Vector MatVec(const Matrix& a, const Vector& x);

/**
 * @brief Lower Cholesky factor l of a, with a = l l'.
 * @return false if a is not square, symmetric positive definite and finite. l is then unspecified
 */
bool Cholesky(const Matrix& a, Matrix& l);

/**
 * @brief Solve l x = b for lower triangular l
 */
Vector SolveLower(const Matrix& l, const Vector& b);

/**
 * @brief Solve l' x = b for lower triangular l
 */
Vector SolveLowerTranspose(const Matrix& l, const Vector& b);

}  // namespace niwa::mcmcs::gradient

#endif  // SOURCE_MCMCS_GRADIENT_LINEARALGEBRA_H_
