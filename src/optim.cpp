// linprog / intlinprog / quadprog avec HiGHS (solveur utilisé par MATLAB depuis R2019b)
#include "matlab/optim.hpp"

#include <Highs.h>

#include <limits>
#include <stdexcept>

namespace matlab {

namespace {

const double INF = kHighsInf;

void fill_bounds(std::vector<double>& lo, std::vector<double>& hi, const vec& lb, const vec& ub, uword n) {
  lo.assign(n, -INF);
  hi.assign(n, INF);
  if (lb.n_elem) {
    if (lb.n_elem != n) throw std::invalid_argument("linprog : lb doit avoir la taille de f");
    for (uword i = 0; i < n; ++i) lo[i] = std::isinf(lb(i)) ? (lb(i) > 0 ? INF : -INF) : lb(i);
  }
  if (ub.n_elem) {
    if (ub.n_elem != n) throw std::invalid_argument("linprog : ub doit avoir la taille de f");
    for (uword i = 0; i < n; ++i) hi[i] = std::isinf(ub(i)) ? (ub(i) > 0 ? INF : -INF) : ub(i);
  }
}

// Construit le modèle LP : [A; Aeq] en stockage par colonnes
HighsLp build_lp(const vec& f, const sp_mat& A, const vec& b, const sp_mat& Aeq, const vec& beq, const vec& lb,
                 const vec& ub) {
  const uword n = f.n_elem;
  if (A.n_nonzero || A.n_rows) {
    if (A.n_cols != n) throw std::invalid_argument("linprog : A doit avoir autant de colonnes que f a d'éléments");
    if (A.n_rows != b.n_elem) throw std::invalid_argument("linprog : A et b incompatibles");
  }
  if (Aeq.n_nonzero || Aeq.n_rows) {
    if (Aeq.n_cols != n) throw std::invalid_argument("linprog : Aeq doit avoir autant de colonnes que f a d'éléments");
    if (Aeq.n_rows != beq.n_elem) throw std::invalid_argument("linprog : Aeq et beq incompatibles");
  }
  const uword m1 = A.n_rows ? A.n_rows : 0, m2 = Aeq.n_rows ? Aeq.n_rows : 0;

  HighsLp lp;
  lp.num_col_ = static_cast<HighsInt>(n);
  lp.num_row_ = static_cast<HighsInt>(m1 + m2);
  lp.sense_ = ObjSense::kMinimize;
  lp.col_cost_.assign(f.begin(), f.end());
  fill_bounds(lp.col_lower_, lp.col_upper_, lb, ub, n);
  lp.row_lower_.resize(m1 + m2);
  lp.row_upper_.resize(m1 + m2);
  for (uword i = 0; i < m1; ++i) {
    lp.row_lower_[i] = -INF;
    lp.row_upper_[i] = b(i);
  }
  for (uword i = 0; i < m2; ++i) lp.row_lower_[m1 + i] = lp.row_upper_[m1 + i] = beq(i);

  sp_mat M(m1 + m2, n);
  if (m1) M.rows(0, m1 - 1) = A;
  if (m2) M.rows(m1, m1 + m2 - 1) = Aeq;
  M.sync();
  lp.a_matrix_.format_ = MatrixFormat::kColwise;
  lp.a_matrix_.num_col_ = lp.num_col_;
  lp.a_matrix_.num_row_ = lp.num_row_;
  lp.a_matrix_.start_.assign(M.col_ptrs, M.col_ptrs + n + 1);
  lp.a_matrix_.index_.assign(M.row_indices, M.row_indices + M.n_nonzero);
  lp.a_matrix_.value_.assign(M.values, M.values + M.n_nonzero);
  return lp;
}

OptimResult run(Highs& h, uword n) {
  h.setOptionValue("output_flag", false);
  h.run();
  OptimResult r;
  const HighsModelStatus st = h.getModelStatus();
  r.message = h.modelStatusToString(st);
  switch (st) {
    case HighsModelStatus::kOptimal: r.exitflag = 1; break;
    case HighsModelStatus::kInfeasible: r.exitflag = -2; break;
    case HighsModelStatus::kUnbounded:
    case HighsModelStatus::kUnboundedOrInfeasible: r.exitflag = -3; break;
    case HighsModelStatus::kIterationLimit:
    case HighsModelStatus::kTimeLimit: r.exitflag = 0; break;
    default: r.exitflag = -1;
  }
  if (r.exitflag == 1 || r.exitflag == 0) {
    const auto& sol = h.getSolution();
    r.x = vec(sol.col_value);
    r.fval = h.getInfo().objective_function_value;
  } else {
    r.x = vec(n, fill::value(datum::nan));
    r.fval = datum::nan;
  }
  return r;
}

}  // namespace

// ------------------------------------------------------------------ linprog
OptimResult linprog(const vec& f, const sp_mat& A, const vec& b, const sp_mat& Aeq, const vec& beq, const vec& lb,
                    const vec& ub) {
  Highs h;
  h.setOptionValue("output_flag", false);
  if (h.passModel(build_lp(f, A, b, Aeq, beq, lb, ub)) != HighsStatus::kOk)
    throw std::runtime_error("linprog : modèle invalide");
  return run(h, f.n_elem);
}
OptimResult linprog(const vec& f, const mat& A, const vec& b, const mat& Aeq, const vec& beq, const vec& lb,
                    const vec& ub) {
  return linprog(f, sp_mat(A), b, sp_mat(Aeq), beq, lb, ub);
}

// ------------------------------------------------------------------ intlinprog
OptimResult intlinprog(const vec& f, const uvec& intcon, const sp_mat& A, const vec& b, const sp_mat& Aeq,
                       const vec& beq, const vec& lb, const vec& ub) {
  HighsLp lp = build_lp(f, A, b, Aeq, beq, lb, ub);
  lp.integrality_.assign(f.n_elem, HighsVarType::kContinuous);
  for (uword k : intcon) {
    if (k >= f.n_elem) throw std::out_of_range("intlinprog : indice de intcon trop grand (indices à partir de 0)");
    lp.integrality_[k] = HighsVarType::kInteger;
  }
  Highs h;
  h.setOptionValue("output_flag", false);
  if (h.passModel(lp) != HighsStatus::kOk) throw std::runtime_error("intlinprog : modèle invalide");
  return run(h, f.n_elem);
}
OptimResult intlinprog(const vec& f, const uvec& intcon, const mat& A, const vec& b, const mat& Aeq, const vec& beq,
                       const vec& lb, const vec& ub) {
  return intlinprog(f, intcon, sp_mat(A), b, sp_mat(Aeq), beq, lb, ub);
}

// ------------------------------------------------------------------ quadprog
OptimResult quadprog(const sp_mat& H, const vec& f, const sp_mat& A, const vec& b, const sp_mat& Aeq,
                     const vec& beq, const vec& lb, const vec& ub) {
  const uword n = f.n_elem;
  if (H.n_rows != n || H.n_cols != n) throw std::invalid_argument("quadprog : H doit être n x n");
  HighsModel model;
  model.lp_ = build_lp(f, A, b, Aeq, beq, lb, ub);
  // HiGHS : triangle inférieur de H, par colonnes ; objectif 1/2 x'Hx + f'x
  const sp_mat Hs = 0.5 * (H + H.t());
  const sp_mat L = trimatl(Hs);
  L.sync();
  model.hessian_.dim_ = static_cast<HighsInt>(n);
  model.hessian_.format_ = HessianFormat::kTriangular;
  model.hessian_.start_.assign(L.col_ptrs, L.col_ptrs + n + 1);
  model.hessian_.index_.assign(L.row_indices, L.row_indices + L.n_nonzero);
  model.hessian_.value_.assign(L.values, L.values + L.n_nonzero);
  Highs h;
  h.setOptionValue("output_flag", false);
  if (h.passModel(model) != HighsStatus::kOk)
    throw std::runtime_error("quadprog : modèle invalide (H doit être semi-définie positive)");
  return run(h, n);
}
OptimResult quadprog(const mat& H, const vec& f, const mat& A, const vec& b, const mat& Aeq, const vec& beq,
                     const vec& lb, const vec& ub) {
  return quadprog(sp_mat(H), f, sp_mat(A), b, sp_mat(Aeq), beq, lb, ub);
}

}  // namespace matlab
