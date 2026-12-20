# lmasi++ : calcul scientifique « style MATLAB » en C++

Bibliothèque partagée du serveur **LMASI-VPS** (laboratoire LMASI, ENS Fès).
Un seul `#include`, des noms de fonctions MATLAB, et les mêmes algorithmes que MATLAB
pour les opérations coûteuses (BLAS/LAPACK multi-cœurs, SuiteSparse pour `A\b` creux,
HiGHS pour `linprog`).

```cpp
#include <lmasi.hpp>
using namespace lm;

int main() {
  sp_mat A = gallery_poisson(500);        // A = gallery('poisson', 500)
  vec b = ones(A.n_rows);                 // b = ones(size(A,1), 1)
  vec x = mldivide(A, b);                 // x = A \ b
  vec y = pcg(A, b, {.tol = 1e-10});      // y = pcg(A, b, 1e-10)  (préconditionneur AMG)
  plot(x.head(500), "b-");                // plot(x(1:500), 'b-')
  title("Solution"); show();
}
```

Compilation et exécution :

```bash
lmasi-c++ mon_programme.cpp      # crée ./mon_programme
./mon_programme
lmasi-c++ --run mon_programme.cpp  # compile puis exécute
```

---

## 1. Ce qui est inclus

| Domaine | Fonctions | Moteur |
|---|---|---|
| Vecteurs, matrices, opérations | `vec mat sp_mat zeros ones eye rand linspace` `* % .t() inv det norm eig_sym svd qr lu chol kron fft interp1 polyfit`… | Armadillo + OpenBLAS (multi-cœurs) |
| `x = A\b` | `mldivide(A, b)` dense ou creux, choix automatique de la méthode | LAPACK ; CHOLMOD / UMFPACK / SPQR (comme MATLAB) |
| Méthodes itératives | `pcg`, `gmres`, `bicgstab` + `Precond::AMG, ILU, ILUT, IC, Jacobi` | AMGCL (OpenMP) |
| Factoriser une fois | `decomposition dA(A); x = dA(b);` | CHOLMOD / UMFPACK |
| Optimisation | `linprog`, `intlinprog`, `quadprog` | HiGHS (le solveur de MATLAB) |
| EDO, intégrales, zéros | `ode45`, `integral`, `fzero` | Dormand-Prince, Gauss-Kronrod, Brent |
| Graphiques | `figure plot surf mesh contour contourf imagesc patch trisurf triplot quiver subplot colorbar colormap savefig show VideoWriter` | gnuplot (fenêtres Qt dans X2Go, PNG/PDF/SVG/GIF/MP4) |
| Fichiers | `importdata`, `writematrix`, `matload`, `matsave`, `MatFile`, `.save()/.load()` | matio (.mat MATLAB/Octave/scipy) |
| ParaView | `vtk_write` (maillages), `vtk_write_grid` (grilles) | VTK legacy |
| Divers | `tic toc disp meshgrid sparse SparseBuilder spdiags laplacian2d maxNumCompThreads` | |

## 2. Différences avec MATLAB (à connaître !)

