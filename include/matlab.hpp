// =====================================================================
//  matlab++ : boîte à outils de calcul scientifique « style MATLAB » en C++
//  Laboratoire LMASI - ENS Fès - serveur LMASI-VPS
//
//  Un seul include suffit :
//
//      #include <matlab.hpp>
//      using namespace matlab;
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

#include "matlab/core.hpp"
#include "matlab/setops.hpp"
#include "matlab/linsolve.hpp"
#include "matlab/optim.hpp"
#include "matlab/numerics.hpp"
#include "matlab/io.hpp"
#include "matlab/plot.hpp"
#include "matlab/vtk.hpp"
#ifndef MATLAB_NO_EXTRAS
#include "matlab/extras.hpp"   // compléments 1.2.0
#endif
