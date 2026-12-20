// matlab++ — résolution de systèmes linéaires (équivalents de \, pcg, gmres, ...)
#pragma once

#include <memory>
#include <string>

#include "core.hpp"

namespace matlab {

// Informations de sortie (équivalent de [x, flag, relres, iter] en MATLAB)
struct SolveInfo {
  int flag = 0;          // 0 = convergé, 1 = maxit atteint, 3 = échec (breakdown de la méthode)
  double relres = 0.0;   // ||b - A x|| / ||b||
  int iter = 0;          // nombre d'itérations
  double time = 0.0;     // secondes
  std::string method;    // méthode réellement utilisée
};

// ---------------------------------------------------------------- x = A \ b
// Dense : LU (avec détection triangulaire / bande / symétrique définie positive
//         -> Cholesky), moindres carrés QR si A est rectangulaire.

// Creux (même logique que MATLAB) :
//   triangulaire            -> substitution
//   symétrique, diag > 0    -> Cholesky CHOLMOD (si échec -> UMFPACK)
//   carrée quelconque       -> LU UMFPACK
//   rectangulaire           -> QR SPQR (moindres carrés)
namespace detail {
vec mldivide_dv(const mat& A, const vec& b);
mat mldivide_dm(const mat& A, const mat& B);
mat mldivide_sm(const sp_mat& A, const mat& B, SolveInfo* info);
}  // namespace detail

// A et b peuvent être des expressions (ex. mldivide(A, A*x)) ; si b est un vecteur
// colonne le résultat est un vec, sinon un mat.
template <class T1, class T2>
auto mldivide(const Base<double, T1>& A, const Base<double, T2>& B) {
  const unwrap<T1> UA(A.get_ref());
  if constexpr (T2::is_col) return detail::mldivide_dv(UA.M, vec(B.get_ref()));
  else return detail::mldivide_dm(UA.M, mat(B.get_ref()));
}
template <class T1, class T2>
auto mldivide(const SpBase<double, T1>& A, const Base<double, T2>& B, SolveInfo* info = nullptr) {
  const unwrap_spmat<T1> UA(A.get_ref());
  if constexpr (T2::is_col) return vec(vectorise(detail::mldivide_sm(UA.M, mat(B.get_ref()), info)));
  else return detail::mldivide_sm(UA.M, mat(B.get_ref()), info);
}

// ---------------------------------------------------------------- méthodes itératives
// Tous les préconditionneurs sont multi-cœurs (bibliothèque AMGCL, OpenMP).
enum class Precond {
  Auto,    // pcg -> AMG ; gmres/bicgstab -> ILU
  None,    // aucun
  Jacobi,  // diagonal
  ILU,     // LU incomplète sans remplissage, ILU(0) (= ilu(A) de MATLAB)
  ILUT,    // LU incomplète avec seuil (droptol, fillfactor)
  IC,      // Cholesky incomplète IC(0) pour pcg (équivalent à ILU(0) sur une matrice symétrique)
  AMG      // multigrille algébrique : le plus rapide pour les EDP elliptiques (-Δ, diffusion)
};

// Options. Écriture conseillée (C++20) :
//     vec x = gmres(A, b, {.tol = 1e-10, .restart = 50, .precond = Precond::ILU});
// (les champs doivent apparaître dans l'ordre ci-dessous)
struct IterOpts {
  double tol = 1e-8;        // tolérance relative sur le résidu
  int maxit = 2000;         // nombre maximal d'itérations
  int restart = 50;         // gmres seulement
  Precond precond = Precond::Auto;
  vec x0 = {};              // point de départ (zéro par défaut)
  bool verbose = false;     // afficher le résumé
  double droptol = 1e-3;    // ILUT : seuil d'élimination
  double fillfactor = 2;    // ILUT : remplissage (multiple du nombre de non-zéros par ligne)
};

vec pcg(const sp_mat& A, const vec& b, const IterOpts& opts = {}, SolveInfo* info = nullptr);
vec gmres(const sp_mat& A, const vec& b, const IterOpts& opts = {}, SolveInfo* info = nullptr);
vec bicgstab(const sp_mat& A, const vec& b, const IterOpts& opts = {}, SolveInfo* info = nullptr);

// ---------------------------------------------------------------- decomposition
// Équivalent de dA = decomposition(A) en MATLAB : on factorise UNE fois,
// puis on résout autant de fois qu'on veut (pas de temps, plusieurs seconds membres).
//     decomposition dA(A);
//     for (...) { x = dA.solve(b); }      // ou dA(b)
class decomposition {
 public:
  decomposition();
  explicit decomposition(const sp_mat& A);
  explicit decomposition(const mat& A);
  ~decomposition();
  decomposition(decomposition&&) noexcept;
  decomposition& operator=(decomposition&&) noexcept;

  vec solve(const vec& b) const;
  mat solve(const mat& B) const;
  vec operator()(const vec& b) const { return solve(b); }
  std::string type() const;  // "cholmod", "umfpack", "lu-dense", "chol-dense"

 private:
  struct Impl;
  std::unique_ptr<Impl> p_;
};

}  // namespace matlab
