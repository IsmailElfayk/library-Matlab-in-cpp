// Tests de matlab++ : chaque fonction est comparée à une valeur connue.
#include <matlab.hpp>

#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>

using namespace matlab;

static int n_fail = 0, n_ok = 0;
#define CHECK(cond, msg)                                         \
  do {                                                           \
    if (cond) { ++n_ok; std::cout << "  ok    " << msg << "\n"; } \
    else { ++n_fail; std::cout << "  ECHEC " << msg << "\n"; }   \
  } while (0)

int main() {
  std::cout << version() << " — threads : " << maxNumCompThreads() << "\n";
  arma_rng::set_seed(42);

  std::cout << "[construction]\n";
  {
    sp_mat S = sparse(uvec{0, 0, 1}, uvec{0, 0, 1}, vec{1.0, 2.0, 5.0}, 2, 2);
    CHECK(S(0, 0) == 3.0 && S(1, 1) == 5.0, "sparse additionne les doublons");
    sp_mat T = spdiags(join_rows(-ones(5), 2 * ones(5), -ones(5)), ivec{-1, 0, 1}, 5, 5);
    mat Td(T);
    CHECK(Td(0, 0) == 2 && Td(1, 0) == -1 && Td(0, 1) == -1 && accu(abs(Td)) == 5 * 2 + 8, "spdiags tridiagonale");
    sp_mat P = gallery_poisson(10);
    CHECK(P.n_rows == 100 && P.n_nonzero == 460 && P(0, 0) == 4.0, "gallery_poisson(10)");
    auto [X, Y] = meshgrid(linspace(0, 1, 3), linspace(0, 2, 4));
    CHECK(X.n_rows == 4 && X.n_cols == 3 && X(3, 2) == 1.0 && Y(3, 0) == 2.0, "meshgrid");
  }

  std::cout << "[mldivide dense]\n";
  {
    mat M = randn(200, 200);
    mat A = M.t() * M + 200 * eye(200);
    vec xe = randn(200), b = A * xe;
    CHECK(norm(mldivide(A, b) - xe) / norm(xe) < 1e-12, "SPD 200x200");
    mat B = randn(200, 200);
    CHECK(norm(mldivide(B, B * xe) - xe) / norm(xe) < 1e-9, "quelconque 200x200");
    mat R = randn(300, 50);
    vec rhs = randn(300);
    vec xls = mldivide(R, rhs);
    CHECK(norm(R.t() * (R * xls - rhs)) < 1e-9, "moindres carrés rectangulaire");
  }

  std::cout << "[mldivide creux]\n";
  {
    const uword n = 100;
    sp_mat A = gallery_poisson(n);  // 10 000 inconnues
    vec xe = randu(A.n_rows), b = A * xe;
    SolveInfo inf;
    vec x = mldivide(A, b, &inf);
    CHECK(norm(x - xe) / norm(xe) < 1e-10 && inf.method.find("CHOLMOD") != std::string::npos,
          "SPD -> " + inf.method);
    sp_mat C = A;
    C.diag(1) -= 0.3 * ones(C.n_rows - 1);  // convection -> non symétrique
    vec bc = C * xe;
    x = mldivide(C, bc, &inf);
    CHECK(norm(x - xe) / norm(xe) < 1e-10 && inf.method.find("UMFPACK") != std::string::npos,
          "non symétrique -> " + inf.method);
    sp_mat L = trimatl(A);
    x = mldivide(L, vec(L * xe), &inf);
    CHECK(norm(x - xe) / norm(xe) < 1e-10, "triangulaire -> " + inf.method);
    sp_mat R = sprandn(400, 60, 0.1) + speye(400, 60);
    vec rhs = randn(400);
    x = mldivide(R, rhs, &inf);
    CHECK(norm(R.t() * (R * x - rhs)) < 1e-8, "rectangulaire -> " + inf.method);
    mat XB = mldivide(A, mat(join_rows(b, 2 * b)));
    CHECK(norm(XB.col(1) - 2 * xe) / norm(xe) < 1e-10, "plusieurs seconds membres");
  }

  std::cout << "[itératifs]\n";
  {
    sp_mat A = gallery_poisson(150);  // 22 500 inconnues
    vec xe = randu(A.n_rows), b = A * xe;
    for (Precond p : {Precond::None, Precond::Jacobi, Precond::IC, Precond::AMG}) {
      SolveInfo inf;
      vec x = pcg(A, b, {.tol = 1e-10, .maxit = 5000, .restart = 50, .precond = p}, &inf);
      CHECK(inf.flag == 0 && norm(x - xe) / norm(xe) < 1e-6,
            inf.method + " : " + std::to_string(inf.iter) + " it, " + std::to_string(inf.time) + " s");
    }
    // convection-diffusion décentrée amont : -Δu + c ∂u/∂x (matrice non symétrique)
    const uword n = 150;
    SparseBuilder Tc(n * n, n * n);
    for (uword j = 0; j < n; ++j)
      for (uword i = 0; i < n; ++i) {
        const uword k = i + n * j;
        Tc.add(k, k, 2.0);
        if (i > 0) Tc.add(k, k - 1, -2.0);
      }
    sp_mat C = A + Tc.build();
    vec bc = C * xe;
    for (Precond p : {Precond::None, Precond::Jacobi, Precond::ILU, Precond::ILUT, Precond::AMG}) {
      SolveInfo inf;
      vec x = gmres(C, bc, {.tol = 1e-10, .maxit = 5000, .restart = 50, .precond = p}, &inf);
      CHECK(inf.flag == 0 && norm(x - xe) / norm(xe) < 1e-5,
            inf.method + " : " + std::to_string(inf.iter) + " it, " + std::to_string(inf.time) + " s");
      x = bicgstab(C, bc, {.tol = 1e-10, .maxit = 5000, .precond = p}, &inf);
      CHECK(inf.flag == 0 && norm(x - xe) / norm(xe) < 1e-5,
            inf.method + " : " + std::to_string(inf.iter) + " it, " + std::to_string(inf.time) + " s");
    }
    SolveInfo inf;
    vec x = pcg(A, b, {.tol = 1e-12, .maxit = 3}, &inf);
    CHECK(inf.flag == 1, "maxit trop petit -> flag = 1");
    x = gmres(C, bc, {.tol = 1e-10, .x0 = xe}, &inf);
    CHECK(inf.iter <= 1, "x0 = solution -> 0 itération");
  }

  std::cout << "[decomposition]\n";
  {
    sp_mat A = gallery_poisson(80);
    decomposition dA(A);
    vec xe = randu(A.n_rows);
    CHECK(dA.type() == "cholmod" && norm(dA(A * xe) - xe) / norm(xe) < 1e-10, "creuse SPD (" + dA.type() + ")");
    sp_mat C = A;
    C.diag(1) += 0.7 * ones(C.n_rows - 1);
    decomposition dC(C);
    CHECK(dC.type() == "umfpack" && norm(dC.solve(vec(C * xe)) - xe) / norm(xe) < 1e-10, "creuse non sym (" + dC.type() + ")");
    mat D = randn(50, 50);
    decomposition dD(D);
    vec y = randn(50);
    CHECK(norm(dD(D * y) - y) / norm(y) < 1e-9, "dense (" + dD.type() + ")");
    mat S = D.t() * D + eye(50, 50);
    decomposition dS(S);
    CHECK(dS.type() == "chol-dense" && norm(dS(S * y) - y) / norm(y) < 1e-9, "dense SPD (" + dS.type() + ")");
  }

  std::cout << "[optimisation]\n";
  {
    // exemple du dépôt VFCenter-Generator : min x1 + x2, x1 + x2 = 3, x >= 0
    auto r = linprog(vec{1, 1}, mat(), vec(), mat{{1, 1}}, vec{3}, zeros(2));
    CHECK(r.exitflag == 1 && std::abs(r.fval - 3) < 1e-9, "linprog (exemple VFCenter) fval = 3");
    // min -x - 2y  s.c. x + y <= 4, x + 3y <= 6, x,y >= 0 -> (3, 1), f = -5
    r = linprog(vec{-1, -2}, mat{{1, 1}, {1, 3}}, vec{4, 6}, {}, {}, zeros(2));
    CHECK(r.exitflag == 1 && norm(r.x - vec{3, 1}) < 1e-8 && std::abs(r.fval + 5) < 1e-9, "linprog 2D, solution (3,1)");
    r = linprog(vec{-1, -1}, mat{{1, -1}}, vec{1}, {}, {}, zeros(2));
    CHECK(r.exitflag == -3, "linprog non borné -> exitflag -3");
    r = linprog(vec{1, 1}, mat{{1, 1}}, vec{-1}, {}, {}, zeros(2));
    CHECK(r.exitflag == -2, "linprog infaisable -> exitflag -2");
    sp_mat As(mat{{1, 1}, {1, 3}});
    r = linprog(vec{-1, -2}, As, vec{4, 6}, sp_mat(), vec(), zeros(2));
    CHECK(r.exitflag == 1 && std::abs(r.fval + 5) < 1e-9, "linprog matrices creuses");
    // sac à dos : max 5a + 4b + 3c, 2a + 3b + c <= 5, 4a + b + 2c <= 11, 3a + 4b + 2c <= 8, entiers >= 0
    r = intlinprog(vec{-5, -4, -3}, uvec{0, 1, 2}, mat{{2, 3, 1}, {4, 1, 2}, {3, 4, 2}}, vec{5, 11, 8}, {}, {}, zeros(3));
    CHECK(r.exitflag == 1 && std::abs(r.fval + 13) < 1e-9, "intlinprog optimum entier = -13");
    // min 1/2(x^2 + y^2) - x - y, x + y <= 1  -> (0.5, 0.5)
    r = quadprog(eye(2, 2), vec{-1, -1}, mat{{1, 1}}, vec{1});
    CHECK(r.exitflag == 1 && norm(r.x - vec{0.5, 0.5}) < 1e-6, "quadprog (0.5, 0.5)");
  }

  std::cout << "[ode45, integral, fzero]\n";
  {
    auto sol = ode45([](double, const vec& y) { return vec(-y); }, vec{0, 1}, vec{1.0});
    CHECK(std::abs(sol.y(sol.y.n_rows - 1, 0) - std::exp(-1.0)) < 1e-4 && sol.t(sol.t.n_elem - 1) == 1.0,
          "ode45 y' = -y (" + std::to_string(sol.nsteps) + " pas, " + std::to_string(sol.t.n_elem) + " sorties)");
    auto osc = ode45([](double, const vec& y) { return vec{y(1), -y(0)}; }, linspace(0, 2 * datum::pi, 9), vec{1.0, 0.0},
                     {.RelTol = 1e-8, .AbsTol = 1e-10});
    CHECK(osc.t.n_elem == 9 && std::abs(osc.y(8, 0) - 1.0) < 1e-6 && std::abs(osc.y(2, 0)) < 1e-6,
          "ode45 oscillateur, sorties imposées");
    auto vdp = ode45([](double, const vec& y) { return vec{y(1), (1 - y(0) * y(0)) * y(1) - y(0)}; }, vec{0, 20},
                     vec{2.0, 0.0});
    CHECK(vdp.nsteps > 10 && vdp.nsteps < 1000, "ode45 Van der Pol mu=1 (" + std::to_string(vdp.nsteps) + " pas, MATLAB ~ 60)");
    CHECK(std::abs(integral([](double x) { return std::sin(x); }, 0, datum::pi) - 2) < 1e-10, "integral sin = 2");
    CHECK(std::abs(integral([](double x) { return std::exp(-x * x); }, -datum::inf, datum::inf) - std::sqrt(datum::pi)) < 1e-8,
          "integral exp(-x^2) sur R = sqrt(pi)");
    CHECK(std::abs(integral([](double x) { return std::sqrt(x); }, 0, 1) - 2.0 / 3) < 1e-8, "integral sqrt sur [0,1]");
    CHECK(std::abs(integral([](double x) { return 1 / (x * x); }, 1, datum::inf) - 1) < 1e-8, "integral 1/x^2 sur [1,inf)");
    CHECK(std::abs(fzero([](double x) { return std::cos(x) - x; }, 1.0) - 0.739085133215161) < 1e-12, "fzero cos(x) = x");
    CHECK(std::abs(fzero([](double x) { return x * x - 2; }, vec{0, 2}) - std::sqrt(2.0)) < 1e-13, "fzero intervalle sqrt(2)");
  }

  std::cout << "[fichiers]\n";
  {
    {  // fichier avec en-têtes texte, comme les maillages du labo
      std::ofstream f("/tmp/matlab_mesh.txt");
      f << " Le tableau ci dessous contient les informations\n nbt\n 1.0E+00 2.0E+00\n3.5 4.5\n";
    }
    mat E = importdata("/tmp/matlab_mesh.txt");
    CHECK(E.n_rows == 2 && E.n_cols == 2 && E(1, 1) == 4.5, "importdata ignore les en-têtes");
    mat M = randn(7, 3);
    sp_mat S = sprandn(30, 20, 0.2);
    matsave("/tmp/matlab_test.mat", {{"M", M}, {"v", vec{1, 2, 3}}});
    {
      MatFile F("/tmp/matlab_test.mat", "a");
      F.write("S", S);
    }
    MatFile F("/tmp/matlab_test.mat");
    auto names = F.names();
    CHECK(names.size() == 3, "MatFile : 3 variables");
    CHECK(approx_equal(F.read("M"), M, "absdiff", 0) && approx_equal(mat(F.read_sparse("S")), mat(S), "absdiff", 0),
          ".mat dense + creuse (aller-retour exact)");
    writematrix(M, "/tmp/matlab_test.txt");
    CHECK(approx_equal(importdata("/tmp/matlab_test.txt"), M, "absdiff", 1e-14), "writematrix / importdata");
    mat nodes = {{0, 0}, {1, 0}, {0, 1}, {1, 1}};
    umat tri = {{0, 1, 2}, {1, 3, 2}};
    vtk_write("/tmp/matlab_test.vtk", nodes, tri, {{"u", vec{1, 2}}}, {{"v", vec{1, 2, 3, 4}}});
    CHECK(std::filesystem::file_size("/tmp/matlab_test.vtk") > 100, "vtk_write");
  }

  std::cout << "[graphiques]\n";
  {
    vec x = linspace(0, 2 * datum::pi, 100);
    figure();
    subplot(2, 2, 1);
    plot(x, sin(x), "b-", "sin");
    hold_on();
    plot(x, cos(x), "r--o", "cos");
    title("Courbes \\alpha");
    legend();
    grid();
    subplot(2, 2, 2);
    auto [X, Y] = meshgrid(linspace(-2, 2, 40), linspace(-2, 2, 40));
    mat Z = exp(-square(X) - square(Y));
    surf(X, Y, Z);
    colorbar();
    subplot(2, 2, 3);
    contourf(X, Y, Z, 8);
    subplot(2, 2, 4);
    mat V = {{0, 0}, {1, 0}, {0, 1}, {1, 1}};
    patch(umat{{0, 1, 2}, {1, 3, 2}}, V, vec{1, 2});
    savefig("/tmp/matlab_test.png");
    CHECK(std::filesystem::exists("/tmp/matlab_test.png") && std::filesystem::file_size("/tmp/matlab_test.png") > 10000,
          "savefig PNG (4 sous-figures)");
    savefig("/tmp/matlab_test.pdf");
    CHECK(std::filesystem::file_size("/tmp/matlab_test.pdf") > 5000, "savefig PDF");
    close_all();
  }

  std::cout << "[setops (v1.1.0)]\n";
  {
    // unique_stable : ordre d'apparition conservé
    uvec us = unique_stable(uvec{3, 1, 3, 2, 1, 4});
    CHECK(us.n_elem == 4 && us(0) == 3 && us(1) == 1 && us(2) == 2 && us(3) == 4,
          "unique_stable garde l'ordre d'apparition");
    // intersect : trié, unique
    vec it = intersect(vec{4, 2, 2, 5}, vec{5, 2, 9});
    CHECK(it.n_elem == 2 && it(0) == 2 && it(1) == 5, "intersect trié unique");
    // set_union
    ivec un = set_union(ivec{3, 1}, ivec{2, 1, 4});
    CHECK(un.n_elem == 4 && un(0) == 1 && un(3) == 4, "set_union trié unique");
    // setdiff
    uvec sd = setdiff(uvec{1, 2, 3, 4}, uvec{2, 4});
    CHECK(sd.n_elem == 2 && sd(0) == 1 && sd(1) == 3, "setdiff a sans b");
    // ismember + localisation
    ivec loc;
    uvec tf = ismember(vec{5, 7, 2}, vec{2, 5, 2}, loc);
    CHECK(tf(0) == 1 && tf(1) == 0 && tf(2) == 1, "ismember 0/1");
    CHECK(loc(0) == 1 && loc(1) == -1 && loc(2) == 0, "ismember loc (0-based, -1 si absent)");
    // accumarray : assemblage
    vec ac = accumarray(uvec{0, 2, 0, 1}, vec{10, 5, 1, 7}, 3);
    CHECK(ac.n_elem == 3 && ac(0) == 11 && ac(1) == 7 && ac(2) == 5, "accumarray somme par indice");
    vec cnt = accumarray(uvec{0, 0, 2}, 1.0);
    CHECK(cnt.n_elem == 3 && cnt(0) == 2 && cnt(1) == 0 && cnt(2) == 1, "accumarray comptage");
    // unique_rows
    mat ur = unique_rows(mat{{1, 2}, {0, 1}, {1, 2}});
    CHECK(ur.n_rows == 2 && ur(0, 0) == 0 && ur(1, 0) == 1, "unique_rows lignes uniques triées");
  }

  std::cout << "\n" << n_ok << " tests réussis, " << n_fail << " échecs\n";
  return n_fail == 0 ? 0 : 1;
}
