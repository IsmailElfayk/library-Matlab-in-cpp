// Tests des compléments 1.2.0. Valeurs attendues relevées dans Octave (sauf mention).
#include <matlab.hpp>

#include <cmath>
#include <filesystem>
#include <iostream>

#include <unistd.h>

using namespace matlab;

static int n_fail = 0, n_ok = 0;
#define CHECK(cond, msg)                                         \
  do {                                                           \
    if (cond) { ++n_ok; std::cout << "  ok    " << msg << "\n"; } \
    else { ++n_fail; std::cout << "  ECHEC " << msg << "\n"; }   \
  } while (0)

template <class F>
static std::string message_de(F f) {
  try { f(); } catch (const std::exception& e) { return e.what(); }
  return "(aucune erreur)";
}
static void ecrire(const std::string& nom, const std::string& s) {
  std::FILE* f = std::fopen(nom.c_str(), "wb");
  std::fwrite(s.data(), 1, s.size(), f);
  std::fclose(f);
}

int main() {
  const std::string racine = (std::filesystem::temp_directory_path() / ("test_extras_" + std::to_string(::getpid()))).string();

  std::cout << "[texte]\n";
  CHECK(num2str(datum::pi) == "3.1416" && num2str(0.5) == "0.5" && num2str(3) == "3", "num2str pi, 0.5, 3");
  CHECK(num2str(123.456) == "123.456" && num2str(1234.56789) == "1234.5679" && num2str(1e-5 / 3) == "3.3333e-06", "num2str réels");
  CHECK(num2str(1e10) == "10000000000" && num2str(uword(7)) == "7" && num2str(-0.0) == "0", "num2str entiers");
  CHECK(num2str(datum::nan) == "NaN" && num2str(-datum::inf) == "-Inf", "num2str NaN, -Inf");
  CHECK(strtrim("  a b \t\n") == "a b" && strtrim(" ") == "" && strtrim("") == "", "strtrim");
  CHECK(sprintf("%d, %d\n", vec{1, 2, 3}) == "1, 2\n3, ", "sprintf réutilise le format, s'arrête sans données");
  CHECK(sprintf("%g %g\n", mat{{1, datum::nan}, {datum::inf, -datum::inf}}) == "1 Inf\nNaN -Inf\n", "sprintf par colonnes, NaN et Inf");
  CHECK(sprintf("%6.2f|", vec{1, datum::nan, datum::inf}) == "  1.00|   NaN|   Inf|", "sprintf largeur avec NaN");
  CHECK(sprintf("%-6d|", vec{1, datum::nan}) == "1     |NaN   |", "sprintf aligné à gauche");
  CHECK(sprintf("%d;", vec()) == ";", "sprintf matrice vide");
  CHECK(sprintf("%d", vec{1.5}) == "1.500000e+00", "sprintf %d avec 1.5 (règle documentée de MATLAB)");
  CHECK(sprintf("%d ", uvec{1, 2}) == "1 2 " && sprintf("x=%5.1f%% ", rowvec{1, 2}) == "x=  1.0% x=  2.0% ", "sprintf uvec, %%");

  std::cout << "[messages]\n";
  const std::string nom = "a.txt";
  CHECK(message_de([&] { error("Fichier %s, ligne %d : %.2f", nom, 3, 0.5); }) == "Fichier a.txt, ligne 3 : 0.50", "error avec format");
  CHECK(message_de([] { error("A:b", "n=%d %s", 3, "k"); }) == "n=3 k", "error avec identifiant");
  CHECK(message_de([] { error("100% x"); }) == "100% x", "error : texte seul recopié tel quel");
  CHECK(message_de([] { error("a:b c %d", 4); }) == "a:b c 4", "error : ce n'est pas un identifiant");
  CHECK(message_de([] { assert_(true, "non"); assert_(true); }) == "(aucune erreur)", "assert_ vrai");
  CHECK(message_de([] { assert_(1 > 2, "k = %d", 7); }) == "k = 7" && message_de([] { assert_(false); }) == "Assertion failed.", "assert_ faux");
  CHECK(message_de([] { warning("essai %d", 1); }) == "(aucune erreur)", "warning n'arrête pas le programme");

  std::cout << "[dossiers]\n";
  CHECK(fullfile("a", "b") == "a/b" && fullfile("a/", "b") == "a/b" && fullfile("a", "/b") == "a/b" && fullfile("a", "", nom) == "a/a.txt" && fullfile("/", "x") == "/x", "fullfile");
  auto fp = [](const char* s) { auto [d, n, e] = fileparts(s); return d + "|" + n + "|" + e; };
  CHECK(fp("a/b/c.txt") == "a/b|c|.txt" && fp("/c.txt") == "/|c|.txt" && fp(".bashrc") == "||.bashrc" && fp("a/b/") == "a/b||" && fp("a.b/c") == "a.b|c|" && fp("x.tar.gz") == "|x.tar|.gz" && fp("/") == "/||", "fileparts");
  const std::string dd = fullfile(racine, "dd");
  CHECK(!isfolder(dd) && exist(dd) == 0 && mkdir(fullfile(dd, "sub")) && mkdir(dd) && isfolder(dd), "mkdir (parents compris, déjà présent)");
  for (const char* n : {"b.txt", "a.txt", ".h", "z.m"}) ecrire(fullfile(dd, n), "abc");
  auto noms = [](const auto& d) { std::string s; for (const auto& e : d) s += e.name + " "; return s; };
  CHECK(noms(dir(dd)) == ". .. .h a.txt b.txt sub z.m ", "dir(dossier)");
  CHECK(noms(dir(dd + "/*.txt")) == "a.txt b.txt " && noms(dir(dd + "/*")) == "a.txt b.txt sub z.m " && dir(dd + "/*.zz").empty(), "dir avec *");
  CHECK(dir(dd + "/a.txt")[0].bytes == 3 && !dir(dd + "/a.txt")[0].isdir && dir(dd + "/sub/..").size() == 7, "dir : taille, type");
  CHECK(exist(dd) == 7 && exist(dd + "/a.txt") == 2 && exist(dd + "/a.txt", "dir") == 0 && isfile(dd + "/a.txt") && !isfile(dd), "exist, isfile");
  delete_(dd + "/*.txt");
  delete_(dd + "/sub");
  CHECK(noms(dir(dd)) == ". .. .h sub z.m ", "delete_ : fichiers visés seulement, jamais un dossier");
  auto [st, out] = system_("echo bonjour; exit 3");
  CHECK(st == 3 && out == "bonjour\n", "system_ : état et sortie");

  std::cout << "[lecture]\n";
  const std::string nt = fullfile(racine, "n.txt");
  ecrire(nt, "3 2\n1 0.5 1.5\n2 2.5 3.5\n3 4.5 nan\n");
  std::FILE* f = std::fopen(nt.c_str(), "r");
  mat h = fscanf(f, "%d %d", 1, 2);
  mat T = fscanf(f, "%d %f %f", 3, datum::inf).t();
  CHECK(h.n_rows == 1 && h(0) == 3 && h(1) == 2, "fscanf [1 2]");
  CHECK(T.n_rows == 3 && T.n_cols == 3 && T(1, 0) == 2 && T(1, 2) == 3.5 && std::isnan(T(2, 2)), "fscanf [3 Inf]'");
  std::rewind(f);
  mat P = fscanf(f, "%f", 4, datum::inf);
  CHECK(P.n_rows == 4 && P.n_cols == 3 && P(3, 0) == 0.5 && P(3, 2) == 0, "fscanf complète la dernière colonne par 0");
  std::rewind(f);
  CHECK(approx_equal(fscanf(f, "%f", 2, 2), mat{{3, 1}, {2, 0.5}}, "absdiff", 0) && fscanf(f, "%f", datum::inf, 1).n_elem == 7, "fscanf [2 2] puis la suite");
  CHECK(fscanf(f, "%f", 1, 1).is_empty(), "fscanf en fin de fichier : vide");
  std::fclose(f);
  ecrire(nt, "# entete\n1, 2\n3, 4\n5");
  f = std::fopen(nt.c_str(), "r");
  std::string s;
  CHECK(fgetl(f, s) && s == "# entete", "fgetl");
  CHECK(approx_equal(fscanf(f, "%d, %d", 2, datum::inf), mat{{1, 3, 5}, {2, 4, 0}}, "absdiff", 0), "fscanf avec texte littéral");
  std::rewind(f);
  CHECK(fscanf(f, "%*[^\n] %d, %d", 1, 2)(1) == 2, "fscanf ignore une ligne avec %*[^\\n]");
  std::fclose(f);
  ecrire(nt, "a\r\n\n  b  \nfin");
  f = std::fopen(nt.c_str(), "r");
  std::string tout;
  while (!feof(f)) { fgetl(f, s); tout += "[" + s + "]"; }
  CHECK(tout == "[a][][  b  ][fin]" && !fgetl(f, s) && s.empty(), "while ~feof / fgetl");
  std::fclose(f);
  ecrire(nt, "x,y\n1,2\n3,4\n");
  auto [A, delim] = importdata_delim(nt);
  CHECK(delim == ',' && approx_equal(A, importdata(nt), "absdiff", 0), "importdata_delim");

  std::cout << "[tests]\n";
  const vec v = {2, 5};
  const umat tri = {{0, 1, 2}, {2, 3, 1}};
  CHECK(ismember(5, v) && ismember(5.0, v) && !ismember(4, v), "ismember scalaire");
  CHECK(ismember(3, tri.row(1)) && !ismember(-1, tri.row(1)) && ismember(0, uvec{1, 0}) && ismember(0, vec{0}) && !ismember(0, vec{2}) && ismember(uword(0), tri), "ismember dans une ligne, une matrice");
  CHECK(isempty(vec()) && isempty(sp_mat()) && isempty(std::string()) && !isempty(v), "isempty");
  CHECK(isvector(v) && isvector(mat(1, 4)) && isvector(mat(1, 1)) && !isvector(mat()) && !isvector(mat(2, 2)), "isvector");
  CHECK(ndims(v) == 2 && ndims(mat(2, 2)) == 2 && ndims(cube(2, 2, 2)) == 3, "ndims");

  std::cout << "[graphique]\n";
  auto script = [&](auto g) { figure(1); clf(); plot(v, v); g(); return gnuplot_script(); };
  CHECK(script([] { daspect(1, 1, 1); }) == script([] { axis_equal(); }) && script([] {}) != script([] { axis_equal(); }), "daspect(1,1,1) = axis_equal()");
  CHECK(message_de([] { daspect(1, 2, 1); }) != "(aucune erreur)", "daspect(1,2,1) : refusé clairement");

  std::filesystem::remove_all(racine);
  std::cout << "\n" << n_ok << " tests réussis, " << n_fail << " échecs\n";
  return n_fail == 0 ? 0 : 1;
}
