#!/usr/bin/env bash
# =====================================================================
#  Installation de matlab++ sur LMASI-VPS (Ubuntu 24.04)
#  À lancer SUR LA MACHINE, dans le dossier décompressé :
#
#      sudo ./install.sh
#
#  Options (variables d'environnement) :
#      MATLAB_THREADS=16   threads par défaut d'un programme (serveur partagé)
#      PREFIX=/usr/local  dossier d'installation
#      NO_FFMPEG=1        ne pas installer ffmpeg (vidéos .mp4)
# =====================================================================
set -euo pipefail

PREFIX="${PREFIX:-/usr/local}"
MATLAB_THREADS="${MATLAB_THREADS:-16}"
HIGHS_VERSION="v1.16.1"
SRC_DIR="$(cd "$(dirname "$0")" && pwd)"
BUILD_DIR="/tmp/matlab-build"
NPROC="$(nproc)"

if [[ $EUID -ne 0 ]]; then
  echo "Ce script doit être lancé avec sudo :  sudo ./install.sh" >&2
  exit 1
fi

step() { echo; echo "=============== $* ==============="; }

# ---------------------------------------------------------------- 1. paquets
step "[1/6] Paquets Ubuntu (Armadillo, Eigen, SuiteSparse, AMGCL, OpenBLAS, gnuplot...)"
export DEBIAN_FRONTEND=noninteractive
apt-get update -q
PKGS=(build-essential cmake pkg-config git
      libopenblas-openmp-dev liblapack-dev libarmadillo-dev libeigen3-dev
      libsuitesparse-dev libsuperlu-dev libarpack2-dev libamgcl-dev libboost-dev
      libmatio-dev gnuplot-qt)
[[ "${NO_FFMPEG:-0}" == "1" ]] || PKGS+=(ffmpeg)
apt-get install -y -q "${PKGS[@]}"

# BLAS/LAPACK du système -> OpenBLAS multi-cœurs (sinon BLAS de référence, très lent)
for lib in libblas.so.3 liblapack.so.3; do
  target="/usr/lib/x86_64-linux-gnu/openblas-openmp/${lib}"
  [[ -e "$target" ]] && update-alternatives --set "${lib}-x86_64-linux-gnu" "$target" >/dev/null
done
echo "BLAS utilisé : $(readlink -f /usr/lib/x86_64-linux-gnu/libblas.so.3)"

# ---------------------------------------------------------------- 2. HiGHS
step "[2/6] HiGHS ${HIGHS_VERSION} (solveur de linprog, comme MATLAB)"
if [[ -f "${PREFIX}/lib/cmake/highs/highs-config.cmake" ]]; then
  echo "HiGHS déjà installé dans ${PREFIX}"
else
  rm -rf "${BUILD_DIR}/HiGHS"
  mkdir -p "${BUILD_DIR}"
  git clone --depth 1 --branch "${HIGHS_VERSION}" https://github.com/ERGO-Code/HiGHS.git "${BUILD_DIR}/HiGHS"
  cmake -S "${BUILD_DIR}/HiGHS" -B "${BUILD_DIR}/HiGHS/build" -DCMAKE_BUILD_TYPE=Release \
        -DBUILD_SHARED_LIBS=ON -DFAST_BUILD=ON -DBUILD_TESTING=OFF -DCMAKE_INSTALL_PREFIX="${PREFIX}"
  cmake --build "${BUILD_DIR}/HiGHS/build" -j "${NPROC}"
  cmake --install "${BUILD_DIR}/HiGHS/build"
  ldconfig
fi

# ---------------------------------------------------------------- 3. matlab++
step "[3/6] Compilation de matlab++ (threads par défaut : ${MATLAB_THREADS})"
rm -rf "${BUILD_DIR}/matlab"
cmake -S "${SRC_DIR}" -B "${BUILD_DIR}/matlab" -DCMAKE_BUILD_TYPE=Release \
      -DCMAKE_INSTALL_PREFIX="${PREFIX}" -DMATLAB_DEFAULT_THREADS="${MATLAB_THREADS}"
cmake --build "${BUILD_DIR}/matlab" -j "${NPROC}"

# ---------------------------------------------------------------- 4. tests
step "[4/6] Tests"
(cd /tmp && "${BUILD_DIR}/matlab/test_matlab")

# ---------------------------------------------------------------- 5. installation
step "[5/6] Installation dans ${PREFIX}"
cmake --install "${BUILD_DIR}/matlab"
ldconfig
cp "${BUILD_DIR}/matlab/install_manifest.txt" "${PREFIX}/share/matlab-install_manifest.txt" 2>/dev/null || true

# documentation lisible par tous
mkdir -p "${PREFIX}/share/matlab"
cp "${SRC_DIR}/README.md" "${PREFIX}/share/matlab/README.md"
chmod -R a+rX "${PREFIX}/share/matlab" "${PREFIX}/include/matlab" "${PREFIX}/include/matlab.hpp"

# ---------------------------------------------------------------- 6. vérification
step "[6/6] Vérification : compilation d'un petit programme comme un utilisateur"
TMP="$(mktemp -d)"
cat > "${TMP}/verif.cpp" <<'CPP'
#include <matlab.hpp>
using namespace matlab;
int main() {
  mat A = {{4, 1}, {1, 3}};
  vec b = {1, 2};
  vec x = mldivide(A, b);          // x = A \ b
  return norm(A * x - b) < 1e-12 ? 0 : 1;
}
CPP
(cd "${TMP}" && matlab-c++ verif.cpp >/dev/null && ./verif && echo "Programme de vérification compilé et exécuté : OK")
rm -rf "${TMP}"

echo
echo "matlab++ est installé."
echo "  Compiler :       matlab-c++ mon_programme.cpp"
echo "  Documentation :  ${PREFIX}/share/matlab/README.md"
echo "  Exemples :       paquet séparé matlab-exemples (voir son README)"
