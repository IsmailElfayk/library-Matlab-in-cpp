// ode45 (Dormand-Prince 5(4) + sortie dense), integral (Gauss-Kronrod 7-15 adaptatif), fzero (Brent)
#include "matlab/numerics.hpp"

#include <algorithm>
#include <cmath>
#include <queue>
#include <stdexcept>

namespace matlab {

// =================================================================== ode45
OdeSolution ode45(const OdeFun& f, const vec& tspan, const vec& y0, const OdeOpts& o) {
  if (tspan.n_elem < 2) throw std::invalid_argument("ode45 : tspan doit contenir au moins 2 valeurs");
  const double t0 = tspan(0), tf = tspan(tspan.n_elem - 1);
  const double dir = (tf > t0) ? 1.0 : -1.0;
  const bool fixed_out = tspan.n_elem > 2;
  const double rtol = std::max(o.RelTol, 100 * datum::eps), atol = o.AbsTol;
  const double threshold = atol / rtol;
  const double hmax = (o.MaxStep > 0) ? o.MaxStep : std::abs(tf - t0) / 10.0;
  const int refine = 4;  // comme MATLAB

  // Coefficients de Dormand-Prince
  const double c2 = 1. / 5, c3 = 3. / 10, c4 = 4. / 5, c5 = 8. / 9;
  const double a21 = 1. / 5;
  const double a31 = 3. / 40, a32 = 9. / 40;
  const double a41 = 44. / 45, a42 = -56. / 15, a43 = 32. / 9;
  const double a51 = 19372. / 6561, a52 = -25360. / 2187, a53 = 64448. / 6561, a54 = -212. / 729;
  const double a61 = 9017. / 3168, a62 = -355. / 33, a63 = 46732. / 5247, a64 = 49. / 176, a65 = -5103. / 18656;
  const double a71 = 35. / 384, a73 = 500. / 1113, a74 = 125. / 192, a75 = -2187. / 6784, a76 = 11. / 84;
  const double e1 = 71. / 57600, e3 = -71. / 16695, e4 = 71. / 1920, e5 = -17253. / 339200, e6 = 22. / 525,
               e7 = -1. / 40;
  const double d1 = -12715105075. / 11282082432., d3 = 87487479700. / 32700410799., d4 = -10690763975. / 1880347072.,
               d5 = 701980252875. / 199316789632., d6 = -1453857185. / 822651844., d7 = 69997945. / 29380423.;

  OdeSolution sol;
  std::vector<double> T;
  std::vector<vec> Y;
  T.push_back(t0);
  Y.push_back(y0);
  size_t next_out = 1;

  double t = t0;
  vec y = y0;
  vec k1 = f(t, y);
  sol.nfevals = 1;
  if (k1.n_elem != y0.n_elem) throw std::invalid_argument("ode45 : f(t,y) doit renvoyer un vecteur de la taille de y0");

  // pas initial (heuristique MATLAB)
  double absh = std::min(hmax, std::abs(tf - t0));
  if (o.InitialStep > 0) {
    absh = std::min(absh, o.InitialStep);
  } else {
    const double rh = norm(k1 / arma::max(abs(y), vec(y.n_elem, fill::value(threshold))), "inf") /
                      (0.8 * std::pow(rtol, 0.2));
    if (absh * rh > 1) absh = 1.0 / rh;
  }
  absh = std::max(absh, 16 * datum::eps * std::abs(t));

  bool done = false;
  while (!done) {
    const double hmin = 16 * datum::eps * std::abs(t);
    absh = std::min(hmax, std::max(hmin, absh));
    double h = dir * absh;
    if (1.1 * absh >= std::abs(tf - t)) {
      h = tf - t;
      absh = std::abs(h);
      done = true;
    }
    bool nofailed = true;
    vec k2, k3, k4, k5, k6, k7, ynew;
    double tnew = t;
    while (true) {
      k2 = f(t + c2 * h, y + h * (a21 * k1));
      k3 = f(t + c3 * h, y + h * (a31 * k1 + a32 * k2));
      k4 = f(t + c4 * h, y + h * (a41 * k1 + a42 * k2 + a43 * k3));
      k5 = f(t + c5 * h, y + h * (a51 * k1 + a52 * k2 + a53 * k3 + a54 * k4));
      k6 = f(t + h, y + h * (a61 * k1 + a62 * k2 + a63 * k3 + a64 * k4 + a65 * k5));
      tnew = done ? tf : t + h;
      ynew = y + h * (a71 * k1 + a73 * k3 + a74 * k4 + a75 * k5 + a76 * k6);
      k7 = f(tnew, ynew);
      sol.nfevals += 6;

      const vec errv = h * (e1 * k1 + e3 * k3 + e4 * k4 + e5 * k5 + e6 * k6 + e7 * k7);
      const vec scale = arma::max(arma::max(abs(y), abs(ynew)), vec(y.n_elem, fill::value(threshold)));
      const double err = norm(errv / scale, "inf");

      if (err > rtol) {  // pas rejeté
        sol.nfailed++;
        if (absh <= hmin) throw std::runtime_error("ode45 : pas de temps trop petit (problème raide ? essayez un schéma implicite)");
        if (nofailed) {
          nofailed = false;
          absh = std::max(hmin, absh * std::max(0.1, 0.8 * std::pow(rtol / err, 0.2)));
        } else {
          absh = std::max(hmin, 0.5 * absh);
        }
        h = dir * absh;
        done = false;
        continue;
      }
      // pas accepté : sortie
      sol.nsteps++;
      const vec ydiff = ynew - y;
      const vec bspl = h * k1 - ydiff;
      const vec r5 = h * (d1 * k1 + d3 * k3 + d4 * k4 + d5 * k5 + d6 * k6 + d7 * k7);
      const vec r4 = ydiff - h * k7 - bspl;
      auto interp = [&](double ti) {
        const double s = (ti - t) / h, s1 = 1.0 - s;
        return vec(y + s * (ydiff + s1 * (bspl + s * (r4 + s1 * r5))));
      };
      if (fixed_out) {
        while (next_out < tspan.n_elem && dir * (tspan(next_out) - tnew) <= 0) {
          const double ti = tspan(next_out);
          T.push_back(ti);
          Y.push_back(ti == tnew ? ynew : interp(ti));
          ++next_out;
        }
      } else {
        for (int r = 1; r < refine; ++r) {
          const double ti = t + h * r / refine;
          T.push_back(ti);
          Y.push_back(interp(ti));
        }
        T.push_back(tnew);
        Y.push_back(ynew);
      }
      // nouveau pas
      double temp = 1.25 * std::pow(err / rtol, 0.2);
      if (nofailed) absh = (temp > 0.2) ? absh / temp : 5.0 * absh;
      break;
    }
    t = tnew;
    y = ynew;
    k1 = k7;  // FSAL
  }

  sol.t = vec(T);
  sol.y.set_size(T.size(), y0.n_elem);
  for (size_t i = 0; i < Y.size(); ++i) sol.y.row(i) = Y[i].t();
  return sol;
}

// =================================================================== integral
namespace {
const double xgk[8] = {0.991455371120812639206854697526329, 0.949107912342758524526189684047851,
                       0.864864423359769072789712788640926, 0.741531185599394439863864773280788,
                       0.586087235467691130294144845693013, 0.405845151377397166906606412076961,
                       0.207784955007898467600689403773245, 0.000000000000000000000000000000000};
const double wgk[8] = {0.022935322010529224963732008058970, 0.063092092629978553290700663189204,
                       0.104790010322250183839876322541518, 0.140653259715525918745189590510238,
                       0.169004726639267902826583426598550, 0.190350578064785409913256402421014,
                       0.204432940075298892414161999234649, 0.209482141084727828012999174891714};
const double wg[4] = {0.129484966168869693270611432679082, 0.279705391489276667901467771423780,
                      0.381830050505118944950369775488975, 0.417959183673469387755102040816327};

struct Seg {
  double a, b, q, err;
  bool operator<(const Seg& o) const { return err < o.err; }
};

Seg gk15(const std::function<double(double)>& g, double a, double b) {
  const double c = 0.5 * (a + b), hl = 0.5 * (b - a);
  const double fc = g(c);
  double resk = fc * wgk[7], resg = fc * wg[3];
  for (int j = 0; j < 7; ++j) {
    const double dx = hl * xgk[j];
    const double f1 = g(c - dx), f2 = g(c + dx);
    resk += wgk[j] * (f1 + f2);
    if (j % 2 == 1) resg += wg[j / 2] * (f1 + f2);
  }
  return {a, b, resk * hl, std::abs((resk - resg) * hl)};
}
}  // namespace

double integral(const std::function<double(double)>& f, double a, double b, double AbsTol, double RelTol) {
  if (a == b) return 0.0;
  if (a > b) return -integral(f, b, a, AbsTol, RelTol);
  std::function<double(double)> g;
  double ta, tb;
  if (std::isinf(a) && std::isinf(b)) {  // x = t / (1 - t^2)
    g = [&f](double t) { const double d = 1 - t * t; return f(t / d) * (1 + t * t) / (d * d); };
    ta = -1; tb = 1;
  } else if (std::isinf(b)) {  // x = a + t / (1 - t)
    g = [&f, a](double t) { const double d = 1 - t; return f(a + t / d) / (d * d); };
    ta = 0; tb = 1;
  } else if (std::isinf(a)) {  // x = b - t / (1 - t)
    g = [&f, b](double t) { const double d = 1 - t; return f(b - t / d) / (d * d); };
    ta = 0; tb = 1;
  } else {  // transformation de quadgk (Shampine) : atténue les singularités aux bornes
    const double hw = 0.25 * (b - a), mid = 0.5 * (a + b);
    g = [&f, hw, mid](double t) { return f(hw * t * (3 - t * t) + mid) * 3 * hw * (1 - t * t); };
    ta = -1; tb = 1;
  }
  std::priority_queue<Seg> pq;
  double Q = 0, E = 0;
  const int n0 = 10;  // MATLAB découpe d'abord en 10 sous-intervalles
  for (int i = 0; i < n0; ++i) {
    Seg s = gk15(g, ta + (tb - ta) * i / n0, ta + (tb - ta) * (i + 1) / n0);
    Q += s.q; E += s.err; pq.push(s);
  }
  int count = n0;
  while (E > std::max(AbsTol, RelTol * std::abs(Q)) && count < 650) {
    Seg s = pq.top(); pq.pop();
    const double m = 0.5 * (s.a + s.b);
    Seg l = gk15(g, s.a, m), r = gk15(g, m, s.b);
    Q += l.q + r.q - s.q;
    E += l.err + r.err - s.err;
    pq.push(l); pq.push(r);
    ++count;
  }
  if (count >= 650)
    std::fprintf(stderr, "Attention : integral a atteint 650 sous-intervalles, erreur estimée %.2e\n", E);
  return Q;
}

// =================================================================== fzero
double fzero(const std::function<double(double)>& f, const vec& ab, double tol) {
  if (ab.n_elem != 2) throw std::invalid_argument("fzero : intervalle {a, b} attendu");
  double a = ab(0), b = ab(1), fa = f(a), fb = f(b);
  if (fa == 0) return a;
  if (fb == 0) return b;
  if ((fa > 0) == (fb > 0)) throw std::invalid_argument("fzero : f(a) et f(b) doivent être de signes opposés");
  double c = a, fc = fa, d = b - a, e = d;
  for (int it = 0; it < 200; ++it) {
    if ((fb > 0) == (fc > 0)) { c = a; fc = fa; d = e = b - a; }
    if (std::abs(fc) < std::abs(fb)) { a = b; b = c; c = a; fa = fb; fb = fc; fc = fa; }
    const double tol1 = 2 * datum::eps * std::abs(b) + 0.5 * tol, xm = 0.5 * (c - b);
    if (std::abs(xm) <= tol1 || fb == 0) return b;
    if (std::abs(e) >= tol1 && std::abs(fa) > std::abs(fb)) {
      double p, q, r, s = fb / fa;
      if (a == c) { p = 2 * xm * s; q = 1 - s; }
      else {
        q = fa / fc; r = fb / fc;
        p = s * (2 * xm * q * (q - r) - (b - a) * (r - 1));
        q = (q - 1) * (r - 1) * (s - 1);
      }
      if (p > 0) q = -q;
      p = std::abs(p);
      if (2 * p < std::min(3 * xm * q - std::abs(tol1 * q), std::abs(e * q))) { e = d; d = p / q; }
      else { d = xm; e = d; }
    } else { d = xm; e = d; }
    a = b; fa = fb;
    b += (std::abs(d) > tol1) ? d : (xm > 0 ? tol1 : -tol1);
    fb = f(b);
  }
  return b;
}

double fzero(const std::function<double(double)>& f, double x0, double tol) {
  const double fx = f(x0);
  if (fx == 0) return x0;
  double dx = (x0 != 0) ? std::abs(x0) / 50 : 1.0 / 50;
  for (int k = 0; k < 200; ++k) {
    const double a = x0 - dx, b = x0 + dx, fa = f(a), fb = f(b);
    if ((fa > 0) != (fx > 0)) return fzero(f, vec{a, x0}, tol);
    if ((fb > 0) != (fx > 0)) return fzero(f, vec{x0, b}, tol);
    dx *= std::sqrt(2.0);
  }
  throw std::runtime_error("fzero : aucun changement de signe trouvé autour de x0");
}

}  // namespace matlab
