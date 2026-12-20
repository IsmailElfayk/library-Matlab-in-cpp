// Graphiques « style MATLAB » produits par gnuplot (fenêtres qt/x11, PNG, PDF, SVG, GIF, MP4)
#include "matlab/plot.hpp"

#include <unistd.h>

#include <algorithm>
#include <array>
#include <cstring>
#include <charconv>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <map>
#include <stdexcept>
#include <thread>

namespace matlab {

namespace {

// ===================================================================== modèle
enum class Kind { Line, Grid3D, GridMesh, Contour, ContourF, Image, Poly2D, Poly3D, Vectors, Labels };

struct Series {
  Kind kind;
  std::string data;   // contenu du datablock gnuplot
  std::string style;  // fin de la commande plot (with ... )
  std::string label;
  std::vector<double> levels;  // contours
  bool edges = false;          // arêtes noires (patch / trisurf / surf facetté)
};

struct Axes {
  std::vector<Series> s;
  bool hold = false;
  std::string title, xlabel, ylabel, zlabel;
  bool grid = false, equal = false, tight = false, colorbar = false, legend = true;
  bool logx = false, logy = false, ij = false;
  bool hx = false, hy = false, hz = false, hc = false;
  double xl[2]{}, yl[2]{}, zl[2]{}, cl[2]{};
  std::string cmap = "parula";
  std::string shading;  // "" = automatique
  double az = -37.5, el = 30;
  bool view2d = false;
  int color_index = 0;
};

struct Fig {
  int id = 1;
  int rows = 1, cols = 1, cur = 0;
  int w = 900, h = 700;
  std::vector<Axes> ax = std::vector<Axes>(1);
  FILE* win = nullptr;
  bool dirty = false;
};

std::map<int, Fig>& figs() {
  // jamais détruit : AutoShow l'utilise à la fin du programme
  static auto* m = new std::map<int, Fig>;
  return *m;
}
int g_cur = 0;
bool g_auto_show_done = false;
int g_maxcolors = 0;  // > 0 pendant l'écriture d'un GIF (256 couleurs au plus)

Fig& gcf() {
  auto& F = figs();
  if (F.empty() || !F.count(g_cur)) figure();
  return F[g_cur];
}
Axes& gca() {
  Fig& f = gcf();
  f.dirty = true;
  return f.ax[f.cur];
}

// ===================================================================== utilitaires texte
void num(std::string& out, double v) {
  if (std::isnan(v)) {
    out += "NaN";
    return;
  }
  if (std::isinf(v)) {
    out += v > 0 ? "1e308" : "-1e308";
    return;
  }
  char buf[32];
  auto r = std::to_chars(buf, buf + sizeof buf, v, std::chars_format::general, 10);
  out.append(buf, r.ptr);
}

// TeX (MATLAB) -> UTF-8 pour les lettres grecques et symboles courants, puis échappement
std::string q(const std::string& s) {
  static const std::pair<const char*, const char*> tex[] = {
      {"\\alpha", "α"},  {"\\beta", "β"},     {"\\gamma", "γ"},  {"\\delta", "δ"},  {"\\epsilon", "ε"},
      {"\\varepsilon", "ε"}, {"\\zeta", "ζ"}, {"\\eta", "η"},    {"\\theta", "θ"},  {"\\kappa", "κ"},
      {"\\lambda", "λ"}, {"\\mu", "μ"},       {"\\nu", "ν"},     {"\\xi", "ξ"},     {"\\pi", "π"},
      {"\\rho", "ρ"},    {"\\sigma", "σ"},    {"\\tau", "τ"},    {"\\phi", "φ"},    {"\\varphi", "φ"},
      {"\\chi", "χ"},    {"\\psi", "ψ"},      {"\\omega", "ω"},  {"\\Gamma", "Γ"},  {"\\Delta", "Δ"},
      {"\\Theta", "Θ"},  {"\\Lambda", "Λ"},   {"\\Sigma", "Σ"},  {"\\Phi", "Φ"},    {"\\Psi", "Ψ"},
      {"\\Omega", "Ω"},  {"\\nabla", "∇"},    {"\\partial", "∂"}, {"\\infty", "∞"}, {"\\leq", "≤"},
      {"\\geq", "≥"},    {"\\neq", "≠"},      {"\\approx", "≈"}, {"\\times", "×"},  {"\\cdot", "·"},
      {"\\pm", "±"},     {"\\in", "∈"},       {"\\int", "∫"},    {"\\sum", "∑"},    {"\\sqrt", "√"}};
  std::string t = s;
  for (const auto& [a, b] : tex) {
    size_t p = 0;
    const std::string A(a);
    while ((p = t.find(A, p)) != std::string::npos) {
      const size_t e = p + A.size();
      if (e < t.size() && std::isalpha(static_cast<unsigned char>(t[e]))) {
        p = e;
        continue;
      }
      t.replace(p, A.size(), b);
      p += std::strlen(b);
    }
  }
  std::string out = "\"";
  for (char c : t) {
    if (c == '"' || c == '\\') out += '\\';
    out += c;
  }
  return out + "\"";
}

std::string palette(const std::string& name) {
  if (name == "jet")
    return "set palette defined (0 '#00008F', 0.125 '#0000FF', 0.375 '#00FFFF', 0.625 '#FFFF00', 0.875 '#FF0000', 1 '#800000')";
  if (name == "viridis")
    return "set palette defined (0 '#440154', 0.25 '#3B528B', 0.5 '#21908C', 0.75 '#5DC963', 1 '#FDE725')";
  if (name == "hot") return "set palette rgbformulae 21,22,23";
  if (name == "gray" || name == "grey") return "set palette gray";
  if (name == "turbo")
    return "set palette defined (0 '#30123B', 0.1 '#4662D7', 0.2 '#36AAF9', 0.3 '#1AE4B6', 0.4 '#72FE5E', 0.5 '#C8EF34', "
           "0.6 '#FABA39', 0.7 '#F66B19', 0.8 '#CA2A04', 0.9 '#A21302', 1 '#7A0403')";
  if (name == "coolwarm") return "set palette defined (0 '#3B4CC0', 0.5 '#DDDDDD', 1 '#B40426')";
  if (name == "cool") return "set palette defined (0 '#00FFFF', 1 '#FF00FF')";
  // parula (défaut MATLAB)
  return "set palette defined (0 '#352A87', 0.1 '#0363E1', 0.2 '#1485D4', 0.3 '#06A7C6', 0.4 '#38B99E', "
         "0.5 '#92BF73', 0.6 '#D9BA56', 0.7 '#FCCE2E', 0.8 '#F5E21E', 0.9 '#F9F50E', 1 '#F9FB0E')";
}

const char* kOrder[] = {"#0072BD", "#D95319", "#EDB120", "#7E2F8E", "#77AC30", "#4DBEEE", "#A2142F"};

// "r--o" -> style gnuplot
std::string linespec(const std::string& spec, Axes& a, double lw) {
  std::string color, dt, pt;
  double ps = 1.0;
  bool line = false, marker = false;
  for (size_t i = 0; i < spec.size(); ++i) {
    const char c = spec[i];
    const char n = (i + 1 < spec.size()) ? spec[i + 1] : '\0';
    if (c == '-' && n == '-') { dt = "2"; line = true; ++i; }
    else if (c == '-' && n == '.') { dt = "4"; line = true; ++i; }
    else if (c == '-') { dt = "1"; line = true; }
    else if (c == ':') { dt = "3"; line = true; }
    else if (std::string("rgbcmykw").find(c) != std::string::npos) {
      static const std::map<char, const char*> col = {{'r', "#FF0000"}, {'g', "#00B000"}, {'b', "#0000FF"},
                                                      {'c', "#00BFBF"}, {'m', "#BF00BF"}, {'y', "#E6C000"},
                                                      {'k', "#000000"}, {'w', "#FFFFFF"}};
      color = col.at(c);
    } else {
      static const std::map<char, const char*> mk = {{'o', "6"}, {'+', "1"}, {'*', "3"}, {'x', "2"}, {'s', "4"},
                                                     {'d', "12"}, {'^', "8"}, {'v', "10"}, {'>', "8"}, {'<', "10"},
                                                     {'p', "14"}, {'h', "14"}, {'.', "7"}};
      auto it = mk.find(c);
      if (it == mk.end()) throw std::invalid_argument(std::string("plot : style inconnu '") + c + "' dans \"" + spec + "\"");
      pt = it->second;
      marker = true;
      if (c == '.') ps = 0.4;
    }
  }
  if (color.empty()) color = kOrder[a.color_index++ % 7];
  if (!line && !marker) { line = true; dt = "1"; }
  std::string st = (line && marker) ? "with linespoints" : (marker ? "with points" : "with lines");
  st += " lc rgb '" + color + "'";
  if (line) {
    std::string w;
    num(w, lw);
    st += " dt " + dt + " lw " + w;
  }
  if (marker) {
    std::string p;
    num(p, ps);
    st += " pt " + pt + " ps " + p;
  }
  return st;
}

void new_plot(Axes& a) {
  if (!a.hold) {
    a.s.clear();
    a.color_index = 0;
    a.ij = false;
  }
}

std::vector<double> nice_levels(double zmin, double zmax, int n) {
  std::vector<double> L;
  if (!(zmax > zmin) || n < 1) return L;
  for (int k = 1; k <= n; ++k) L.push_back(zmin + k * (zmax - zmin) / (n + 1));
  return L;
}

std::string grid_block(const mat& X, const mat& Y, const mat& Z) {
  if (X.n_rows != Z.n_rows || X.n_cols != Z.n_cols || Y.n_rows != Z.n_rows || Y.n_cols != Z.n_cols)
    throw std::invalid_argument("surf/contour : X, Y et Z doivent avoir la même taille (utilisez meshgrid)");
  std::string d;
  d.reserve(Z.n_elem * 36);
  for (uword i = 0; i < Z.n_rows; ++i) {
    for (uword j = 0; j < Z.n_cols; ++j) {
      num(d, X(i, j)); d += ' ';
      num(d, Y(i, j)); d += ' ';
      num(d, Z(i, j)); d += '\n';
    }
    d += '\n';
  }
  return d;
}

// Triangulation en éventail des faces à plus de 3 sommets
umat to_triangles(const umat& F) {
  if (F.n_cols == 3) return F;
  if (F.n_cols < 3) throw std::invalid_argument("patch : au moins 3 sommets par face");
  umat T((F.n_cols - 2) * F.n_rows, 3);
  uword r = 0;
  for (uword i = 0; i < F.n_rows; ++i)
    for (uword k = 1; k + 1 < F.n_cols; ++k) T.row(r++) = urowvec{F(i, 0), F(i, k), F(i, k + 1)};
  return T;
}

// Polygones colorés : interpolation par subdivision des triangles (shading interp)
// is3d : coordonnées z = zval ; couleur = cval
void poly_interp(std::string& d, const umat& T, const mat& P, const vec& zval, const vec& cval, bool is3d) {
  const int s = std::clamp(int(std::sqrt(150000.0 / std::max<double>(1.0, T.n_rows))), 1, 6);
  for (uword t = 0; t < T.n_rows; ++t) {
    const uword i0 = T(t, 0), i1 = T(t, 1), i2 = T(t, 2);
    auto pt = [&](int a, int b) {  // point barycentrique (a/s, b/s, 1-a/s-b/s)
      const double l1 = double(a) / s, l2 = double(b) / s, l0 = 1 - l1 - l2;
      return std::array<double, 4>{l0 * P(i0, 0) + l1 * P(i1, 0) + l2 * P(i2, 0),
                                   l0 * P(i0, 1) + l1 * P(i1, 1) + l2 * P(i2, 1),
                                   l0 * zval(i0) + l1 * zval(i1) + l2 * zval(i2),
                                   l0 * cval(i0) + l1 * cval(i1) + l2 * cval(i2)};
    };
    auto tri = [&](const std::array<double, 4>& A, const std::array<double, 4>& B, const std::array<double, 4>& C) {
      const double c = (A[3] + B[3] + C[3]) / 3;
      for (const auto* p : {&A, &B, &C}) {
        num(d, (*p)[0]); d += ' ';
        num(d, (*p)[1]); d += ' ';
        if (is3d) { num(d, (*p)[2]); d += ' '; }
        num(d, c); d += '\n';
      }
      d += '\n';
    };
    for (int a = 0; a < s; ++a)
      for (int b = 0; a + b < s; ++b) {
        tri(pt(a, b), pt(a + 1, b), pt(a, b + 1));
        if (a + b + 1 < s) tri(pt(a + 1, b), pt(a + 1, b + 1), pt(a, b + 1));
      }
  }
}

// ===================================================================== génération du script
bool is3d_kind(Kind k) {
  return k == Kind::Grid3D || k == Kind::GridMesh || k == Kind::Contour || k == Kind::ContourF || k == Kind::Poly3D;
}

std::string axes_script(const Axes& a, int fid, int aid, bool multi) {
  std::string o;
  if (multi) o += "reset\n";
  o += palette(a.cmap) + "\n";
  if (g_maxcolors > 0) o += "set palette maxcolors " + std::to_string(g_maxcolors) + "\n";
  o += a.colorbar ? "set colorbox\n" : "unset colorbox\n";
  if (a.hc) {
    o += "set cbrange [";
    num(o, a.cl[0]); o += ':'; num(o, a.cl[1]); o += "]\n";
  }
  if (!a.title.empty()) o += "set title " + q(a.title) + "\n";
  if (!a.xlabel.empty()) o += "set xlabel " + q(a.xlabel) + "\n";
  if (!a.ylabel.empty()) o += "set ylabel " + q(a.ylabel) + "\n";
  if (!a.zlabel.empty()) o += "set zlabel " + q(a.zlabel) + " rotate parallel\n";
  if (a.grid) o += "set grid\n";
  if (a.logx) o += "set logscale x\nset format x \"10^{%L}\"\nset mxtics 10\n";
  if (a.logy) o += "set logscale y\nset format y \"10^{%L}\"\nset mytics 10\n";
  auto range = [&](const char* ax, bool has, const double* l, bool rev) {
    if (has) {
      o += std::string("set ") + ax + "range [";
      num(o, l[0]); o += ':'; num(o, l[1]); o += "]";
    } else {
      o += std::string("set ") + ax + "range [*:*]";
    }
    o += rev ? " reverse\n" : "\n";
  };
  range("x", a.hx, a.xl, false);
  range("y", a.hy, a.yl, a.ij);
  if (a.hz) range("z", true, a.zl, false);
  if (a.tight) o += "set autoscale xfix\nset autoscale yfix\n";

  bool any3d = false, map = a.view2d, has_label = false, poly3 = false, grid3 = false;
  for (const auto& s : a.s) {
    any3d |= is3d_kind(s.kind);
    if (s.kind == Kind::Contour || s.kind == Kind::ContourF) map = true;
    has_label |= !s.label.empty();
    poly3 |= s.kind == Kind::Poly3D;
    grid3 |= s.kind == Kind::Grid3D;
  }
  if (a.equal) o += (any3d && !map) ? "set view equal xy\n" : "set size ratio -1\n";
  if (has_label && a.legend)
    o += "set key top right box opaque\n";
  else
    o += "unset key\n";

  if (any3d) {
    if (map) {
      o += "set view map\n";
    } else {
      const double rx = std::clamp(90.0 - a.el, 0.0, 180.0);
      const double rz = std::fmod(std::fmod(-a.az, 360.0) + 360.0, 360.0);
      o += "set view ";
      num(o, rx); o += ','; num(o, rz); o += "\n";
      o += "set xyplane relative 0\n";
      if (!a.hx) o += "set autoscale xfix\n";  // comme MATLAB : axes x, y ajustés aux données
      if (!a.hy) o += "set autoscale yfix\n";
    }
    bool edges = false;
    for (const auto& s : a.s) edges |= s.edges;
    // en vue de dessus, « set pm3d » masquerait les lignes de contour et lisserait contourf
    if (!map || edges) {
      o += map ? "set pm3d" : "set pm3d depthorder";
      if (edges) o += " border lc rgb '#000000' lw 0.5";
      o += "\n";
    }
    (void)poly3;
    (void)grid3;
  }

  // contours
  for (const auto& s : a.s)
    if ((s.kind == Kind::Contour || s.kind == Kind::ContourF) && !s.levels.empty()) {
      std::string lv;
      for (size_t i = 0; i < s.levels.size(); ++i) {
        if (i) lv += ',';
        num(lv, s.levels[i]);
      }
      o += "set contour base\nset cntrparam levels discrete " + lv + "\n";
      if (s.kind == Kind::ContourF) {
        o += "set ztics (" + lv + ")\nset contourfill ztics\nset cntrlabel onecolor\n";
      } else {
        o += "unset surface\n";
      }
      break;
    }

  // commande plot / splot
  std::string cmd;
  int k = 0;
  for (const auto& s : a.s) {
    const std::string db = "$F" + std::to_string(fid) + "A" + std::to_string(aid) + "S" + std::to_string(k++);
    const std::string ttl = s.label.empty() ? " notitle" : " title " + q(s.label);
    auto add = [&](const std::string& item) { cmd += (cmd.empty() ? "" : ", ") + item; };
    switch (s.kind) {
      case Kind::Line:
        add(db + (any3d ? " using 1:2:(0) " : " using 1:2 ") + s.style + ttl);
        break;
      case Kind::Vectors: add(db + " using 1:2:3:4 " + s.style + " notitle"); break;
      case Kind::Labels: add(db + (any3d ? " using 1:2:(0):3" : " using 1:2:3") + " with labels notitle"); break;
      case Kind::Image: add(db + " using 1:2:3 with image notitle"); break;
      case Kind::Poly2D:
        add(db + " using 1:2:3 with polygons fc palette z fs solid 1.0 noborder notitle");
        if (s.edges) add(db + " using 1:2 with lines lc rgb " + q(s.style.empty() ? "#000000" : s.style) + " lw 0.6 notitle");
        break;
      case Kind::Poly3D: add(db + " using 1:2:3:4 with polygons fc palette z notitle"); break;
      case Kind::Grid3D: add(db + " using 1:2:3 with pm3d" + ttl); break;
      case Kind::GridMesh: add(db + " using 1:2:3 with lines lc palette z" + ttl); break;
      case Kind::Contour: add(db + " using 1:2:3 with lines lc palette lw 1.5 notitle"); break;
      case Kind::ContourF:
        add(db + " using 1:2:3 with contourfill nocontours notitle");
        add(db + " using 1:2:3 nosurface with lines lc rgb '#000000' lw 0.7 notitle");
        break;
    }
  }
  if (cmd.empty()) {  // axes vides
    o += "set xrange [0:1]\nset yrange [0:1]\nplot NaN notitle\n";
  } else {
    o += (any3d ? "splot " : "plot ") + cmd + "\n";
  }
  return o;
}

std::string datablocks(const Fig& f) {
  std::string o;
  for (size_t aid = 0; aid < f.ax.size(); ++aid) {
    int k = 0;
    for (const auto& s : f.ax[aid].s) {
      o += "$F" + std::to_string(f.id) + "A" + std::to_string(aid) + "S" + std::to_string(k++) + " << EOD\n";
      o += s.data;
      o += "EOD\n";
    }
  }
  return o;
}

std::string body(const Fig& f) {
  std::string o = "reset\n" + datablocks(f);
  const bool multi = f.rows * f.cols > 1;
  if (multi) o += "set multiplot layout " + std::to_string(f.rows) + "," + std::to_string(f.cols) + "\n";
  for (size_t aid = 0; aid < f.ax.size(); ++aid) o += axes_script(f.ax[aid], f.id, int(aid), multi);
  if (multi) o += "unset multiplot\n";
  return o;
}

// terminal pour un fichier
std::string file_term(const std::string& path, int w, int h) {
  std::string ext = std::filesystem::path(path).extension().string();
  std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
  std::string t;
  if (ext == ".pdf") {
    std::string W, H;
    num(W, w / 100.0);
    num(H, h / 100.0);
    t = "set term pdfcairo enhanced color font 'Sans,9' size " + W + "in," + H + "in";
  } else if (ext == ".svg")
    t = "set term svg enhanced size " + std::to_string(w) + "," + std::to_string(h) + " font 'Sans,12' background '#FFFFFF'";
  else if (ext == ".eps")
    t = "set term epscairo enhanced color size " + std::to_string(w / 100.0) + "in," + std::to_string(h / 100.0) + "in";
  else if (ext == ".gif")
    t = "set term gif enhanced size " + std::to_string(w) + "," + std::to_string(h);
  else if (ext == ".png")
    t = "set term pngcairo enhanced size " + std::to_string(w) + "," + std::to_string(h) + " font 'Sans,11'";
  else
    throw std::invalid_argument("savefig : extension non prise en charge (" + ext + ") : utilisez .png .pdf .svg .eps .gif");
  return t + "\nset output " + q(path) + "\n";
}

void run_gnuplot(const std::string& script) {
  FILE* p = popen("gnuplot", "w");
  if (!p) throw std::runtime_error("gnuplot introuvable (sudo apt install gnuplot)");
  std::fwrite(script.data(), 1, script.size(), p);
  std::fputs("unset output\nexit\n", p);
  const int rc = pclose(p);
  if (rc != 0) std::fprintf(stderr, "Attention : gnuplot a signalé une erreur (voir ci-dessus)\n");
}

bool has_display() {
  const char* d = std::getenv("DISPLAY");
  return d && *d;
}

std::string window_term() {
  static std::string t;
  if (!t.empty()) return t;
  if (const char* e = std::getenv("MATLAB_GNUPLOT_TERM")) return t = e;
  std::string terms;
  if (FILE* p = popen("gnuplot -e \"set print '-'; print GPVAL_TERMINALS\" </dev/null 2>/dev/null", "r")) {
    char buf[4096];
    while (size_t n = std::fread(buf, 1, sizeof buf, p)) terms.append(buf, n);
    pclose(p);
  }
  terms = " " + terms + " ";
  for (const char* c : {"qt", "wxt", "x11"})
    if (terms.find(std::string(" ") + c + " ") != std::string::npos) return t = c;
  return t = "none";
}

void send_window(Fig& f) {
  const std::string term = window_term();
  if (term == "none") {
    const std::string png = "figure" + std::to_string(f.id) + ".png";
    run_gnuplot(file_term(png, f.w, f.h) + body(f));
    std::fprintf(stderr, "matlab : aucun terminal graphique gnuplot (installez gnuplot-qt) -> %s\n", png.c_str());
    return;
  }
  if (!f.win) {
    f.win = popen("gnuplot -persist", "w");
    if (!f.win) throw std::runtime_error("gnuplot introuvable");
  }
  std::string s = "set term " + term + " " + std::to_string(f.id) + " size " + std::to_string(f.w) + "," +
                  std::to_string(f.h) + " enhanced noraise title " + q("Figure " + std::to_string(f.id)) + "\n";
  s += body(f);
  std::fwrite(s.data(), 1, s.size(), f.win);
  std::fflush(f.win);
}

// Affichage automatique à la fin du programme (comme MATLAB qui garde les figures)
struct AutoShow {
  ~AutoShow() {
    try {
      bool any = false;
      for (auto& [id, f] : figs()) any |= f.dirty;
      if (any && !g_auto_show_done) show();
      for (auto& [id, f] : figs())
        if (f.win) {
          pclose(f.win);
          f.win = nullptr;
        }
    } catch (...) {
    }
  }
} g_autoshow;

}  // namespace

// ===================================================================== API figures
int figure() {
  auto& F = figs();
  int id = 1;
  while (F.count(id)) ++id;
  F[id].id = id;
  g_cur = id;
  return id;
}
void figure(int n) {
  if (n < 1) throw std::invalid_argument("figure : numéro >= 1");
  auto& F = figs();
  if (!F.count(n)) F[n].id = n;
  g_cur = n;
}
void figure_size(int w, int h) {
  Fig& f = gcf();
  f.w = w;
  f.h = h;
}
void clf() {
  Fig& f = gcf();
  f.rows = f.cols = 1;
  f.cur = 0;
  f.ax.assign(1, Axes{});
  f.dirty = true;
}
void close_all() {
  for (auto& [id, f] : figs())
    if (f.win) pclose(f.win);
  figs().clear();
  g_cur = 0;
}
void subplot(int r, int c, int k) {
  if (r < 1 || c < 1 || k < 1 || k > r * c) throw std::invalid_argument("subplot : k doit être entre 1 et r*c");
  Fig& f = gcf();
  if (f.rows != r || f.cols != c) {
    f.rows = r;
    f.cols = c;
    f.ax.assign(r * c, Axes{});
  }
  f.cur = k - 1;
  f.dirty = true;
}
void hold_on() { gca().hold = true; }
void hold_off() { gca().hold = false; }

// ===================================================================== courbes
void plot(const vec& x, const vec& y, const std::string& spec, const std::string& label, double lw) {
  if (x.n_elem != y.n_elem) throw std::invalid_argument("plot : x et y doivent avoir la même longueur");
  Axes& a = gca();
  new_plot(a);
  Series s{Kind::Line};
  s.data.reserve(x.n_elem * 24);
  for (uword i = 0; i < x.n_elem; ++i) {
    num(s.data, x(i)); s.data += ' ';
    num(s.data, y(i)); s.data += '\n';
  }
  s.style = linespec(spec, a, lw);
  s.label = label;
  a.s.push_back(std::move(s));
}
void plot(const vec& y, const std::string& spec, const std::string& label) {
  plot(regspace<vec>(1, y.n_elem), y, spec, label);
}
void semilogx(const vec& x, const vec& y, const std::string& spec, const std::string& label) {
  plot(x, y, spec, label);
  gca().logx = true;
}
void semilogy(const vec& x, const vec& y, const std::string& spec, const std::string& label) {
  plot(x, y, spec, label);
  gca().logy = true;
}
void loglog(const vec& x, const vec& y, const std::string& spec, const std::string& label) {
  plot(x, y, spec, label);
  gca().logx = gca().logy = true;
}

void quiver(const vec& x, const vec& y, const vec& u, const vec& v, double scale) {
  const uword n = x.n_elem;
  if (y.n_elem != n || u.n_elem != n || v.n_elem != n) throw std::invalid_argument("quiver : tailles incompatibles");
  Axes& a = gca();
  new_plot(a);
  double sc = scale;
  if (n > 0) {
    const double area = std::max(1e-300, (x.max() - x.min()) * (y.max() - y.min()));
    const double spacing = std::sqrt(area / n);
    const double vmax = std::sqrt(max(u % u + v % v));
    if (vmax > 0) sc *= 0.9 * spacing / vmax;
  }
  Series s{Kind::Vectors};
  for (uword i = 0; i < n; ++i) {
    num(s.data, x(i)); s.data += ' ';
    num(s.data, y(i)); s.data += ' ';
    num(s.data, sc * u(i)); s.data += ' ';
    num(s.data, sc * v(i)); s.data += '\n';
  }
  s.style = "with vectors head filled size screen 0.008,20 lc rgb '" + std::string(kOrder[a.color_index++ % 7]) + "'";
  a.s.push_back(std::move(s));
}

void text(double x, double y, const std::string& str) {
  Axes& a = gca();
  Series s{Kind::Labels};
  num(s.data, x); s.data += ' ';
  num(s.data, y); s.data += ' ' + q(str) + '\n';
  a.s.push_back(std::move(s));
}

// ===================================================================== surfaces
void surf(const mat& X, const mat& Y, const mat& Z) {
  Axes& a = gca();
  new_plot(a);
  Series s{Kind::Grid3D};
  s.data = grid_block(X, Y, Z);
  s.edges = a.shading == "faceted" || (a.shading.empty() && Z.n_rows <= 50 && Z.n_cols <= 50);
  a.s.push_back(std::move(s));
}
void mesh(const mat& X, const mat& Y, const mat& Z) {
  Axes& a = gca();
  new_plot(a);
  Series s{Kind::GridMesh};
  s.data = grid_block(X, Y, Z);
  a.s.push_back(std::move(s));
}
void contour(const mat& X, const mat& Y, const mat& Z, int n) {
  Axes& a = gca();
  new_plot(a);
  Series s{Kind::Contour};
  s.data = grid_block(X, Y, Z);
  const uvec fin = find_finite(Z);
  if (fin.n_elem) s.levels = nice_levels(Z.elem(fin).min(), Z.elem(fin).max(), n);
  a.s.push_back(std::move(s));
}
void contourf(const mat& X, const mat& Y, const mat& Z, int n) {
  Axes& a = gca();
  new_plot(a);
  Series s{Kind::ContourF};
  s.data = grid_block(X, Y, Z);
  const uvec fin = find_finite(Z);
  if (fin.n_elem) s.levels = nice_levels(Z.elem(fin).min(), Z.elem(fin).max(), n);
  a.s.push_back(std::move(s));
}
void imagesc(const vec& x, const vec& y, const mat& C) {
  if (x.n_elem != C.n_cols || y.n_elem != C.n_rows)
    throw std::invalid_argument("imagesc : x doit avoir size(C,2) éléments et y size(C,1)");
  Axes& a = gca();
  new_plot(a);
  Series s{Kind::Image};
  for (uword i = 0; i < C.n_rows; ++i) {
    for (uword j = 0; j < C.n_cols; ++j) {
      num(s.data, x(j)); s.data += ' ';
      num(s.data, y(i)); s.data += ' ';
      num(s.data, C(i, j)); s.data += '\n';
    }
    s.data += '\n';
  }
  a.s.push_back(std::move(s));
  a.ij = true;
  a.tight = true;
}
void imagesc(const mat& C) { imagesc(regspace<vec>(1, C.n_cols), regspace<vec>(1, C.n_rows), C); }

// ===================================================================== maillages
void patch(const umat& faces, const mat& V, const vec& c, const std::string& edgecolor) {
  if (V.n_cols < 2) throw std::invalid_argument("patch : vertices doit avoir 2 colonnes (x, y)");
  if (faces.n_elem && faces.max() >= V.n_rows)
    throw std::out_of_range("patch : indice de sommet trop grand (rappel : indices à partir de 0)");
  Axes& a = gca();
  new_plot(a);
  Series s{Kind::Poly2D};
  static const std::map<std::string, std::string> col = {{"k", "#000000"}, {"r", "#FF0000"}, {"b", "#0000FF"},
                                                         {"g", "#00B000"}, {"w", "#FFFFFF"}};
  const bool per_face = c.n_elem == faces.n_rows && !(c.n_elem == V.n_rows && a.shading == "interp");
  if (!per_face && c.n_elem != V.n_rows)
    throw std::invalid_argument("patch : c doit avoir une valeur par face ou par sommet");
  if (per_face) {
    s.data.reserve(faces.n_rows * faces.n_cols * 30);
    for (uword f = 0; f < faces.n_rows; ++f) {
      for (uword k = 0; k <= faces.n_cols; ++k) {  // polygone fermé
        const uword v = faces(f, k % faces.n_cols);
        num(s.data, V(v, 0)); s.data += ' ';
        num(s.data, V(v, 1)); s.data += ' ';
        num(s.data, c(f)); s.data += '\n';
      }
      s.data += '\n';
    }
    s.edges = edgecolor != "none" && a.shading != "flat" && a.shading != "interp";
    if (s.edges) s.style = col.count(edgecolor) ? col.at(edgecolor) : edgecolor;
  } else {
    const umat T = to_triangles(faces);
    poly_interp(s.data, T, V, c, c, false);
    s.edges = false;
    a.s.push_back(std::move(s));
    if (edgecolor != "none" && a.shading != "interp" && a.shading != "flat") {  // arêtes du maillage
      Series e{Kind::Line};
      for (uword f = 0; f < faces.n_rows; ++f) {
        for (uword k = 0; k <= faces.n_cols; ++k) {
          const uword v = faces(f, k % faces.n_cols);
          num(e.data, V(v, 0)); e.data += ' ';
          num(e.data, V(v, 1)); e.data += '\n';
        }
        e.data += '\n';
      }
      e.style = "with lines lc rgb '" + (col.count(edgecolor) ? col.at(edgecolor) : edgecolor) + "' lw 0.6";
      a.s.push_back(std::move(e));
    }
    return;
  }
  a.s.push_back(std::move(s));
}

void trisurf(const umat& tri, const vec& x, const vec& y, const vec& z, const vec& c) {
  if (x.n_elem != y.n_elem || x.n_elem != z.n_elem) throw std::invalid_argument("trisurf : x, y, z de même taille");
  if (tri.n_elem && tri.max() >= x.n_elem)
    throw std::out_of_range("trisurf : indice de sommet trop grand (rappel : indices à partir de 0)");
  const vec& col = c.n_elem ? c : z;
  if (col.n_elem != x.n_elem) throw std::invalid_argument("trisurf : c doit avoir une valeur par sommet");
  Axes& a = gca();
  new_plot(a);
  Series s{Kind::Poly3D};
  const umat T = to_triangles(tri);
  if (a.shading == "interp") {
    poly_interp(s.data, T, join_rows(x, y), z, col, true);
  } else {
    for (uword t = 0; t < T.n_rows; ++t) {
      const double cm = (col(T(t, 0)) + col(T(t, 1)) + col(T(t, 2))) / 3;
      for (int k = 0; k < 3; ++k) {
        const uword v = T(t, k);
        num(s.data, x(v)); s.data += ' ';
        num(s.data, y(v)); s.data += ' ';
        num(s.data, z(v)); s.data += ' ';
        num(s.data, cm); s.data += '\n';
      }
      s.data += '\n';
    }
    s.edges = a.shading != "flat" && (a.shading == "faceted" || T.n_rows <= 3000);
  }
  a.s.push_back(std::move(s));
}

void triplot(const umat& tri, const vec& x, const vec& y, const std::string& spec) {
  if (tri.n_elem && tri.max() >= x.n_elem)
    throw std::out_of_range("triplot : indice de sommet trop grand (rappel : indices à partir de 0)");
  Axes& a = gca();
  new_plot(a);
  Series s{Kind::Line};
  for (uword t = 0; t < tri.n_rows; ++t) {
    for (uword k = 0; k <= tri.n_cols; ++k) {
      const uword v = tri(t, k % tri.n_cols);
      num(s.data, x(v)); s.data += ' ';
      num(s.data, y(v)); s.data += '\n';
    }
    s.data += '\n';
  }
  s.style = linespec(spec, a, 0.8);
  a.s.push_back(std::move(s));
}

// ===================================================================== habillage
void title(const std::string& s) { gca().title = s; }
void xlabel(const std::string& s) { gca().xlabel = s; }
void ylabel(const std::string& s) { gca().ylabel = s; }
void zlabel(const std::string& s) { gca().zlabel = s; }
void legend(bool on) { gca().legend = on; }
void grid(bool on) { gca().grid = on; }
void axis_equal() { gca().equal = true; }
void axis_tight() { gca().tight = true; }
void axis(double x0, double x1, double y0, double y1) {
  xlim(x0, x1);
  ylim(y0, y1);
}
void xlim(double a, double b) { Axes& x = gca(); x.hx = true; x.xl[0] = a; x.xl[1] = b; }
void ylim(double a, double b) { Axes& x = gca(); x.hy = true; x.yl[0] = a; x.yl[1] = b; }
void zlim(double a, double b) { Axes& x = gca(); x.hz = true; x.zl[0] = a; x.zl[1] = b; }
void caxis(double a, double b) { Axes& x = gca(); x.hc = true; x.cl[0] = a; x.cl[1] = b; }
void colorbar(bool on) { gca().colorbar = on; }
void colormap(const std::string& name) { gca().cmap = name; }
void shading(const std::string& mode) {
  if (mode != "flat" && mode != "interp" && mode != "faceted")
    throw std::invalid_argument("shading : \"flat\", \"interp\" ou \"faceted\"");
  Axes& a = gca();
  a.shading = mode;
  for (auto& s : a.s)
    if (s.kind == Kind::Grid3D || s.kind == Kind::Poly3D) s.edges = (mode == "faceted");
}
void view(double az, double el) { Axes& a = gca(); a.az = az; a.el = el; a.view2d = false; }
void view(int dim) {
  Axes& a = gca();
  if (dim == 2) a.view2d = true;
  else { a.view2d = false; a.az = -37.5; a.el = 30; }
}

// ===================================================================== sortie
std::string gnuplot_script(int fig) {
  if (fig == 0) return body(gcf());
  if (!figs().count(fig)) throw std::invalid_argument("gnuplot_script : figure inexistante");
  return body(figs()[fig]);
}

void savefig(const std::string& path, int w, int h) {
  Fig& f = gcf();
  if (w <= 0) w = f.w;
  if (h <= 0) h = f.h;
  run_gnuplot(file_term(path, w, h) + body(f));
  f.dirty = false;
}

void show() {
  if (figs().empty()) return;
  if (!has_display()) {
    for (auto& [id, f] : figs()) {
      if (!f.dirty && f.win == nullptr) continue;
      const std::string png = "figure" + std::to_string(id) + ".png";
      run_gnuplot(file_term(png, f.w, f.h) + body(f));
      std::fprintf(stderr, "matlab : pas d'écran (DISPLAY absent) -> figure %d enregistrée dans %s\n", id, png.c_str());
      f.dirty = false;
    }
    g_auto_show_done = true;
    return;
  }
  for (auto& [id, f] : figs()) {
    send_window(f);
    f.dirty = false;
  }
  g_auto_show_done = true;
}

void drawnow() {
  if (!has_display()) return;
  Fig& f = gcf();
  send_window(f);
  f.dirty = false;
}

void pause(double seconds) {
  if (seconds > 0) std::this_thread::sleep_for(std::chrono::duration<double>(seconds));
}

// ===================================================================== VideoWriter
VideoWriter::VideoWriter(const std::string& path, double fps, int w, int h) : path_(path) {
  Fig& f = gcf();
  if (w <= 0) w = f.w;
  if (h <= 0) h = f.h;
  std::string ext = std::filesystem::path(path).extension().string();
  if (ext == ".gif") {
    pipe_ = popen("gnuplot", "w");
    if (!pipe_) throw std::runtime_error("gnuplot introuvable");
    const int delay = std::max(1, int(std::lround(100.0 / fps)));
    std::string s = "set term gif animate delay " + std::to_string(delay) + " size " + std::to_string(w) +
                    "," + std::to_string(h) + " enhanced\nset output " + q(path) + "\n";
    std::fwrite(s.data(), 1, s.size(), pipe_);
  } else if (ext == ".mp4") {
    // images PNG puis ffmpeg à la fermeture
    std::filesystem::create_directories(path + ".frames");
    pipe_ = popen("gnuplot", "w");
    if (!pipe_) throw std::runtime_error("gnuplot introuvable");
    fps_mp4_ = fps;
    w_ = w;
    h_ = h;
  } else {
    throw std::invalid_argument("VideoWriter : extension .gif ou .mp4");
  }
}

void VideoWriter::writeVideo() {
  if (!pipe_) throw std::logic_error("VideoWriter fermé");
  Fig& f = gcf();
  std::string s;
  if (fps_mp4_ > 0) {
    char name[64];
    std::snprintf(name, sizeof name, "/frame_%05d.png", frames_);
    s = file_term(path_ + ".frames" + name, w_, h_);
  }
  if (fps_mp4_ <= 0) g_maxcolors = 128;
  s += body(f);
  g_maxcolors = 0;
  std::fwrite(s.data(), 1, s.size(), pipe_);
  std::fflush(pipe_);
  f.dirty = false;
  ++frames_;
}

void VideoWriter::close() {
  if (!pipe_) return;
  std::fputs("unset output\nexit\n", pipe_);
  pclose(pipe_);
  pipe_ = nullptr;
  if (fps_mp4_ > 0) {
    const std::string dir = path_ + ".frames";
    char cmd[2048];
    std::snprintf(cmd, sizeof cmd,
                  "ffmpeg -loglevel error -y -framerate %g -i '%s/frame_%%05d.png' -pix_fmt yuv420p "
                  "-vf 'pad=ceil(iw/2)*2:ceil(ih/2)*2' '%s'",
                  fps_mp4_, dir.c_str(), path_.c_str());
    if (std::system(cmd) == 0) {
      std::filesystem::remove_all(dir);
    } else {
      std::fprintf(stderr, "matlab : ffmpeg indisponible ; images conservées dans %s/\n", dir.c_str());
    }
  }
  std::fprintf(stderr, "matlab : animation enregistrée dans %s (%d images)\n", path_.c_str(), frames_);
}

VideoWriter::~VideoWriter() {
  try {
    close();
  } catch (...) {
  }
}

}  // namespace matlab
