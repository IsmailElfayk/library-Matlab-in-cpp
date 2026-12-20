#include "matlab/core.hpp"

#include <dlfcn.h>
#include <omp.h>

#include <chrono>
#include <cstdlib>

#ifndef MATLAB_VERSION
#define MATLAB_VERSION "1.0.0"
#endif
#ifndef MATLAB_DEFAULT_THREADS
#define MATLAB_DEFAULT_THREADS 16
#endif

namespace matlab {

std::string version() {
  return std::string("matlab++ ") + MATLAB_VERSION + " (Armadillo " + arma::arma_version::as_string() + ")";
}

// ------------------------------------------------------------------ threads
namespace {
void set_blas_threads(int n) {
  // OpenBLAS est chargé via libblas.so.3 : on cherche la fonction dynamiquement
  using fn_t = void (*)(int);
  if (auto f = reinterpret_cast<fn_t>(dlsym(RTLD_DEFAULT, "openblas_set_num_threads"))) f(n);
}
int g_threads = 0;

// Initialisation au chargement : serveur partagé -> pas tous les 112 cœurs par défaut
struct ThreadInit {
  ThreadInit() {
    int n = MATLAB_DEFAULT_THREADS;
    if (const char* s = std::getenv("MATLAB_NUM_THREADS")) n = std::atoi(s);
    if (const char* s = std::getenv("OMP_NUM_THREADS")) n = std::atoi(s);  // prioritaire
    if (n < 1) n = 1;
    n = std::min(n, omp_get_num_procs());
    maxNumCompThreads(n);
  }
} g_thread_init;
}  // namespace

namespace detail {
int link_anchor() { return g_threads; }
}  // namespace detail

void maxNumCompThreads(int n) {
  if (n < 1) n = 1;
  g_threads = n;
  omp_set_num_threads(n);
  set_blas_threads(n);
}
int maxNumCompThreads() { return g_threads; }

// ------------------------------------------------------------------ tic / toc
namespace {
std::chrono::steady_clock::time_point g_tic = std::chrono::steady_clock::now();
}
void tic() { g_tic = std::chrono::steady_clock::now(); }
double toc(bool print) {
  double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - g_tic).count();
  if (print) std::printf("Elapsed time is %.6f seconds.\n", s);
  return s;
}

// ------------------------------------------------------------------ meshgrid
std::pair<mat, mat> meshgrid(const vec& x, const vec& y) {
  mat X = repmat(x.t(), y.n_elem, 1);
  mat Y = repmat(y, 1, x.n_elem);
  return {X, Y};
}

// ------------------------------------------------------------------ sparse
sp_mat sparse(const uvec& i, const uvec& j, const vec& v, uword m, uword n) {
  if (i.n_elem != j.n_elem || i.n_elem != v.n_elem)
    throw std::invalid_argument("sparse : i, j et v doivent avoir la même longueur");
  if (i.n_elem == 0) return sp_mat(m, n);
  if (i.max() >= m || j.max() >= n)
    throw std::out_of_range("sparse : indice hors de la taille demandée (rappel : indices à partir de 0)");
  umat loc = join_cols(i.t(), j.t());
  return sp_mat(true, loc, v, m, n, true, true);  // add_values = true -> doublons additionnés
}

sp_mat sparse(const uvec& i, const uvec& j, const vec& v) {
  uword m = i.n_elem ? i.max() + 1 : 0, n = j.n_elem ? j.max() + 1 : 0;
  return sparse(i, j, v, m, n);
}

SparseBuilder::SparseBuilder(uword m, uword n, uword reserve) : m_(m), n_(n) { this->reserve(reserve); }
void SparseBuilder::reserve(uword k) {
  I_.reserve(k);
  J_.reserve(k);
  V_.reserve(k);
}
void SparseBuilder::add(uword i, uword j, double v) {
  if (i >= m_ || j >= n_)
    throw std::out_of_range("SparseBuilder::add : indice (" + std::to_string(i) + "," + std::to_string(j) +
                            ") hors de la matrice " + std::to_string(m_) + "x" + std::to_string(n_) +
                            " (rappel : indices à partir de 0)");
  I_.push_back(i);
  J_.push_back(j);
  V_.push_back(v);
}
sp_mat SparseBuilder::build() const {
  if (V_.empty()) return sp_mat(m_, n_);
  umat loc(2, V_.size());
  for (size_t k = 0; k < V_.size(); ++k) {
    loc(0, k) = I_[k];
    loc(1, k) = J_[k];
  }
  return sp_mat(true, loc, vec(V_), m_, n_, true, true);
}

// ------------------------------------------------------------------ spdiags
sp_mat spdiags(const mat& B, const ivec& d, uword m, uword n) {
  if (B.n_cols != d.n_elem) throw std::invalid_argument("spdiags : B doit avoir une colonne par diagonale");
  SparseBuilder T(m, n, B.n_elem);
  for (uword k = 0; k < d.n_elem; ++k) {
    const sword dk = d(k);
    for (sword i = 0; i < sword(m); ++i) {
      const sword j = i + dk;
      if (j < 0 || j >= sword(n)) continue;
      // convention MATLAB : si m >= n, A(i,j) = B(j,k) ; sinon A(i,j) = B(i,k)
      const sword r = (m >= n) ? j : i;
      if (r >= sword(B.n_rows)) continue;
      const double v = B(r, k);
      if (v != 0.0) T.add(i, j, v);
    }
  }
  return T.build();
}

// ------------------------------------------------------------------ Laplaciens
sp_mat laplacian2d(uword nx, uword ny, double hx, double hy) {
  const double ax = 1.0 / (hx * hx), ay = 1.0 / (hy * hy);
  const uword N = nx * ny;
  SparseBuilder T(N, N, 5 * N);
  for (uword j = 0; j < ny; ++j)
    for (uword i = 0; i < nx; ++i) {
      const uword k = i + nx * j;
      T.add(k, k, 2 * ax + 2 * ay);
      if (i > 0) T.add(k, k - 1, -ax);
      if (i + 1 < nx) T.add(k, k + 1, -ax);
      if (j > 0) T.add(k, k - nx, -ay);
      if (j + 1 < ny) T.add(k, k + nx, -ay);
    }
  return T.build();
}

sp_mat gallery_poisson(uword n) { return laplacian2d(n, n, 1.0, 1.0); }

}  // namespace matlab
