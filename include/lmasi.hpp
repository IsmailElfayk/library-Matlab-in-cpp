// =====================================================================
//  lmasi++ : boîte à outils de calcul scientifique « style MATLAB » en C++
//  Laboratoire LMASI - ENS Fès - serveur LMASI-VPS
//
//  Un seul include suffit :
//
//      #include <lmasi.hpp>
//      using namespace lm;
//
//  Contenu :
//    - Algèbre linéaire dense et creuse (Armadillo + OpenBLAS multi-cœurs)
//    - mldivide(A,b)  = A\b de MATLAB (mêmes algorithmes : LU/Cholesky/QR,
//      CHOLMOD/UMFPACK/SPQR de SuiteSparse pour le creux)
//    - pcg, gmres, bicgstab avec préconditionneurs (Jacobi, ILU, IC, AMG)
//    - decomposition(A) : factoriser une fois, résoudre plusieurs fois
//    - linprog, intlinprog, quadprog (solveur HiGHS, comme MATLAB)
//    - ode45, integral, fzero
//    - figure, plot, surf, contourf, patch, trisurf, ... (gnuplot)
//    - écriture VTK pour ParaView, lecture/écriture de fichiers .mat
//
//  ATTENTION : en C++ les indices commencent à 0 (MATLAB : à 1).
// =====================================================================
#pragma once

#include <armadillo>

#include "lmasi/core.hpp"
#include "lmasi/linsolve.hpp"
#include "lmasi/optim.hpp"
#include "lmasi/numerics.hpp"
#include "lmasi/io.hpp"
#include "lmasi/plot.hpp"
#include "lmasi/vtk.hpp"
