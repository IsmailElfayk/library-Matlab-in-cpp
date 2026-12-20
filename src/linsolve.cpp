// Résolution de systèmes linéaires : SuiteSparse (CHOLMOD/UMFPACK/SPQR, comme MATLAB),
// Eigen (pcg/gmres/bicgstab + ILU/IC/Jacobi) et AMGCL (multigrille algébrique OpenMP).
#include "matlab/linsolve.hpp"

#include <Eigen/CholmodSupport>
#include <Eigen/SPQRSupport>
#include <Eigen/Sparse>
#include <Eigen/UmfPackSupport>

#include <amgcl/adapter/crs_tuple.hpp>
#include <amgcl/amg.hpp>
#include <amgcl/backend/builtin.hpp>
#include <amgcl/coarsening/smoothed_aggregation.hpp>
#include <amgcl/make_solver.hpp>
#include <amgcl/preconditioner/dummy.hpp>
#include <amgcl/relaxation/as_preconditioner.hpp>
#include <amgcl/relaxation/damped_jacobi.hpp>
#include <amgcl/relaxation/ilu0.hpp>
#include <amgcl/relaxation/ilut.hpp>
#include <amgcl/relaxation/spai0.hpp>
#include <amgcl/solver/bicgstab.hpp>
#include <amgcl/solver/cg.hpp>
#include <amgcl/solver/gmres.hpp>

#include <chrono>
#include <cstdio>
#include <stdexcept>
#include <iostream>
#include <tuple>

