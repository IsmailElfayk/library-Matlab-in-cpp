# Licences des composants tiers

matlab++ ne réimplémente pas les algorithmes numériques : il assemble des
bibliothèques libres reconnues. Leurs licences s'appliquent au binaire distribué.

| Composant | Rôle | Licence |
|---|---|---|
| Armadillo | types `mat`/`vec`/`sp_mat`, algèbre dense | Apache 2.0 |
| OpenBLAS | BLAS/LAPACK multi-cœurs | BSD |
| Eigen | interface vers SuiteSparse | MPL 2.0 |
| SuiteSparse — CHOLMOD | `mldivide` creux (Cholesky) | LGPL |
| SuiteSparse — UMFPACK, SPQR | `mldivide` creux (LU, QR) | **GPL** |
| AMGCL | `pcg`/`gmres`/`bicgstab`, préconditionneurs | MIT |
| HiGHS | `linprog`/`intlinprog`/`quadprog` | MIT |
| matio | fichiers `.mat` | BSD |
| gnuplot | graphiques | libre (voir gnuplot) |
| ffmpeg | vidéos `.mp4` | LGPL / GPL |

**Conséquence.** Comme UMFPACK et SPQR sont sous GPL, un programme distribué qui
les utilise doit être publié sous GPL (code source fourni). Pour un usage interne,
aucune contrainte. Pour une distribution sous licence plus permissive, il faudrait
remplacer ou désactiver les composants GPL.
