# Journal des versions

## 1.1.0

Ajout du module **`setops`** : les fonctions ensemblistes de MATLAB qui manquaient
en 1.0.1 (Armadillo ne les fournit pas, ou avec une autre sémantique). Aucune
dépendance nouvelle ; indices à partir de 0 comme le reste de la bibliothèque.

- `unique_stable(v)` — `unique(v, 'stable')` (garde l'ordre de première apparition)
- `intersect(a, b)` — intersection triée, sans doublon
- `set_union(a, b)` — union triée, sans doublon (`union` est un mot réservé en C++)
- `setdiff(a, b)` — différence ensembliste
- `ismember(a, b)` et `ismember(a, b, loc)` — appartenance + localisation (0-based, `-1` si absent)
- `accumarray(subs, val, n)` — assemblage / histogrammes (valeur scalaire ou vecteur)
- `unique_rows(M)` — `unique(M, 'rows')`

Surcharges pour `vec`, `uvec`, `ivec` (et `mat`/`umat` pour `unique_rows`).
Tests ajoutés dans `tests/` ; validés contre Armadillo.

**Renommage.** Le nom du projet est centralisé ; `scripts/rename-project.sh <nom>`
renomme namespace, en-têtes, cible CMake, commande et pkg-config en une fois.

## 1.0.1

Version initiale : algèbre dense/creuse (Armadillo + OpenBLAS), `mldivide` (SuiteSparse),
`pcg`/`gmres`/`bicgstab` (AMGCL), `linprog`/`quadprog` (HiGHS), `ode45`/`integral`/`fzero`,
graphiques gnuplot, E/S `.mat` (matio) et VTK.
