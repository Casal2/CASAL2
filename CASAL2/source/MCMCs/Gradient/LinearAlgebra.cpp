/**
 * @file LinearAlgebra.cpp
 * @author Scott Rasmussen (scott.rasmussen@zaita.com)
 * @github https://github.com/Zaita
 * @date 27/11/2026
 * @section LICENSE
 *
 * Copyright Casal2 Project 2024 - https://github.com/Casal2/
 *
 */

// headers
#include "LinearAlgebra.h"

#include <cmath>

// namespaces
namespace niwa::mcmcs::gradient {

Matrix Identity(unsigned n) {
  Matrix result(n, Vector(n, 0.0));
  for (unsigned i = 0; i < n; ++i) result[i][i] = 1.0;
  return result;
}

double Dot(const Vector& a, const Vector& b) {
  double result = 0.0;
  for (size_t i = 0; i < a.size(); ++i) result += a[i] * b[i];
  return result;
}

Vector Add(const Vector& a, const Vector& b) {
  Vector result(a);
  AddInPlace(result, b);
  return result;
}

void AddInPlace(Vector& a, const Vector& b) {
  for (size_t i = 0; i < a.size(); ++i) a[i] += b[i];
}

Vector MatVec(const Matrix& a, const Vector& x) {
  Vector result(a.size(), 0.0);
  for (size_t i = 0; i < a.size(); ++i) result[i] = Dot(a[i], x);
  return result;
}

bool Cholesky(const Matrix& a, Matrix& l) {
  const size_t n = a.size();
  for (const auto& row : a) {
    if (row.size() != n)
      return false;
  }
  for (size_t i = 0; i < n; ++i) {
    for (size_t j = 0; j < i; ++j) {
      // Allow for rounding in matrices built by accumulation
      double scale = std::fabs(a[i][j]) + std::fabs(a[j][i]);
      if (!std::isfinite(a[i][j]) || std::fabs(a[i][j] - a[j][i]) > 1e-10 * (scale > 1.0 ? scale : 1.0))
        return false;
    }
  }

  l.assign(n, Vector(n, 0.0));
  for (size_t j = 0; j < n; ++j) {
    double sum = a[j][j];
    for (size_t k = 0; k < j; ++k) sum -= l[j][k] * l[j][k];
    if (!(sum > 0.0) || !std::isfinite(sum))
      return false;
    l[j][j] = std::sqrt(sum);
    for (size_t i = j + 1; i < n; ++i) {
      double s = a[i][j];
      for (size_t k = 0; k < j; ++k) s -= l[i][k] * l[j][k];
      l[i][j] = s / l[j][j];
    }
  }
  return true;
}

Vector SolveLower(const Matrix& l, const Vector& b) {
  const size_t n = b.size();
  Vector       x(n, 0.0);
  for (size_t i = 0; i < n; ++i) {
    double sum = b[i];
    for (size_t k = 0; k < i; ++k) sum -= l[i][k] * x[k];
    x[i] = sum / l[i][i];
  }
  return x;
}

Vector SolveLowerTranspose(const Matrix& l, const Vector& b) {
  const size_t n = b.size();
  Vector       x(n, 0.0);
  for (size_t ii = n; ii > 0; --ii) {
    size_t i   = ii - 1;
    double sum = b[i];
    for (size_t k = i + 1; k < n; ++k) sum -= l[k][i] * x[k];
    x[i] = sum / l[i][i];
  }
  return x;
}

}  // namespace niwa::mcmcs::gradient
