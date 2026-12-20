// matlab++ — opérations ensemblistes et utilitaires « façon MATLAB »
//
//   Ajouts de la version 1.1.0 : les fonctions de MATLAB qui manquaient à la
//   version 1.0.1 (Armadillo ne les fournit pas, ou pas avec la même sémantique).
//
//     unique_stable(v)        = unique(v, 'stable')   (garde l'ordre d'apparition)
//     intersect(a, b)         = intersect(a, b)       (trié, unique)
//     set_union(a, b)         = union(a, b)           (union est un mot-clé C++)
//     setdiff(a, b)           = setdiff(a, b)
//     ismember(a, b)          = ismember(a, b)        (+ localisation en option)
//     accumarray(subs, v, n)  = accumarray(subs, v)   (assemblage, histogrammes)
//     unique_rows(M)          = unique(M, 'rows')
//
//   Indices à partir de 0 (comme tout le reste de matlab++).
#pragma once

#include <armadillo>

#include "core.hpp"   // namespace matlab, types vec/uvec/ivec/mat/umat

namespace matlab {

// ---------------------------------------------------------------- unique 'stable'
// Valeurs uniques dans l'ordre de PREMIÈRE apparition (contrairement à unique()
// d'Armadillo qui trie par ordre croissant). Égalité exacte, comme MATLAB.
vec  unique_stable(const vec& v);
uvec unique_stable(const uvec& v);
ivec unique_stable(const ivec& v);

// ---------------------------------------------------------------- intersect
// Éléments communs à a et b, renvoyés TRIÉS et sans doublon (défaut MATLAB).
vec  intersect(const vec& a, const vec& b);
uvec intersect(const uvec& a, const uvec& b);
ivec intersect(const ivec& a, const ivec& b);

// ---------------------------------------------------------------- union
// Réunion de a et b, TRIÉE et sans doublon.
// NB : « union » est un mot réservé en C++, d'où le nom set_union.
vec  set_union(const vec& a, const vec& b);
uvec set_union(const uvec& a, const uvec& b);
ivec set_union(const ivec& a, const ivec& b);

// ---------------------------------------------------------------- setdiff
// Éléments de a qui ne sont PAS dans b, TRIÉS et sans doublon.
vec  setdiff(const vec& a, const vec& b);
uvec setdiff(const uvec& a, const uvec& b);
ivec setdiff(const ivec& a, const ivec& b);

// ---------------------------------------------------------------- ismember
// Vecteur 0/1 de la taille de a : tf(i) = 1 si a(i) appartient à b.
uvec ismember(const vec& a, const vec& b);
uvec ismember(const uvec& a, const uvec& b);
uvec ismember(const ivec& a, const ivec& b);
// Avec localisation : loc(i) = indice (à partir de 0) de la PREMIÈRE occurrence
// de a(i) dans b, ou -1 si a(i) n'est pas dans b.
// (MATLAB renvoie un indice à partir de 1 ; ici indices à partir de 0 comme partout.)
uvec ismember(const vec& a, const vec& b, ivec& loc);
uvec ismember(const uvec& a, const uvec& b, ivec& loc);
uvec ismember(const ivec& a, const ivec& b, ivec& loc);

// ---------------------------------------------------------------- accumarray
// s(k) = somme des val(i) pour les i tels que subs(i) == k  (subs à partir de 0).
// n = taille du résultat ; si n == 0, n = max(subs) + 1 (comme MATLAB).
// Très utile pour l'assemblage (volumes/éléments finis) et les histogrammes.
vec accumarray(const uvec& subs, const vec& val, uword n = 0);
// Valeur scalaire pour tous les indices (par ex. val = 1 pour compter les occurrences).
vec accumarray(const uvec& subs, double val, uword n = 0);

// ---------------------------------------------------------------- unique 'rows'
// Lignes uniques de M, TRIÉES par ordre lexicographique (défaut MATLAB).
mat  unique_rows(const mat& M);
umat unique_rows(const umat& M);

}  // namespace matlab
