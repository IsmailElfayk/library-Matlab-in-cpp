// matlab++ — fonctions de base (temps, affichage, construction de matrices)
#pragma once

#include <armadillo>
#include <cstdio>
#include <iostream>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace matlab {

// Tout Armadillo est disponible dans lm : mat, vec, sp_mat, zeros, ones, eye,
// linspace, inv, det, eig_sym, svd, norm, kron, fft, interp1, polyfit, ...
using namespace arma;

// ------------------------------------------------------------------ version
std::string version();

// ------------------------------------------------------------------ threads
// Nombre de cœurs utilisés par BLAS/LAPACK et OpenMP (comme MATLAB).
// Par défaut : 16 (serveur partagé). Priorité : OMP_NUM_THREADS si défini.
void maxNumCompThreads(int n);
int maxNumCompThreads();

// ------------------------------------------------------------------ temps
void tic();
double toc(bool print = true);  // affiche « Elapsed time is ... seconds. »

// ------------------------------------------------------------------ affichage
template <class T>
  requires requires(const T& t) { t.print(); }
void disp(const T& x) { x.print(); }

template <class T>
  requires std::is_arithmetic_v<T>
void disp(T v) { std::cout << v << '\n'; }

inline void disp(const std::string& s) { std::cout << s << '\n'; }
inline void disp(const char* s) { std::cout << s << '\n'; }

// ------------------------------------------------------------------ comme MATLAB
// eye(n) : identité n x n (Armadillo n'a que eye(m, n))
inline mat eye(uword n) { return arma::eye<mat>(n, n); }
// Rappel : zeros(n), ones(n), randu(n) donnent un VECTEUR colonne de taille n ;
//          pour une matrice n x n écrire zeros(n, n).

// ------------------------------------------------------------------ tailles
template <class T> uword numel(const T& x) { return x.n_elem; }
template <class T> uword length(const T& x) {  // max(size(x)) comme MATLAB
  return x.n_elem == 0 ? 0 : std::max<uword>(x.n_rows, x.n_cols);
}
inline uword nnz(const sp_mat& A) { return A.n_nonzero; }
inline uword nnz(const mat& A) { return accu(A != 0.0); }

// ------------------------------------------------------------------ grilles
// [X,Y] = meshgrid(x,y)  ->  auto [X, Y] = meshgrid(x, y);
// X et Y ont y.n_elem lignes et x.n_elem colonnes (comme MATLAB).
std::pair<mat, mat> meshgrid(const vec& x, const vec& y);

// ------------------------------------------------------------------ matrices creuses
// S = sparse(i, j, v, m, n) : les doublons (i,j) sont ADDITIONNÉS (comme MATLAB).
// Indices i, j à partir de 0.
sp_mat sparse(const uvec& i, const uvec& j, const vec& v, uword m, uword n);
sp_mat sparse(const uvec& i, const uvec& j, const vec& v);

// Assemblage rapide élément par élément (volumes finis, éléments finis) :
//     SparseBuilder T(n, n);  T.add(K, L, -a);  ...  sp_mat A = T.build();
class SparseBuilder {
 public:
  SparseBuilder(uword m, uword n, uword reserve = 0);
  void add(uword i, uword j, double v);
  void reserve(uword k);
  sp_mat build() const;  // doublons additionnés
  uword size() const { return V_.size(); }

 private:
  uword m_, n_;
  std::vector<uword> I_, J_;
  std::vector<double> V_;
};

// A = spdiags(B, d, m, n) : diagonales B(:,k) placées sur d(k) (convention MATLAB)
sp_mat spdiags(const mat& B, const ivec& d, uword m, uword n);

// gallery('poisson', n) : Laplacien 5 points sur grille n x n (taille n^2 x n^2)
sp_mat gallery_poisson(uword n);

// (interne) force le chargement de libmatlab -> réglage des threads au démarrage
namespace detail {
int link_anchor();
inline const int matlab_anchor_ = link_anchor();
}  // namespace detail

// Matrice de -Δ (symétrique définie positive), différences finies 5 points,
// nx*ny inconnues intérieures, pas hx et hy, Dirichlet homogène.
// Ordre des inconnues : k = i + nx*j  (i selon x, j selon y).
sp_mat laplacian2d(uword nx, uword ny, double hx, double hy);

}  // namespace matlab
