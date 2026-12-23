// matlab++ — compléments MATLAB de la version 1.2.0 (texte, fichiers, messages, tests)
//
//   Texte     : num2str  strtrim  sprintf(fmt, M)
//   Messages  : error  warning  assert_
//   Lecture   : fscanf(f, fmt, m, n)  fgetl  importdata_delim
//   Dossiers  : dir  fullfile  fileparts  exist  isfile  isfolder  mkdir  delete_  system_
//   Tests     : ismember(x, v) avec x scalaire  isempty  isvector  ndims
//   Graphique : daspect
//
//   AUCUN CONFLIT AVEC LE CODE EXISTANT :
//   - ces fonctions sont des modèles (templates) : si un programme définit déjà sa
//     propre fonction du même nom (ex. std::string num2str(double)), c'est la SIENNE
//     qui est appelée, comme avant ;
//   - aucun nom d'Armadillo n'est repris (unique, norm, hypot... restent intacts) ;
//   - pour retrouver exactement l'API 1.1.0 :
//         #define MATLAB_NO_EXTRAS     // AVANT #include <matlab.hpp>
//     Utile si un programme a une VARIABLE GLOBALE nommée error, dir, exist...
#pragma once

#include <cstdio>
#include <string>
#include <tuple>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

#include "core.hpp"
#include "plot.hpp"

