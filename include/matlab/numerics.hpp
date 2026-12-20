// matlab++ — analyse numérique de base (EDO, intégrales, zéros)
#pragma once

#include <functional>

#include "core.hpp"

namespace matlab {

// ---------------------------------------------------------------- ode45
// [t, y] = ode45(f, tspan, y0)  ->  auto sol = ode45(f, tspan, y0);
//   f(t, y) renvoie dy/dt (vec).
//   tspan = {t0, tf}  : sortie à chaque pas accepté
//   tspan = {t0, t1, ..., tf} (plus de 2 valeurs) : sortie exactement à ces instants
//   sol.t : vecteur colonne des temps ;  sol.y : une LIGNE par instant (comme MATLAB)
struct OdeOpts {
  double RelTol = 1e-3;     // valeurs par défaut de MATLAB
  double AbsTol = 1e-6;
  double InitialStep = 0;   // 0 = automatique
  double MaxStep = 0;       // 0 = |tf - t0| / 10
};
struct OdeSolution {
  vec t;
  mat y;
  int nsteps = 0, nfailed = 0, nfevals = 0;
};
using OdeFun = std::function<vec(double, const vec&)>;
OdeSolution ode45(const OdeFun& f, const vec& tspan, const vec& y0, const OdeOpts& opts = {});

// ---------------------------------------------------------------- integral
// q = integral(f, a, b) : Gauss-Kronrod adaptatif (a, b peuvent être ±inf)
double integral(const std::function<double(double)>& f, double a, double b,
                double AbsTol = 1e-10, double RelTol = 1e-6);

// ---------------------------------------------------------------- fzero
// x = fzero(f, x0)       : cherche un changement de signe autour de x0
// x = fzero(f, {a, b})   : f(a) et f(b) de signes opposés (méthode de Brent)
double fzero(const std::function<double(double)>& f, double x0, double tol = 1e-14);
double fzero(const std::function<double(double)>& f, const vec& ab, double tol = 1e-14);

}  // namespace matlab
