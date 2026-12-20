// matlab++ — export VTK pour ParaView (visualisation 3D avancée, grands maillages)
//
//   vtk_write("sol.vtk", nodes, tri, {{"u_h", Uh}, {"u_ex", Uex}});   // données par cellule
//   vtk_write("sol.vtk", nodes, tri, {}, {{"u", Unodes}});           // données par sommet
//   Pas de temps : vtk_write("sol_0001.vtk", ...), sol_0002.vtk ... -> ParaView
//   les ouvre comme une animation.
#pragma once

#include <string>
#include <utility>
#include <vector>

#include "core.hpp"

namespace matlab {

using Field = std::pair<std::string, vec>;

// Maillage non structuré : nodes nV x 2 ou nV x 3, cells nC x k (indices à partir de 0)
// k = 3 triangles, 4 quadrangles (2D) ou tétraèdres si nodes a 3 colonnes, 8 hexaèdres
void vtk_write(const std::string& path, const mat& nodes, const umat& cells,
               const std::vector<Field>& cell_data = {}, const std::vector<Field>& point_data = {});

// Grille cartésienne : x (nx), y (ny), champs Z de taille ny x nx (convention meshgrid)
void vtk_write_grid(const std::string& path, const vec& x, const vec& y,
                    const std::vector<std::pair<std::string, mat>>& fields);

}  // namespace matlab
