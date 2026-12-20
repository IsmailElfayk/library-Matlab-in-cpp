// Entrées / sorties : importdata, writematrix, fichiers .mat (matio)
#include "matlab/io.hpp"

#include <matio.h>

#include <cstdlib>
#include <fstream>
#include <sstream>
#include <stdexcept>

namespace matlab {

// =================================================================== importdata
mat importdata(const std::string& path) {
  std::ifstream in(path);
  if (!in) throw std::runtime_error("importdata : impossible d'ouvrir " + path);
  std::vector<std::vector<double>> rows;
  std::string line;
  size_t block_start = 0, ncols = 0;
  while (std::getline(in, line)) {
    for (char& ch : line)
      if (ch == ',' || ch == ';' || ch == '\t' || ch == '\r') ch = ' ';
    std::istringstream ss(line);
    std::vector<double> r;
    std::string tok;
    bool numeric = true;
    while (ss >> tok) {
      char* end = nullptr;
      const double v = std::strtod(tok.c_str(), &end);
      if (end == tok.c_str() || *end != '\0') { numeric = false; break; }
      r.push_back(v);
    }
    if (!numeric || r.empty()) continue;
    if (r.size() != ncols) {  // nouveau bloc
      block_start = rows.size();
      ncols = r.size();
    }
    rows.push_back(std::move(r));
  }
  if (rows.empty()) throw std::runtime_error("importdata : aucune donnée numérique dans " + path);
  const size_t nr = rows.size() - block_start;
  mat M(nr, ncols);
  for (size_t i = 0; i < nr; ++i)
    for (size_t j = 0; j < ncols; ++j) M(i, j) = rows[block_start + i][j];
  return M;
}

void writematrix(const mat& M, const std::string& path, int precision, char delim) {
  std::ofstream out(path);
  if (!out) throw std::runtime_error("writematrix : impossible d'écrire " + path);
  out.precision(precision);
  for (uword i = 0; i < M.n_rows; ++i) {
    for (uword j = 0; j < M.n_cols; ++j) {
      if (j) out << delim;
      out << M(i, j);
    }
    out << '\n';
  }
}

// =================================================================== .mat
namespace {
template <class T>
void copy_as_double(const void* src, double* dst, size_t n) {
  const T* s = static_cast<const T*>(src);
  for (size_t i = 0; i < n; ++i) dst[i] = static_cast<double>(s[i]);
}

mat var_to_mat(matvar_t* v, const std::string& name) {
  if (v->class_type == MAT_C_SPARSE) throw std::runtime_error("matload : '" + name + "' est creuse, utilisez MatFile::read_sparse");
  if (v->rank != 2) throw std::runtime_error("matload : '" + name + "' n'est pas une matrice 2D");
  if (v->isComplex) throw std::runtime_error("matload : '" + name + "' est complexe (non pris en charge)");
  const size_t m = v->dims[0], n = v->dims[1], N = m * n;
  mat M(m, n);
  switch (v->data_type) {
    case MAT_T_DOUBLE: copy_as_double<double>(v->data, M.memptr(), N); break;
    case MAT_T_SINGLE: copy_as_double<float>(v->data, M.memptr(), N); break;
    case MAT_T_INT8: copy_as_double<int8_t>(v->data, M.memptr(), N); break;
    case MAT_T_UINT8: copy_as_double<uint8_t>(v->data, M.memptr(), N); break;
    case MAT_T_INT16: copy_as_double<int16_t>(v->data, M.memptr(), N); break;
    case MAT_T_UINT16: copy_as_double<uint16_t>(v->data, M.memptr(), N); break;
    case MAT_T_INT32: copy_as_double<int32_t>(v->data, M.memptr(), N); break;
    case MAT_T_UINT32: copy_as_double<uint32_t>(v->data, M.memptr(), N); break;
    case MAT_T_INT64: copy_as_double<int64_t>(v->data, M.memptr(), N); break;
    case MAT_T_UINT64: copy_as_double<uint64_t>(v->data, M.memptr(), N); break;
    default: throw std::runtime_error("matload : type de données non pris en charge pour '" + name + "'");
  }
  return M;
}
}  // namespace

MatFile::MatFile(const std::string& path, const std::string& mode) : mf_(nullptr), path_(path) {
  mat_t* f = nullptr;
  if (mode == "r")
    f = Mat_Open(path.c_str(), MAT_ACC_RDONLY);
  else if (mode == "w")
    f = Mat_CreateVer(path.c_str(), nullptr, MAT_FT_MAT5);
  else if (mode == "a") {
    f = Mat_Open(path.c_str(), MAT_ACC_RDWR);
    if (!f) f = Mat_CreateVer(path.c_str(), nullptr, MAT_FT_MAT5);
  } else
    throw std::invalid_argument("MatFile : mode \"r\", \"w\" ou \"a\"");
  if (!f) throw std::runtime_error("MatFile : impossible d'ouvrir " + path);
  mf_ = f;
}

MatFile::~MatFile() {
  if (mf_) Mat_Close(static_cast<mat_t*>(mf_));
}

std::vector<std::string> MatFile::names() {
  auto* f = static_cast<mat_t*>(mf_);
  std::vector<std::string> out;
  Mat_Rewind(f);
  while (matvar_t* v = Mat_VarReadNextInfo(f)) {
    if (v->name) out.emplace_back(v->name);
    Mat_VarFree(v);
  }
  Mat_Rewind(f);
  return out;
}

mat MatFile::read(const std::string& name) {
  matvar_t* v = Mat_VarRead(static_cast<mat_t*>(mf_), name.c_str());
  if (!v) throw std::runtime_error("matload : variable '" + name + "' absente de " + path_);
  try {
    mat M = var_to_mat(v, name);
    Mat_VarFree(v);
    return M;
  } catch (...) {
    Mat_VarFree(v);
    throw;
  }
}

sp_mat MatFile::read_sparse(const std::string& name) {
  matvar_t* v = Mat_VarRead(static_cast<mat_t*>(mf_), name.c_str());
  if (!v) throw std::runtime_error("matload : variable '" + name + "' absente de " + path_);
  if (v->class_type != MAT_C_SPARSE) {
    sp_mat S(var_to_mat(v, name));
    Mat_VarFree(v);
    return S;
  }
  auto* sp = static_cast<mat_sparse_t*>(v->data);
  const uword m = v->dims[0], n = v->dims[1];
  const uword nnz = sp->jc[n];
  std::vector<double> vals(nnz, 1.0);
  if (v->data_type == MAT_T_DOUBLE && sp->data) copy_as_double<double>(sp->data, vals.data(), nnz);
  umat loc(2, nnz);
  for (uword j = 0; j < n; ++j)
    for (uword k = sp->jc[j]; k < sp->jc[j + 1]; ++k) {
      loc(0, k) = sp->ir[k];
      loc(1, k) = j;
    }
  Mat_VarFree(v);
  return sp_mat(loc, vec(vals), m, n);
}

void MatFile::write(const std::string& name, const mat& M) {
  auto* f = static_cast<mat_t*>(mf_);
  Mat_VarDelete(f, name.c_str());  // remplace si elle existe déjà
  size_t dims[2] = {M.n_rows, M.n_cols};
  matvar_t* v = Mat_VarCreate(name.c_str(), MAT_C_DOUBLE, MAT_T_DOUBLE, 2, dims, const_cast<double*>(M.memptr()), 0);
  if (!v || Mat_VarWrite(f, v, MAT_COMPRESSION_ZLIB) != 0) {
    if (v) Mat_VarFree(v);
    throw std::runtime_error("matsave : échec d'écriture de '" + name + "'");
  }
  Mat_VarFree(v);
}

void MatFile::write(const std::string& name, const sp_mat& S) {
  auto* f = static_cast<mat_t*>(mf_);
  Mat_VarDelete(f, name.c_str());
  S.sync();
  std::vector<mat_uint32_t> ir(S.row_indices, S.row_indices + S.n_nonzero);
  std::vector<mat_uint32_t> jc(S.col_ptrs, S.col_ptrs + S.n_cols + 1);
  std::vector<double> data(S.values, S.values + S.n_nonzero);
  mat_sparse_t sp{};
  sp.nzmax = static_cast<mat_uint32_t>(S.n_nonzero);
  sp.ir = ir.data();
  sp.nir = static_cast<mat_uint32_t>(ir.size());
  sp.jc = jc.data();
  sp.njc = static_cast<mat_uint32_t>(jc.size());
  sp.ndata = static_cast<mat_uint32_t>(data.size());
  sp.data = data.data();
  size_t dims[2] = {S.n_rows, S.n_cols};
  matvar_t* v = Mat_VarCreate(name.c_str(), MAT_C_SPARSE, MAT_T_DOUBLE, 2, dims, &sp, MAT_F_DONT_COPY_DATA);
  if (!v || Mat_VarWrite(f, v, MAT_COMPRESSION_ZLIB) != 0) {
    if (v) Mat_VarFree(v);
    throw std::runtime_error("matsave : échec d'écriture de '" + name + "'");
  }
  Mat_VarFree(v);
}

mat matload(const std::string& path, const std::string& name) { return MatFile(path, "r").read(name); }

void matsave(const std::string& path, std::initializer_list<std::pair<std::string, mat>> vars) {
  MatFile F(path, "w");
  for (const auto& [n, M] : vars) F.write(n, M);
}

}  // namespace matlab
