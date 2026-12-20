// matlab++ — graphiques « style MATLAB » (moteur : gnuplot)
//
//   figure();
//   plot(x, y, "r--o", "solution");  hold_on();  plot(x, z, "b-");
//   xlabel("x"); ylabel("u"); title("Résultat"); grid(true);
//   show();                 // fenêtre (X2Go) ou PNG automatique (SSH sans écran)
//   savefig("fig.png");     // .png .pdf .svg .gif
//
// Fenêtres : si DISPLAY est défini (session X2Go, ssh -X), show() ouvre une
// fenêtre par figure. Sinon les figures sont enregistrées en figureN.png.
#pragma once

#include <cstdio>
#include <string>
#include <vector>

#include "core.hpp"

namespace matlab {

// ---------------------------------------------------------------- figures
int figure();                    // nouvelle figure (renvoie son numéro, à partir de 1)
void figure(int n);              // sélectionne (ou crée) la figure n
void figure_size(int width, int height);  // taille en pixels (défaut 900 x 700)
void clf();                      // efface la figure courante
void close_all();                // ferme toutes les figures
void subplot(int rows, int cols, int k);  // k à partir de 1, comme MATLAB
void hold_on();
void hold_off();

// ---------------------------------------------------------------- courbes 2D
// spec : style MATLAB, ex. "r", "b--", "k:o", "g-.s", "m*" (couleurs r g b c m y k w,
//        traits - -- : -., marqueurs o + * . x s d ^ v)
void plot(const vec& x, const vec& y, const std::string& spec = "", const std::string& label = "",
          double linewidth = 1.5);
void plot(const vec& y, const std::string& spec = "", const std::string& label = "");
void semilogx(const vec& x, const vec& y, const std::string& spec = "", const std::string& label = "");
void semilogy(const vec& x, const vec& y, const std::string& spec = "", const std::string& label = "");
void loglog(const vec& x, const vec& y, const std::string& spec = "", const std::string& label = "");
void quiver(const vec& x, const vec& y, const vec& u, const vec& v, double scale = 1.0);
void text(double x, double y, const std::string& s);

// ---------------------------------------------------------------- surfaces sur grille
// X, Y, Z de même taille (par ex. issues de meshgrid)
void surf(const mat& X, const mat& Y, const mat& Z);
void mesh(const mat& X, const mat& Y, const mat& Z);
void contour(const mat& X, const mat& Y, const mat& Z, int nlevels = 10);
void contourf(const mat& X, const mat& Y, const mat& Z, int nlevels = 10);
void imagesc(const mat& C);
void imagesc(const vec& x, const vec& y, const mat& C);

// ---------------------------------------------------------------- maillages non structurés
// faces : une ligne par élément (indices de sommets À PARTIR DE 0), 3 colonnes ou plus
// vertices : nV x 2 (ou nV x 3)
// c : une valeur par face (couleur uniforme, 'flat') ou par sommet (interpolée)
// edgecolor : "k" (noir, défaut MATLAB), "none", ou une couleur r g b ...
void patch(const umat& faces, const mat& vertices, const vec& c, const std::string& edgecolor = "k");
// Surface 3D sur triangles : hauteur z et couleur = z (ou c si fourni)
void trisurf(const umat& tri, const vec& x, const vec& y, const vec& z, const vec& c = vec());
// Dessin du maillage seul (arêtes)
void triplot(const umat& tri, const vec& x, const vec& y, const std::string& spec = "k-");

// ---------------------------------------------------------------- habillage
void title(const std::string& s);
void xlabel(const std::string& s);
void ylabel(const std::string& s);
void zlabel(const std::string& s);
void legend(bool on = true);
void grid(bool on = true);
void axis_equal();
void axis_tight();
void axis(double xmin, double xmax, double ymin, double ymax);
void xlim(double a, double b);
void ylim(double a, double b);
void zlim(double a, double b);
void caxis(double a, double b);          // bornes de l'échelle de couleurs (clim)
void colorbar(bool on = true);
void colormap(const std::string& name);  // parula (défaut), jet, viridis, hot, gray, turbo, coolwarm
void shading(const std::string& mode);   // "faceted", "flat", "interp"
void view(double az, double el);         // angles MATLAB (défaut 3D : -37.5, 30)
void view(int dim);                      // view(2) : vue de dessus ; view(3) : vue 3D

// ---------------------------------------------------------------- sortie
void savefig(const std::string& path, int width = 0, int height = 0);  // extension : png pdf svg gif
inline void saveas(const std::string& path) { savefig(path); }
void show();       // affiche toutes les figures (ou les enregistre en PNG sans écran)
void drawnow();    // met à jour la fenêtre de la figure courante (animations)
void pause(double seconds);

// Écriture de script gnuplot (pour personnaliser à la main)
std::string gnuplot_script(int fig = 0);   // 0 = figure courante

// ---------------------------------------------------------------- animations
// VideoWriter v("chaleur.gif", 10);  // 10 images/s  (ou "chaleur.mp4" si ffmpeg est installé)
// for (...) { clf(); surf(...); v.writeVideo(); }
// v.close();
class VideoWriter {
 public:
  explicit VideoWriter(const std::string& path, double fps = 10, int width = 0, int height = 0);
  ~VideoWriter();
  VideoWriter(const VideoWriter&) = delete;
  VideoWriter& operator=(const VideoWriter&) = delete;
  void writeVideo();   // ajoute la figure courante comme nouvelle image
  void close();

 private:
  FILE* pipe_ = nullptr;
  std::string path_;
  int frames_ = 0;
  double fps_mp4_ = 0;
  int w_ = 0, h_ = 0;
};

}  // namespace matlab