namespace matlab {

// (interne) code compilé dans src/extras.cpp
namespace detail::extras {
// Argument de error / warning / sprintf : nombre ou texte. La conversion implicite est
// volontaire : elle passe toujours APRÈS une fonction définie par l'utilisateur.
struct Arg {
  std::variant<std::monostate, long long, unsigned long long, double, std::string> v;
  Arg() = default;
  Arg(const char* s) : v(std::string(s)) {}
  Arg(const std::string& s) : v(s) {}
  Arg(char c) : v(std::string(1, c)) {}
  template <class T>
    requires std::is_arithmetic_v<T>
  Arg(T x) {
    if constexpr (std::is_floating_point_v<T>) v = static_cast<double>(x);
    else if constexpr (std::is_signed_v<T>) v = static_cast<long long>(x);
    else v = static_cast<unsigned long long>(x);
  }
};

// Un élément renvoyé par dir()
struct DirEntry {
  std::string name;    // nom seul
  std::string folder;  // dossier qui le contient (chemin absolu)
  uword bytes = 0;     // taille (0 pour un dossier)
  bool isdir = false;
};

std::string format_args(const std::string& fmt, const std::vector<Arg>& args);
std::string message(const std::string& fmt, std::vector<Arg> args);
[[noreturn]] void raise(const std::string& msg);
void warn(const std::string& msg);
std::string num2str(double x);
std::string strtrim(const std::string& s);
mat fscanf(std::FILE* f, const std::string& fmt, double m, double n);
bool fgetl(std::FILE* f, std::string& line);
std::pair<mat, char> importdata_delim(const std::string& path);
std::vector<DirEntry> dir(const std::string& pattern);
std::string fullfile(const std::vector<std::string>& parts);
std::tuple<std::string, std::string, std::string> fileparts(const std::string& path);
int exist(const std::string& path, const std::string& type);
bool isfile(const std::string& path);
bool isfolder(const std::string& path);
bool mkdir(const std::string& path);
void delete_(const std::string& pattern);
std::pair<int, std::string> system_(const std::string& cmd);
void daspect(double dx, double dy, double dz);
}  // namespace detail::extras

// ---------------------------------------------------------------- texte
// num2str(x) : "3", "0.5", "3.1416" (4 décimales au plus dès que |x| >= 1), "NaN", "Inf"
template <class = void>
std::string num2str(double x) { return detail::extras::num2str(x); }

// strtrim(s) : retire les blancs au début et à la fin
template <class = void>
std::string strtrim(const std::string& s) { return detail::extras::strtrim(s); }

// sprintf(fmt, M) : comme MATLAB, parcourt M colonne par colonne et réutilise fmt
// autant de fois que nécessaire. Écrit NaN et Inf (et non nan, inf).
//     std::string s = sprintf("%g %g\n", M.t());   // M à 2 colonnes : une ligne de texte par ligne
// Le sprintf(tampon, fmt, ...) du C reste disponible, inchangé.
template <class T, class D>
std::string sprintf(const std::string& fmt, const Base<T, D>& M) {
  const unwrap<D> U(M.get_ref());
  std::vector<detail::extras::Arg> a;
  a.reserve(U.M.n_elem);
  for (uword k = 0; k < U.M.n_elem; ++k) a.push_back(U.M[k]);
  return detail::extras::format_args(fmt, a);
}

// ---------------------------------------------------------------- messages
// error(fmt, ...) : lève std::runtime_error avec le message formaté.
//     error("Fichier %s introuvable (code %d)", nom, k);      // nom : std::string ou const char*
//     error("Projet:fichier", "Fichier %s introuvable", nom); // identifiant accepté (non affiché)
// 8 valeurs au plus (de même pour warning et assert_).
template <class = void>
[[noreturn]] void error(const std::string& fmt, const detail::extras::Arg& a1 = {}, const detail::extras::Arg& a2 = {},
           const detail::extras::Arg& a3 = {}, const detail::extras::Arg& a4 = {},
           const detail::extras::Arg& a5 = {}, const detail::extras::Arg& a6 = {},
           const detail::extras::Arg& a7 = {}, const detail::extras::Arg& a8 = {}) {
  detail::extras::raise(detail::extras::message(fmt, {a1, a2, a3, a4, a5, a6, a7, a8}));
}

// warning(fmt, ...) : écrit « Warning: ... » sur la sortie d'erreur et continue
template <class = void>
void warning(const std::string& fmt, const detail::extras::Arg& a1 = {}, const detail::extras::Arg& a2 = {},
           const detail::extras::Arg& a3 = {}, const detail::extras::Arg& a4 = {},
           const detail::extras::Arg& a5 = {}, const detail::extras::Arg& a6 = {},
           const detail::extras::Arg& a7 = {}, const detail::extras::Arg& a8 = {}) {
  detail::extras::warn(detail::extras::message(fmt, {a1, a2, a3, a4, a5, a6, a7, a8}));
}

// assert_(cond) / assert_(cond, fmt, ...) : error si cond est faux.
// (assert est une macro du C, d'où le _ final ; assert_ reste actif avec -DNDEBUG)
template <class = void>
void assert_(bool cond) { if (!cond) detail::extras::raise("Assertion failed."); }
template <class = void>
void assert_(bool cond, const std::string& fmt, const detail::extras::Arg& a1 = {}, const detail::extras::Arg& a2 = {},
           const detail::extras::Arg& a3 = {}, const detail::extras::Arg& a4 = {},
           const detail::extras::Arg& a5 = {}, const detail::extras::Arg& a6 = {},
           const detail::extras::Arg& a7 = {}, const detail::extras::Arg& a8 = {}) {
  if (!cond) detail::extras::raise(detail::extras::message(fmt, {a1, a2, a3, a4, a5, a6, a7, a8}));
}

// ---------------------------------------------------------------- lecture de fichiers
// A = fscanf(f, fmt, [m n]) : remplit A COLONNE PAR COLONNE en réutilisant fmt.
//     mat T = fscanf(f, "%d %f %f", 3, datum::inf).t();   // [3 Inf] puis transposée
//     mat v = fscanf(f, "%f", datum::inf, 1);             // tout le fichier, en colonne
// Le fscanf(f, fmt, &x, ...) du C reste disponible, inchangé.
// Formats : %d %i %u %x %o %f %e %g, %*... (lu et ignoré) et texte littéral.
template <class = void>
mat fscanf(std::FILE* f, const char* fmt, double m, double n) { return detail::extras::fscanf(f, fmt, m, n); }
template <class = void>
mat fscanf(std::FILE* f, const std::string& fmt, double m, double n) {
  return detail::extras::fscanf(f, fmt, m, n);
}

// fgetl(f, ligne) : ligne suivante sans le retour à la ligne ; false à la fin du fichier.
//     std::string s;  while (fgetl(f, s)) { ... }
// feof(f) du C est vrai dès que la dernière ligne est lue, comme dans MATLAB.
template <class = void>
bool fgetl(std::FILE* f, std::string& line) { return detail::extras::fgetl(f, line); }

// [A, delim] = importdata(f)  ->  auto [A, delim] = importdata_delim(f);
// (nom distinct : importdata(f) reste exactement la même fonction)
template <class = void>
std::pair<mat, char> importdata_delim(const std::string& path) { return detail::extras::importdata_delim(path); }

// ---------------------------------------------------------------- fichiers et dossiers
// d = dir(dossier) ou dir("dossier/*.txt") : éléments .name .folder .bytes .isdir, triés par
// nom. Comme MATLAB, dir(dossier) contient aussi "." et "..". Vide si rien ne correspond.
template <class = void>
std::vector<detail::extras::DirEntry> dir(const std::string& pattern = ".") { return detail::extras::dir(pattern); }

// fullfile("a", "b", "c.txt") = "a/b/c.txt"   (6 parties au plus ; les vides sont ignorées)
template <class = void>
std::string fullfile(const std::string& a, const std::string& b, const std::string& c = "",
                     const std::string& d = "", const std::string& e = "", const std::string& f = "") {
  return detail::extras::fullfile({a, b, c, d, e, f});
}

// auto [chemin, nom, ext] = fileparts("a/b/c.txt");   // "a/b", "c", ".txt"
template <class = void>
std::tuple<std::string, std::string, std::string> fileparts(const std::string& path) {
  return detail::extras::fileparts(path);
}

// exist(chemin) : 2 = fichier, 7 = dossier, 0 = absent. type : "file" ou "dir" (dossier seul).
// Ne concerne que les fichiers : une variable C++ existe toujours.
template <class = void>
int exist(const std::string& path, const std::string& type = "file") { return detail::extras::exist(path, type); }
template <class = void>
bool isfile(const std::string& path) { return detail::extras::isfile(path); }
template <class = void>
bool isfolder(const std::string& path) { return detail::extras::isfolder(path); }

// mkdir(chemin) : crée le dossier et ses parents ; true si le dossier existe à la fin
template <class = void>
bool mkdir(const std::string& path) { return detail::extras::mkdir(path); }

// delete_("f.txt"), delete_("*.o") : supprime des FICHIERS, définitivement (jamais un dossier).
// (delete est un mot réservé en C++)
template <class = void>
void delete_(const std::string& pattern) { detail::extras::delete_(pattern); }

// auto [status, out] = system_("ls");   // (system du C, inchangé, ne renvoie pas la sortie)
template <class = void>
std::pair<int, std::string> system_(const std::string& cmd) { return detail::extras::system_(cmd); }

// ---------------------------------------------------------------- tests
// ismember(x, v) avec x scalaire -> bool. Les versions vectorielles (setops.hpp) sont inchangées.
template <class S, class T>
  requires std::is_arithmetic_v<S>
bool ismember(S x, const Col<T>& v) {
  for (uword k = 0; k < v.n_elem; ++k) {
    if constexpr (std::is_integral_v<S> && std::is_integral_v<T>) {
      // -1 (signé) n'est jamais égal à un entier non signé
      if (x == S(v[k]) && T(x) == v[k] && (x < S(0)) == (v[k] < T(0))) return true;
    } else if (double(x) == double(v[k])) return true;
  }
  return false;
}
template <class S, class T, class D>   // matrices, lignes T.row(i), expressions
  requires std::is_arithmetic_v<S>
bool ismember(S x, const Base<T, D>& M) { return matlab::ismember(x, Col<T>(vectorise(M.get_ref()))); }

// isempty(A) : matrices et vecteurs Armadillo, std::string, std::vector
template <class T>
  requires requires(const T& a) { a.is_empty(); } || requires(const T& a) { a.empty(); }
bool isempty(const T& a) {
  if constexpr (requires { a.is_empty(); }) return a.is_empty();
  else return a.empty();
}
// isvector(A) : une seule ligne ou une seule colonne (un scalaire 1x1 aussi, comme MATLAB)
template <class T>
  requires requires(const T& a) { a.n_rows; a.n_cols; }
bool isvector(const T& a) {
  if constexpr (requires { a.n_slices; }) return a.n_slices == 1 && (a.n_rows == 1 || a.n_cols == 1);
  else return a.n_rows == 1 || a.n_cols == 1;
}
// ndims(A) : 2 (vecteurs compris, comme MATLAB), 3 pour un cube
template <class T>
  requires requires(const T& a) { a.n_rows; a.n_cols; }
uword ndims(const T& a) {
  if constexpr (requires { a.n_slices; }) return a.n_slices == 1 ? 2 : 3;
  else return 2;
}

// ---------------------------------------------------------------- graphique
// daspect(1, 1, 1) = axis_equal(). Tout autre rapport lève une erreur (non géré).
template <class = void>
void daspect(double dx, double dy, double dz) { detail::extras::daspect(dx, dy, dz); }

}  // namespace matlab