| MATLAB | lmasi++ | Remarque |
|---|---|---|
| `A(1,1)` | `A(0,0)` | **indices à partir de 0** |
| `A .* B` | `A % B` | produit terme à terme |
| `A'` | `A.t()` | transposée |
| `A \ b` | `mldivide(A, b)` | `\` n'existe pas en C++ |
| `zeros(n)` (matrice n×n) | `zeros(n, n)` | `zeros(n)` = **vecteur** de taille n |
| `eye(n)` | `eye(n)` | identique |
| `A(:)` | `vectorise(A)` | |
| `[A B]`, `[A; B]` | `join_rows(A, B)`, `join_cols(A, B)` | |
| `A(2,:)`, `A(:,3)` | `A.row(1)`, `A.col(2)` | |
| `sum(A(:))` | `accu(A)` | |
| `numel(A)`, `size(A,1)` | `A.n_elem`, `A.n_rows` | |
| `trapz(x, y)` | `as_scalar(trapz(x, y))` | renvoie une matrice 1×1 |
| `f = @(x) x.^2` | `auto f = [](double x) { return x*x; };` | fonction anonyme |
| `fprintf('%d\n', k)` | `std::printf("%d\n", k);` | |
| `for i = 1:n` | `for (uword i = 0; i < n; ++i)` | |

L'exemple `bases_matlab.cpp` du paquet lmasi-exemples donne plus de 80 équivalences, chacune avec la ligne MATLAB en commentaire.

## 3. Résoudre `A x = b` : quel solveur choisir ?

| Situation | Appel conseillé |
|---|---|
| Petite matrice dense | `x = mldivide(A, b);` |
| Creuse, jusqu'à ~2-5 millions d'inconnues en 2D | `x = mldivide(A, b);` (direct, robuste) |
| Elliptique (Laplacien, diffusion), SDP, grande taille / 3D | `x = pcg(A, b, {.tol = 1e-8});` (AMG par défaut) |
| Non symétrique (convection-diffusion…) | `x = gmres(A, b, {.tol = 1e-8, .restart = 50});` (ILU(0) par défaut) ou `.precond = Precond::AMG` |
| Même matrice, nombreux seconds membres (pas de temps) | `decomposition dA(A);` puis `x = dA(b);` à chaque pas |

Options (dans cet ordre) : `.tol, .maxit, .restart, .precond, .x0, .verbose, .droptol, .fillfactor`.
Informations de sortie : `SolveInfo info; x = gmres(A, b, {}, &info);` puis `info.flag`, `info.relres`, `info.iter`, `info.time`, `info.method`.

Mesures sur la machine de test (2 cœurs), Laplacien 1000×1000 = **1 million d'inconnues** :

| Méthode | Temps | Itérations |
|---|---|---|
| `mldivide` (CHOLMOD) | 2,2 s | — |
| `pcg` + AMG | 1,0 s | 20 |
| `gmres(50)` + AMG | 1,8 s | 15 |
| `pcg` + IC(0) | 14,9 s | 635 |

## 4. Graphiques

```cpp
figure();                          // nouvelle fenêtre
plot(x, y, "r--o", "données");     // style MATLAB + légende
hold_on(); plot(x, z, "b-");
xlabel("x"); ylabel("u"); title("Résultat \\alpha"); grid(); legend();
subplot(1, 2, 2); surf(X, Y, Z); shading("interp"); colorbar(); colormap("jet");
contourf(X, Y, Z, 12);             // lignes de niveau remplies
patch(faces, noeuds, U, "none");   // une couleur par triangle (volumes finis)
trisurf(tri, x, y, z);             // surface sur maillage triangulaire
savefig("figure.png");             // ou .pdf .svg .gif
show();                            // affiche les fenêtres
```

* **Session X2Go** : `show()` ouvre une fenêtre par figure (zoom et rotation 3D à la souris). Les fenêtres restent ouvertes après la fin du programme.
* **SSH sans écran** (tmux) : `show()` enregistre automatiquement `figure1.png`, `figure2.png`…
* **Animation** : `drawnow()` met à jour la fenêtre ; `VideoWriter v("film.gif", 12); … v.writeVideo(); … v.close();` (ou `.mp4`).
* Indices de `patch`, `trisurf`, `triplot` : **à partir de 0**.
* Lettres grecques comme dans MATLAB : `"\\Delta u"`, `"\\alpha"`, indices `u_h`, exposants `x^2`.

Pour les très grands maillages ou la 3D, écrire un fichier VTK et l'ouvrir dans ParaView (installé sur le serveur) :

```cpp
vtk_write("solution.vtk", noeuds, triangles, {{"u_h", Uh}, {"erreur", err}});
```

## 5. Performances et partage du serveur

* Compilation optimisée automatique (`-O3 -march=native`, OpenMP).
* `lmasi-c++ --fast` retire la vérification des indices (plus rapide dans les boucles qui accèdent à `A(i,j)`), à utiliser une fois le code validé.
* `lmasi-c++ --debug` pour chercher un bug (erreurs mémoire signalées avec la ligne).
* Un programme utilise **16 cœurs par défaut** (le serveur est partagé). Pour un gros calcul :
  `OMP_NUM_THREADS=48 ./mon_programme` ou `maxNumCompThreads(48);` dans le code.
* Calculs longs : lancer dans `tmux` (voir le guide utilisateur).
* Assemblage creux : utiliser `SparseBuilder` (ou `sparse(i, j, v, m, n)`), **jamais** `mat M = zeros(n, n)` pour une matrice de rigidité (n² en mémoire).

## 6. Exemples

Les exemples ne font pas partie de la bibliothèque : ils sont dans le paquet séparé
**lmasi-exemples** (portages de *finite-volume-poisson-2d* et *VFCenter-Generator*,
Laplacien 1 million d'inconnues, équation de la chaleur, aide-mémoire MATLAB → C++).
Ils servent à tester l'installation.

## 7. Projets plus gros (CMake / Makefile)

```bash
g++ -O3 -march=native $(pkg-config --cflags --libs lmasi) main.cpp schema.cpp -o calcul
```

## 8. Désinstallation

```bash
sudo xargs rm -f < /usr/local/share/lmasi-install_manifest.txt
sudo rm -rf /usr/local/share/lmasi
```

## 9. Licences

lmasi++ s'appuie sur des bibliothèques libres : Armadillo (Apache 2.0), Eigen (MPL 2.0), AMGCL (MIT), HiGHS (MIT), OpenBLAS (BSD), matio (BSD), gnuplot, et SuiteSparse (CHOLMOD : LGPL ; UMFPACK et SPQR : GPL). Pour un usage interne au laboratoire, il n'y a aucune contrainte. Si vous **distribuez** un programme compilé avec lmasi++, les conditions de la GPL s'appliquent (code source à fournir).