namespace matlab {

namespace {

using ESpCol = Eigen::SparseMatrix<double, Eigen::ColMajor, int>;
using ESpRow = Eigen::SparseMatrix<double, Eigen::RowMajor, int>;
using EMapV = Eigen::Map<const Eigen::VectorXd>;
using EMapM = Eigen::Map<const Eigen::MatrixXd>;

double now() {
  return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

// Armadillo (CSC) -> Eigen (CSC, indices int)
ESpCol to_eigen(const sp_mat& A) {
  A.sync();
  std::vector<int> outer(A.n_cols + 1), inner(A.n_nonzero);
  for (uword k = 0; k <= A.n_cols; ++k) outer[k] = static_cast<int>(A.col_ptrs[k]);
  for (uword k = 0; k < A.n_nonzero; ++k) inner[k] = static_cast<int>(A.row_indices[k]);
  Eigen::Map<const ESpCol> M(A.n_rows, A.n_cols, A.n_nonzero, outer.data(), inner.data(), A.values);
  return ESpCol(M);
}

vec to_arma(const Eigen::VectorXd& x) { return vec(x.data(), x.size()); }
mat to_arma(const Eigen::MatrixXd& X) { return mat(X.data(), X.rows(), X.cols()); }

bool is_symmetric(const sp_mat& A) {
  if (A.n_rows != A.n_cols) return false;
  const sp_mat D = A - A.t();
  if (D.n_nonzero == 0) return true;
  const double amax = max(abs(nonzeros(A)));
  return max(abs(nonzeros(D))) <= 1e-14 * amax;
}

double relres_of(const sp_mat& A, const mat& X, const mat& B) {
  const double nb = norm(B, "fro");
  return norm(B - A * X, "fro") / (nb > 0 ? nb : 1.0);
}

void check_square(const sp_mat& A, const vec& b, const char* who) {
  if (A.n_rows != A.n_cols) throw std::invalid_argument(std::string(who) + " : la matrice doit être carrée");
  if (A.n_rows != b.n_elem) throw std::invalid_argument(std::string(who) + " : tailles de A et b incompatibles");
}

const char* precond_name(Precond p) {
  switch (p) {
    case Precond::None: return "aucun";
    case Precond::Jacobi: return "Jacobi";
    case Precond::ILU: return "ILU(0)";
    case Precond::ILUT: return "ILUT";
    case Precond::IC: return "IC(0)";
    case Precond::AMG: return "AMG";
    default: return "auto";
  }
}

void report(const char* who, const SolveInfo& inf, const IterOpts& o, bool warn_only) {
  if (inf.flag != 0) {
    std::fprintf(stderr,
                 "Attention : %s s'est arrêté à l'itération %d sans converger (relres = %.2e, tol = %.1e).\n"
                 "            Essayez un autre préconditionneur ou augmentez maxit.\n",
                 who, inf.iter, inf.relres, o.tol);
  } else if (!warn_only || o.verbose) {
    std::printf("%s [%s] : convergé en %d itérations, relres = %.2e, %.3f s\n", who, inf.method.c_str(), inf.iter,
                inf.relres, inf.time);
  }
}

// ---------------------------------------------------------------- AMGCL
enum class Krylov { CG, BiCGStab, GMRES };
using Backend = amgcl::backend::builtin<double>;

struct CRS {
  ptrdiff_t n;
  std::vector<ptrdiff_t> ptr, col;
  std::vector<double> val;
};
CRS to_crs(const sp_mat& A) {  // CSR de A = CSC de A^T
  const sp_mat At = A.t();
  At.sync();
  CRS c;
  c.n = static_cast<ptrdiff_t>(A.n_rows);
  c.ptr.assign(At.col_ptrs, At.col_ptrs + At.n_cols + 1);
  c.col.assign(At.row_indices, At.row_indices + At.n_nonzero);
  c.val.assign(At.values, At.values + At.n_nonzero);
  return c;
}

template <class P, class S>
void amgcl_run(const CRS& c, const std::vector<double>& rhs, std::vector<double>& x, const IterOpts& o,
               Precond p, SolveInfo& inf) {
  using Solver = amgcl::make_solver<P, S>;
  auto Acrs = std::tie(c.n, c.ptr, c.col, c.val);
  typename Solver::params prm;
  prm.solver.tol = o.tol;
  prm.solver.maxiter = o.maxit;
  if constexpr (std::is_same_v<S, amgcl::solver::gmres<Backend>>) prm.solver.M = o.restart;
  if constexpr (std::is_same_v<P, amgcl::relaxation::as_preconditioner<Backend, amgcl::relaxation::damped_jacobi>>)
    prm.precond.damping = 1.0;
  if constexpr (std::is_same_v<P, amgcl::relaxation::as_preconditioner<Backend, amgcl::relaxation::ilut>>) {
    prm.precond.tau = o.droptol;
    prm.precond.p = o.fillfactor;
  }
  (void)p;
  Solver solve(Acrs, prm);
  if (o.verbose) std::cout << solve << std::endl;
  size_t iters = 0;
  double err = 0;
  std::tie(iters, err) = solve(Acrs, rhs, x);
  inf.iter = static_cast<int>(iters);
  inf.flag = (err <= o.tol) ? 0 : 1;
}

template <class S>
void amgcl_dispatch(const CRS& c, const std::vector<double>& rhs, std::vector<double>& x, const IterOpts& o,
                    Precond p, bool sym, SolveInfo& inf) {
  namespace R = amgcl::relaxation;
  namespace C = amgcl::coarsening;
  switch (p) {
    case Precond::None: amgcl_run<amgcl::preconditioner::dummy<Backend>, S>(c, rhs, x, o, p, inf); break;
    case Precond::Jacobi: amgcl_run<R::as_preconditioner<Backend, R::damped_jacobi>, S>(c, rhs, x, o, p, inf); break;
    case Precond::ILUT: amgcl_run<R::as_preconditioner<Backend, R::ilut>, S>(c, rhs, x, o, p, inf); break;
    case Precond::ILU:
    case Precond::IC: amgcl_run<R::as_preconditioner<Backend, R::ilu0>, S>(c, rhs, x, o, p, inf); break;
    default:  // AMG
      if (sym)
        amgcl_run<amgcl::amg<Backend, C::smoothed_aggregation, R::spai0>, S>(c, rhs, x, o, p, inf);
      else
        amgcl_run<amgcl::amg<Backend, C::smoothed_aggregation, R::ilu0>, S>(c, rhs, x, o, p, inf);
  }
}

vec iterative(const sp_mat& A, const vec& b, const IterOpts& o, Krylov k, Precond p, SolveInfo& inf) {
  const CRS c = to_crs(A);
  std::vector<double> rhs(b.begin(), b.end()), x(b.n_elem, 0.0);
  if (o.x0.n_elem == b.n_elem) x.assign(o.x0.begin(), o.x0.end());
  try {
    switch (k) {
      case Krylov::CG: amgcl_dispatch<amgcl::solver::cg<Backend>>(c, rhs, x, o, p, true, inf); break;
      case Krylov::BiCGStab: amgcl_dispatch<amgcl::solver::bicgstab<Backend>>(c, rhs, x, o, p, false, inf); break;
      case Krylov::GMRES: amgcl_dispatch<amgcl::solver::gmres<Backend>>(c, rhs, x, o, p, false, inf); break;
    }
  } catch (const std::exception& e) {
    inf.flag = 3;
    std::fprintf(stderr, "Attention : échec de la méthode itérative (%s)\n", e.what());
  }
  return vec(x);
}

}  // namespace

// ==================================================================== mldivide dense
vec detail::mldivide_dv(const mat& A, const vec& b) {
  vec x;
  if (!solve(x, A, b)) throw std::runtime_error("mldivide : pas de solution (matrice singulière ?)");
  return x;
}
mat detail::mldivide_dm(const mat& A, const mat& B) {
  mat X;
  if (!solve(X, A, B)) throw std::runtime_error("mldivide : pas de solution (matrice singulière ?)");
  return X;
}

// ==================================================================== mldivide creux
mat detail::mldivide_sm(const sp_mat& A, const mat& B, SolveInfo* info) {
  if (A.n_rows != B.n_rows) throw std::invalid_argument("mldivide : tailles de A et b incompatibles");
  const double t0 = now();
  SolveInfo inf;
  const ESpCol E = to_eigen(A);
  EMapM BB(B.memptr(), B.n_rows, B.n_cols);
  Eigen::MatrixXd X;

  if (A.n_rows == A.n_cols) {
    bool lower = true, upper = true;
    for (auto it = A.begin(); it != A.end(); ++it) {
      if (it.row() < it.col()) lower = false;
      if (it.row() > it.col()) upper = false;
      if (!lower && !upper) break;
    }
    const vec dg(A.diag());
    if ((lower || upper) && all(dg != 0.0)) {
      inf.method = lower ? "triangulaire inférieure" : "triangulaire supérieure";
      if (lower)
        X = E.triangularView<Eigen::Lower>().solve(BB);
      else
        X = E.triangularView<Eigen::Upper>().solve(BB);
    } else {
      bool done = false;
      if (all(dg > 0.0) && is_symmetric(A)) {
        Eigen::CholmodSupernodalLLT<ESpCol, Eigen::Lower> chol;
        chol.compute(E);
        if (chol.info() == Eigen::Success) {
          X = chol.solve(BB);
          inf.method = "CHOLMOD (Cholesky creux)";
          done = (chol.info() == Eigen::Success);
        }
      }
      if (!done) {
        Eigen::UmfPackLU<ESpCol> lu;
        lu.compute(E);
        if (lu.info() != Eigen::Success)
          throw std::runtime_error("mldivide : matrice singulière (factorisation UMFPACK impossible)");
        X = lu.solve(BB);
        inf.method = "UMFPACK (LU creux)";
      }
    }
  } else {
    Eigen::SPQR<ESpCol> qr;
    qr.compute(E);
    if (qr.info() != Eigen::Success) throw std::runtime_error("mldivide : échec de la factorisation QR (SPQR)");
    X = qr.solve(BB);
    inf.method = "SPQR (QR creux, moindres carrés)";
  }
  mat Xa = to_arma(X);
  inf.time = now() - t0;
  inf.relres = relres_of(A, Xa, B);
  if (info) *info = inf;
  return Xa;
}


// ==================================================================== pcg / gmres / bicgstab
namespace {
vec krylov_front(const char* who, Krylov k, const sp_mat& A, const vec& b, const IterOpts& o, SolveInfo* info) {
  check_square(A, b, who);
  const double t0 = now();
  SolveInfo inf;
  Precond p = o.precond;
  if (p == Precond::Auto) p = (k == Krylov::CG) ? Precond::AMG : Precond::ILU;
  if (k != Krylov::CG && p == Precond::IC) p = Precond::ILU;
  vec x = iterative(A, b, o, k, p, inf);
  inf.method = std::string(who) + (k == Krylov::GMRES ? "(" + std::to_string(o.restart) + ")" : "") + " + " +
               precond_name(p);
  inf.time = now() - t0;
  inf.relres = relres_of(A, x, b);
  if (inf.flag == 0 && inf.relres > 10 * o.tol) inf.flag = 1;
  report(who, inf, o, info != nullptr);
  if (info) *info = inf;
  return x;
}
}  // namespace

vec pcg(const sp_mat& A, const vec& b, const IterOpts& o, SolveInfo* info) {
  return krylov_front("pcg", Krylov::CG, A, b, o, info);
}
vec gmres(const sp_mat& A, const vec& b, const IterOpts& o, SolveInfo* info) {
  return krylov_front("gmres", Krylov::GMRES, A, b, o, info);
}
vec bicgstab(const sp_mat& A, const vec& b, const IterOpts& o, SolveInfo* info) {
  return krylov_front("bicgstab", Krylov::BiCGStab, A, b, o, info);
}

// ==================================================================== decomposition
struct decomposition::Impl {
  std::string kind;
  uword n = 0;
  ESpCol E;  // UMFPACK garde une référence vers la matrice
  std::unique_ptr<Eigen::CholmodSupernodalLLT<ESpCol, Eigen::Lower>> chol;
  std::unique_ptr<Eigen::UmfPackLU<ESpCol>> lu;
  mat L, U, P, R;  // dense
};

decomposition::decomposition() = default;
decomposition::~decomposition() = default;
decomposition::decomposition(decomposition&&) noexcept = default;
decomposition& decomposition::operator=(decomposition&&) noexcept = default;

decomposition::decomposition(const sp_mat& A) : p_(std::make_unique<Impl>()) {
  if (A.n_rows != A.n_cols) throw std::invalid_argument("decomposition : matrice carrée requise");
  p_->n = A.n_rows;
  p_->E = to_eigen(A);
  if (all(vec(A.diag()) > 0.0) && is_symmetric(A)) {
    p_->chol = std::make_unique<Eigen::CholmodSupernodalLLT<ESpCol, Eigen::Lower>>();
    p_->chol->compute(p_->E);
    if (p_->chol->info() == Eigen::Success) {
      p_->kind = "cholmod";
      return;
    }
    p_->chol.reset();
  }
  p_->lu = std::make_unique<Eigen::UmfPackLU<ESpCol>>();
  p_->lu->compute(p_->E);
  if (p_->lu->info() != Eigen::Success) throw std::runtime_error("decomposition : matrice singulière");
  p_->kind = "umfpack";
}

decomposition::decomposition(const mat& A) : p_(std::make_unique<Impl>()) {
  if (A.n_rows != A.n_cols) throw std::invalid_argument("decomposition : matrice carrée requise");
  p_->n = A.n_rows;
  if (A.is_symmetric() && all(A.diag() > 0.0) && chol(p_->R, A)) {
    p_->kind = "chol-dense";
    return;
  }
  if (!lu(p_->L, p_->U, p_->P, A)) throw std::runtime_error("decomposition : échec LU");
  p_->kind = "lu-dense";
}

mat decomposition::solve(const mat& B) const {
  if (!p_) throw std::logic_error("decomposition vide");
  if (B.n_rows != p_->n) throw std::invalid_argument("decomposition::solve : taille incompatible");
  if (p_->kind == "cholmod") return to_arma(Eigen::MatrixXd(p_->chol->solve(EMapM(B.memptr(), B.n_rows, B.n_cols))));
  if (p_->kind == "umfpack") return to_arma(Eigen::MatrixXd(p_->lu->solve(EMapM(B.memptr(), B.n_rows, B.n_cols))));
  if (p_->kind == "chol-dense") {
    mat Y = arma::solve(trimatl(p_->R.t()), B);
    return arma::solve(trimatu(p_->R), Y);
  }
  mat Y = arma::solve(trimatl(p_->L), p_->P * B);
  return arma::solve(trimatu(p_->U), Y);
}
vec decomposition::solve(const vec& b) const { return vectorise(solve(mat(b))); }
std::string decomposition::type() const { return p_ ? p_->kind : "vide"; }

}  // namespace matlab
