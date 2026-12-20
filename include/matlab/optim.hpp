// matlab++ — optimisation (solveur HiGHS, le même que linprog de MATLAB)
#pragma once

#include <string>

#include "core.hpp"

namespace matlab {

struct OptimResult {
  vec x;                 // solution
  double fval = 0.0;     // valeur de l'objectif
  int exitflag = 0;      // 1 optimal, 0 limite atteinte, -2 infaisable, -3 non borné, -1 autre
  std::string message;   // statut HiGHS
};

// x = linprog(f, A, b, Aeq, beq, lb, ub)
//   min f'x   s.c.  A x <= b,  Aeq x = beq,  lb <= x <= ub
// Comme MATLAB : lb vide -> -inf, ub vide -> +inf. Passer {} pour un argument absent.
OptimResult linprog(const vec& f, const mat& A, const vec& b,
                    const mat& Aeq = mat(), const vec& beq = vec(),
                    const vec& lb = vec(), const vec& ub = vec());
OptimResult linprog(const vec& f, const sp_mat& A, const vec& b,
                    const sp_mat& Aeq = sp_mat(), const vec& beq = vec(),
                    const vec& lb = vec(), const vec& ub = vec());

// intlinprog(f, intcon, A, b, Aeq, beq, lb, ub) : variables intcon entières (indices à partir de 0)
OptimResult intlinprog(const vec& f, const uvec& intcon, const mat& A, const vec& b,
                       const mat& Aeq = mat(), const vec& beq = vec(),
                       const vec& lb = vec(), const vec& ub = vec());
OptimResult intlinprog(const vec& f, const uvec& intcon, const sp_mat& A, const vec& b,
                       const sp_mat& Aeq = sp_mat(), const vec& beq = vec(),
                       const vec& lb = vec(), const vec& ub = vec());

// quadprog(H, f, A, b, Aeq, beq, lb, ub) : min 1/2 x'Hx + f'x  (H symétrique semi-définie positive)
OptimResult quadprog(const mat& H, const vec& f, const mat& A, const vec& b,
                     const mat& Aeq = mat(), const vec& beq = vec(),
                     const vec& lb = vec(), const vec& ub = vec());
OptimResult quadprog(const sp_mat& H, const vec& f, const sp_mat& A, const vec& b,
                     const sp_mat& Aeq = sp_mat(), const vec& beq = vec(),
                     const vec& lb = vec(), const vec& ub = vec());

}  // namespace matlab
