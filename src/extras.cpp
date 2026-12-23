// matlab++ — compléments MATLAB de la version 1.2.0 (voir matlab/extras.hpp)
#include "matlab/extras.hpp"

#include <sys/wait.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <stdexcept>

#include "matlab/io.hpp"

namespace matlab::detail::extras {
namespace fs = std::filesystem;

namespace {
bool blank(char c) { return std::isspace(static_cast<unsigned char>(c)) || c == '\0'; }

template <class T>
std::string cformat(const std::string& spec, T v) {
  const int n = std::snprintf(nullptr, 0, spec.c_str(), v);
  if (n < 0) throw std::invalid_argument("format invalide : " + spec);
  std::string s(static_cast<size_t>(n) + 1, '\0');
  std::snprintf(s.data(), s.size(), spec.c_str(), v);
  s.resize(static_cast<size_t>(n));
  return s;
}

// Une conversion %[drapeaux][largeur][.precision]c appliquée à une valeur, règles MATLAB
std::string convert(const std::string& flags, const std::string& width, const std::string& prec, char c,
                    const Arg& a) {
  const std::string head = "%" + flags + width + prec;
  const std::string text = std::string("%") + (flags.find('-') != std::string::npos ? "-" : "") + width;
  if (const auto* s = std::get_if<std::string>(&a.v))
    return cformat(text + (c == 's' ? prec : "") + "s", s->c_str());

  const bool int_conv = std::string("diuxXoc").find(c) != std::string::npos;
  if (const auto* d = std::get_if<double>(&a.v)) {
    if (!std::isfinite(*d))  // MATLAB : NaN, Inf, -Inf
      return cformat(text + "s", std::isnan(*d) ? "NaN" : *d > 0 ? "Inf" : "-Inf");
    if (!int_conv && c != 's') return cformat(head + c, *d);
    if (*d != std::trunc(*d)) return cformat(head + "e", *d);  // comme MATLAB : %d avec 1.5 -> %e
    if (std::abs(*d) >= 9e18) return cformat("%" + flags + width + ".0f", *d);
    return convert(flags, width, prec, c, static_cast<long long>(*d));
  }
  const bool neg_ok = std::holds_alternative<long long>(a.v);
  const long long i = neg_ok ? std::get<long long>(a.v) : 0;
  const unsigned long long u = neg_ok ? 0 : std::get<unsigned long long>(a.v);
  if (!int_conv && c != 's') return cformat(head + c, neg_ok ? double(i) : double(u));
  if (c == 'c') return cformat(text + "c", neg_ok ? int(i) : int(u));
  if (c == 'x' || c == 'X' || c == 'o') return cformat(head + "ll" + c, neg_ok ? (unsigned long long)i : u);
  return neg_ok ? cformat(head + "lld", i) : cformat(head + "llu", u);
}
}  // namespace

// =================================================================== texte
std::string format_args(const std::string& fmt, const std::vector<Arg>& args) {
  std::string out;
  size_t next = 0;
  bool has_conv = false;
  do {
    for (size_t p = 0; p < fmt.size();) {
      if (fmt[p] != '%') { out += fmt[p++]; continue; }
      if (p + 1 < fmt.size() && fmt[p + 1] == '%') { out += '%'; p += 2; continue; }
      size_t q = p + 1;
      auto take = [&](const char* set) {
        const size_t b = q;
        while (q < fmt.size() && std::string(set).find(fmt[q]) != std::string::npos) ++q;
        return fmt.substr(b, q - b);
      };
      const std::string flags = take("-+ 0#"), width = take("0123456789");
      std::string prec;
      if (q < fmt.size() && fmt[q] == '.') { ++q; prec = "." + take("0123456789"); }
      take("lh");  // %ld, %lld, %lu : la taille est déduite de l'argument
      if (q >= fmt.size() || std::string("diuxXocsfFeEgG").find(fmt[q]) == std::string::npos)
        throw std::invalid_argument("format non pris en charge : \"" + fmt + "\"");
      has_conv = true;
      if (next < args.size()) out += convert(flags, width, prec, fmt[q], args[next++]);
      else if (!args.empty()) return out;  // plus de données : MATLAB s'arrête ici
      p = q + 1;
    }
  } while (has_conv && next < args.size());
  return out;
}

std::string num2str(double x) {
  if (std::isnan(x)) return "NaN";
  if (std::isinf(x)) return x > 0 ? "Inf" : "-Inf";
  if (x == 0) return "0";
  if (x == std::trunc(x)) return cformat("%.0f", x);
  const int digits = std::clamp(static_cast<int>(std::floor(std::log10(std::abs(x)))) + 5, 5, 16);
  return cformat("%." + std::to_string(digits) + "g", x);
}

std::string strtrim(const std::string& s) {
  size_t a = 0, b = s.size();
  while (a < b && blank(s[a])) ++a;
  while (b > a && blank(s[b - 1])) --b;
  return s.substr(a, b - a);
}

// =================================================================== messages
std::string message(const std::string& fmt, std::vector<Arg> args) {
  while (!args.empty() && args.back().v.index() == 0) args.pop_back();  // arguments non fournis
  if (args.empty()) return fmt;  // un seul argument : texte recopié tel quel, comme MATLAB
  // error("Projet:nom", "message", ...) : le premier argument est un identifiant
  const bool id = fmt.find(':') != std::string::npos && fmt.back() != ':' &&
                  std::none_of(fmt.begin(), fmt.end(), [](char c) { return blank(c) || c == '%'; });
  if (id && std::holds_alternative<std::string>(args[0].v)) {
    const std::string f = std::get<std::string>(args[0].v);
    args.erase(args.begin());
    return format_args(f, args);
  }
  return format_args(fmt, args);
}
void raise(const std::string& msg) { throw std::runtime_error(msg); }
void warn(const std::string& msg) {
  std::fflush(stdout);
  std::fprintf(stderr, "Warning: %s\n", msg.c_str());
}

// =================================================================== lecture
mat fscanf(std::FILE* f, const std::string& fmt, double m, double n) {
  if (!f) throw std::invalid_argument("fscanf : fichier non ouvert (fopen a renvoyé NULL)");
  const bool column = std::isinf(m) && n == 1;
  auto ok = [](double v) { return v >= 1 && (std::isinf(v) || v == std::trunc(v)); };
  if (!ok(m) || !ok(n) || (std::isinf(m) && !column))
    throw std::invalid_argument("fscanf : taille [m n] invalide (seul n peut valoir Inf, ou [Inf 1])");

  // Découpage du format : blancs, texte littéral, conversions
  struct Item { enum { Space, Literal, Skip, Int, Hex, Real } kind; std::string s; };
  std::vector<Item> items;
  int n_values = 0;
  for (size_t p = 0; p < fmt.size();) {
    if (blank(fmt[p])) { items.push_back({Item::Space, " "}); ++p; continue; }
    if (fmt[p] != '%') { items.push_back({Item::Literal, std::string(1, fmt[p++])}); continue; }
    if (p + 1 < fmt.size() && fmt[p + 1] == '%') { items.push_back({Item::Literal, "%"}); p += 2; continue; }
    size_t q = p + 1;
    const bool skip = q < fmt.size() && fmt[q] == '*';
    if (skip) ++q;
    std::string width;
    while (q < fmt.size() && std::isdigit(static_cast<unsigned char>(fmt[q]))) width += fmt[q++];
    while (q < fmt.size() && (fmt[q] == 'l' || fmt[q] == 'h')) ++q;
    const char c = q < fmt.size() ? fmt[q] : '\0';
    if (skip && c == '[') {
      size_t e = q + 1;
      if (e < fmt.size() && fmt[e] == '^') ++e;
      if (e < fmt.size() && fmt[e] == ']') ++e;
      e = fmt.find(']', e);
      if (e == std::string::npos) throw std::invalid_argument("fscanf : ] manquant dans \"" + fmt + "\"");
      items.push_back({Item::Skip, "%*" + width + fmt.substr(q, e - q + 1) + "%n"});
      q = e;
    } else if (skip && c && std::string("diuxXofeEgGsc").find(c) != std::string::npos) {
      items.push_back({Item::Skip, "%*" + width + c + "%n"});
    } else if (!skip && (c == 'd' || c == 'i' || c == 'u')) {
      items.push_back({Item::Int, "%" + width + "ll" + (c == 'u' ? 'd' : c)});
      ++n_values;
    } else if (!skip && (c == 'x' || c == 'X' || c == 'o')) {
      items.push_back({Item::Hex, "%" + width + "ll" + c});
      ++n_values;
    } else if (!skip && c && std::string("feEgG").find(c) != std::string::npos) {
      items.push_back({Item::Real, "%" + width + "l" + c});
      ++n_values;
    } else {
      throw std::invalid_argument("fscanf : conversion non prise en charge dans \"" + fmt +
                                  "\" (pour lire du texte : fgetl ; pour l'ignorer : %*s)");
    }
    p = q + 1;
  }
  if (n_values == 0) throw std::invalid_argument("fscanf : aucune valeur à lire dans \"" + fmt + "\"");

  const double limit = m * n;
  std::vector<double> v;
  bool go = true;
  while (go) {
    for (const Item& it : items) {
      if (double(v.size()) >= limit && it.kind >= Item::Skip) { go = false; break; }
      switch (it.kind) {
        case Item::Space: (void)!::fscanf(f, " "); break;
        case Item::Literal: {
          const int c = std::fgetc(f);
          if (c != static_cast<unsigned char>(it.s[0])) {
            if (c != EOF) std::ungetc(c, f);
            go = false;
          }
          break;
        }
        case Item::Skip: { int k = -1; (void)!::fscanf(f, it.s.c_str(), &k); go = k >= 0; break; }
        case Item::Int: { long long x; if ((go = ::fscanf(f, it.s.c_str(), &x) == 1)) v.push_back(double(x)); break; }
        case Item::Hex: { unsigned long long x; if ((go = ::fscanf(f, it.s.c_str(), &x) == 1)) v.push_back(double(x)); break; }
        case Item::Real: { double x; if ((go = ::fscanf(f, it.s.c_str(), &x) == 1)) v.push_back(x); break; }
      }
      if (!go) break;
    }
    if (double(v.size()) >= limit) break;
  }
  if (v.empty()) return mat();
  if (column) return mat(vec(v));
  const uword r = static_cast<uword>(m);
  mat A((r), (v.size() + r - 1) / r, arma::fill::zeros);  // dernière colonne complétée par des 0
  std::copy(v.begin(), v.end(), A.memptr());
  return A;
}

bool fgetl(std::FILE* f, std::string& line) {
  line.clear();
  if (!f) throw std::invalid_argument("fgetl : fichier non ouvert (fopen a renvoyé NULL)");
  int c = std::fgetc(f);
  if (c == EOF) return false;
  for (; c != EOF && c != '\n'; c = std::fgetc(f)) line += static_cast<char>(c);
  if (!line.empty() && line.back() == '\r') line.pop_back();  // fichiers Windows
  if (c == '\n' && (c = std::fgetc(f)) != EOF) std::ungetc(c, f);  // rend feof(f) vrai dès la dernière ligne
  return true;
}

std::pair<mat, char> importdata_delim(const std::string& path) {
  mat A = matlab::importdata(path);  // même lecture que importdata
  std::ifstream in(path);
  char delim = ' ';
  for (std::string line; std::getline(in, line);) {
    std::string t = line;
    for (char& ch : t) if (ch == ',' || ch == ';') ch = ' ';
    std::istringstream ss(t);
    bool numeric = false;
    for (std::string tok; ss >> tok;) {
      char* end = nullptr;
      std::strtod(tok.c_str(), &end);
      numeric = end != tok.c_str() && *end == '\0';
      if (!numeric) break;
    }
    if (!numeric) continue;
    const std::string s = strtrim(line);
    delim = ' ';
    for (char d : {',', ';', '\t'}) if (s.find(d) != std::string::npos) { delim = d; break; }
  }
  return {std::move(A), delim};
}

// =================================================================== fichiers et dossiers
namespace {
bool glob(const char* p, const char* s) {  // * = n'importe quelle suite de caractères
  if (!*p) return !*s;
  if (*p == '*') return glob(p + 1, s) || (*s && glob(p, s + 1));
  return *p == *s && glob(p + 1, s + 1);
}
DirEntry entry(const fs::path& folder, const std::string& name) {
  std::error_code ec;
  DirEntry e;
  e.name = name;
  e.folder = folder.string();
  e.isdir = fs::is_directory(folder / name, ec);
  if (!e.isdir) {
    const auto b = fs::file_size(folder / name, ec);
    if (!ec) e.bytes = b;
  }
  return e;
}
}  // namespace

std::vector<DirEntry> dir(const std::string& pattern) {
  std::error_code ec;
  fs::path base = pattern.empty() ? fs::path(".") : fs::path(pattern);
  std::string motif = "*";
  bool hidden = true;  // dir(dossier) montre tout ; un motif avec * ignore les fichiers cachés
  if (!fs::is_directory(base, ec)) {
    hidden = false;
    motif = base.filename().string();
    base = base.has_parent_path() ? base.parent_path() : fs::path(".");
    if (base.string().find('*') != std::string::npos)
      throw std::invalid_argument("dir : * n'est accepté que dans la dernière partie du chemin (" + pattern + ")");
    if (!fs::is_directory(base, ec)) return {};
  }
  const fs::path folder = fs::canonical(base, ec);
  std::vector<std::string> names{".", ".."};
  for (fs::directory_iterator it(base, ec), end; !ec && it != end; it.increment(ec))
    names.push_back(it->path().filename().string());
  std::sort(names.begin(), names.end());
  std::vector<DirEntry> out;
  for (const auto& n : names)
    if ((hidden || n[0] != '.' || motif[0] == '.') && glob(motif.c_str(), n.c_str())) out.push_back(entry(folder, n));
  return out;
}

std::string fullfile(const std::vector<std::string>& parts) {
  std::string f;
  for (const auto& p : parts) {
    if (p.empty()) continue;
    if (!f.empty() && f.back() != '/' && p.front() != '/') f += '/';
    f += p;
  }
  f.erase(std::unique(f.begin(), f.end(), [](char a, char b) { return a == '/' && b == '/'; }), f.end());
  return f;
}

std::tuple<std::string, std::string, std::string> fileparts(const std::string& path) {
  std::string folder, name = path, ext;
  if (const size_t s = path.rfind('/'); s != std::string::npos) {
    folder = s == 0 ? "/" : path.substr(0, s);
    name = path.substr(s + 1);
  }
  if (const size_t d = name.rfind('.'); d != std::string::npos) {
    ext = name.substr(d);
    name.resize(d);
  }
  return {folder, name, ext};
}

bool isfolder(const std::string& path) { std::error_code ec; return fs::is_directory(path, ec); }
bool isfile(const std::string& path) { std::error_code ec; return fs::exists(path, ec) && !fs::is_directory(path, ec); }
int exist(const std::string& path, const std::string& type) {
  if (type != "file" && type != "dir")
    throw std::invalid_argument("exist : type \"file\" ou \"dir\" (une variable C++ existe toujours)");
  if (isfolder(path)) return 7;
  return type == "file" && isfile(path) ? 2 : 0;
}
bool mkdir(const std::string& path) {
  std::error_code ec;
  fs::create_directories(path, ec);
  return isfolder(path);
}
void delete_(const std::string& pattern) {
  std::error_code ec;
  if (isfolder(pattern)) { warn("delete_ : " + pattern + " est un dossier, non supprimé"); return; }
  bool found = false;
  for (const auto& e : dir(pattern)) {
    if (e.isdir) continue;
    found = true;
    if (!fs::remove(fs::path(e.folder) / e.name, ec)) warn("delete_ : impossible de supprimer " + e.name);
  }
  if (!found) warn("delete_ : fichier '" + pattern + "' introuvable");
}

std::pair<int, std::string> system_(const std::string& cmd) {
  std::fflush(nullptr);
  std::FILE* p = ::popen(cmd.c_str(), "r");
  if (!p) throw std::runtime_error("system_ : impossible de lancer " + cmd);
  std::string out;
  char buf[4096];
  for (size_t k; (k = std::fread(buf, 1, sizeof buf, p)) > 0;) out.append(buf, k);
  const int st = ::pclose(p);
  return {WIFEXITED(st) ? WEXITSTATUS(st) : st, out};
}

// =================================================================== graphique
void daspect(double dx, double dy, double dz) {
  if (!(dx > 0 && dx == dy && dy == dz))
    throw std::invalid_argument("daspect : seul le rapport égal daspect(1, 1, 1) est pris en charge");
  matlab::axis_equal();
}

}  // namespace matlab::detail::extras
