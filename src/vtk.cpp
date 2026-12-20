// Export VTK « legacy » (ASCII) lisible par ParaView
#include "matlab/vtk.hpp"

#include <cstdio>
#include <stdexcept>

namespace matlab {

namespace {
struct File {
  FILE* f;
  explicit File(const std::string& p) : f(std::fopen(p.c_str(), "w")) {
    if (!f) throw std::runtime_error("vtk_write : impossible d'écrire " + p);
  }
  ~File() { std::fclose(f); }
};

int vtk_cell_type(uword k, bool is3d) {
  switch (k) {
    case 2: return 3;               // VTK_LINE
    case 3: return 5;               // VTK_TRIANGLE
    case 4: return is3d ? 10 : 9;   // VTK_TETRA / VTK_QUAD
    case 8: return 12;              // VTK_HEXAHEDRON
    default: return 7;              // VTK_POLYGON
  }
}

void write_fields(FILE* f, const std::vector<Field>& fields, uword n, const char* what) {
  for (const auto& [name, v] : fields) {
    if (v.n_elem != n)
      throw std::invalid_argument(std::string("vtk_write : le champ '") + name + "' doit avoir " + std::to_string(n) +
                                  " valeurs (" + what + ")");
    std::string nm = name;
    for (char& c : nm)
      if (c == ' ') c = '_';
    std::fprintf(f, "SCALARS %s double 1\nLOOKUP_TABLE default\n", nm.c_str());
    for (uword i = 0; i < n; ++i) std::fprintf(f, "%.12g\n", v(i));
  }
}
}  // namespace

void vtk_write(const std::string& path, const mat& nodes, const umat& cells, const std::vector<Field>& cell_data,
               const std::vector<Field>& point_data) {
  if (nodes.n_cols < 2 || nodes.n_cols > 3) throw std::invalid_argument("vtk_write : nodes doit avoir 2 ou 3 colonnes");
  if (cells.n_elem && cells.max() >= nodes.n_rows)
    throw std::out_of_range("vtk_write : indice de sommet trop grand (indices à partir de 0)");
  File F(path);
  FILE* f = F.f;
  const bool is3d = nodes.n_cols == 3;
  std::fprintf(f, "# vtk DataFile Version 3.0\nmatlab++\nASCII\nDATASET UNSTRUCTURED_GRID\n");
  std::fprintf(f, "POINTS %llu double\n", (unsigned long long)nodes.n_rows);
  for (uword i = 0; i < nodes.n_rows; ++i)
    std::fprintf(f, "%.12g %.12g %.12g\n", nodes(i, 0), nodes(i, 1), is3d ? nodes(i, 2) : 0.0);
  const uword nc = cells.n_rows, k = cells.n_cols;
  std::fprintf(f, "CELLS %llu %llu\n", (unsigned long long)nc, (unsigned long long)(nc * (k + 1)));
  for (uword c = 0; c < nc; ++c) {
    std::fprintf(f, "%llu", (unsigned long long)k);
    for (uword j = 0; j < k; ++j) std::fprintf(f, " %llu", (unsigned long long)cells(c, j));
    std::fputc('\n', f);
  }
  std::fprintf(f, "CELL_TYPES %llu\n", (unsigned long long)nc);
  const int t = vtk_cell_type(k, is3d);
  for (uword c = 0; c < nc; ++c) std::fprintf(f, "%d\n", t);
  if (!cell_data.empty()) {
    std::fprintf(f, "CELL_DATA %llu\n", (unsigned long long)nc);
    write_fields(f, cell_data, nc, "une par cellule");
  }
  if (!point_data.empty()) {
    std::fprintf(f, "POINT_DATA %llu\n", (unsigned long long)nodes.n_rows);
    write_fields(f, point_data, nodes.n_rows, "une par sommet");
  }
}

void vtk_write_grid(const std::string& path, const vec& x, const vec& y,
                    const std::vector<std::pair<std::string, mat>>& fields) {
  File F(path);
  FILE* f = F.f;
  const uword nx = x.n_elem, ny = y.n_elem;
  std::fprintf(f, "# vtk DataFile Version 3.0\nmatlab++\nASCII\nDATASET RECTILINEAR_GRID\nDIMENSIONS %llu %llu 1\n",
               (unsigned long long)nx, (unsigned long long)ny);
  std::fprintf(f, "X_COORDINATES %llu double\n", (unsigned long long)nx);
  for (uword i = 0; i < nx; ++i) std::fprintf(f, "%.12g\n", x(i));
  std::fprintf(f, "Y_COORDINATES %llu double\n", (unsigned long long)ny);
  for (uword j = 0; j < ny; ++j) std::fprintf(f, "%.12g\n", y(j));
  std::fprintf(f, "Z_COORDINATES 1 double\n0\n");
  std::fprintf(f, "POINT_DATA %llu\n", (unsigned long long)(nx * ny));
  for (const auto& [name, Z] : fields) {
    if (Z.n_rows != ny || Z.n_cols != nx)
      throw std::invalid_argument("vtk_write_grid : le champ '" + name + "' doit être de taille ny x nx");
    std::fprintf(f, "SCALARS %s double 1\nLOOKUP_TABLE default\n", name.c_str());
    for (uword j = 0; j < ny; ++j)
      for (uword i = 0; i < nx; ++i) std::fprintf(f, "%.12g\n", Z(j, i));
  }
}

}  // namespace matlab
