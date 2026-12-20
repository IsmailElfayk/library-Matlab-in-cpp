// matlab++ — lecture / écriture de fichiers
#pragma once

#include <initializer_list>
#include <string>
#include <utility>

#include "core.hpp"

namespace matlab {

// M = importdata(fichier) : comme importdata(...).data de MATLAB.
// Les lignes de texte (en-têtes) sont ignorées ; renvoie le dernier bloc
// de lignes numériques ayant le même nombre de colonnes.
mat importdata(const std::string& path);

// Écriture texte (comme writematrix / dlmwrite) ; precision = chiffres significatifs
void writematrix(const mat& M, const std::string& path, int precision = 16, char delim = ' ');

// ---------------------------------------------------------------- fichiers .mat
// Échange de données avec MATLAB, Octave et Python (scipy.io.loadmat).
//   mat B = matload("data.mat", "B");
//   matsave("res.mat", {{"U", U}, {"err", err}});
//   MatFile F("res.mat", "w");  F.write("A", A_creuse);  F.write("b", b);
mat matload(const std::string& path, const std::string& name);
void matsave(const std::string& path, std::initializer_list<std::pair<std::string, mat>> vars);

class MatFile {
 public:
  // mode : "r" lecture, "w" écriture (écrase, format v7 compressé), "a" ajout
  MatFile(const std::string& path, const std::string& mode = "r");
  ~MatFile();
  MatFile(const MatFile&) = delete;
  MatFile& operator=(const MatFile&) = delete;

  std::vector<std::string> names();  // équivalent de whos
  mat read(const std::string& name);
  sp_mat read_sparse(const std::string& name);
  void write(const std::string& name, const mat& M);
  void write(const std::string& name, const sp_mat& S);

 private:
  void* mf_;
  std::string path_;
};

}  // namespace matlab
