// matlab++ — implémentation des opérations ensemblistes et utilitaires (v1.1.0)
#include "matlab/setops.hpp"

#include <algorithm>
#include <numeric>
#include <stdexcept>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace matlab {

namespace detail {

// --- unique 'stable' : garde la première occurrence, dans l'ordre d'origine
template <class T>
arma::Col<T> unique_stable_impl(const arma::Col<T>& v) {
    std::vector<T> out;
    out.reserve(v.n_elem);
    std::unordered_set<T> vus;
    vus.reserve(v.n_elem * 2 + 1);
    for (arma::uword i = 0; i < v.n_elem; ++i) {
        if (vus.insert(v[i]).second) out.push_back(v[i]);
    }
    return arma::Col<T>(out);
}

// --- intersect : communs, triés, uniques
template <class T>
arma::Col<T> intersect_impl(const arma::Col<T>& a, const arma::Col<T>& b) {
    std::unordered_set<T> sb(b.begin(), b.end());
    std::unordered_set<T> ajoutes;
    std::vector<T> out;
    for (arma::uword i = 0; i < a.n_elem; ++i) {
        const T x = a[i];
        if (sb.count(x) && ajoutes.insert(x).second) out.push_back(x);
    }
    std::sort(out.begin(), out.end());
    return arma::Col<T>(out);
}

// --- union : réunion triée, unique
template <class T>
arma::Col<T> union_impl(const arma::Col<T>& a, const arma::Col<T>& b) {
    std::vector<T> s;
    s.reserve(a.n_elem + b.n_elem);
    s.insert(s.end(), a.begin(), a.end());
    s.insert(s.end(), b.begin(), b.end());
    std::sort(s.begin(), s.end());
    s.erase(std::unique(s.begin(), s.end()), s.end());
    return arma::Col<T>(s);
}

// --- setdiff : a sans b, trié, unique
template <class T>
arma::Col<T> setdiff_impl(const arma::Col<T>& a, const arma::Col<T>& b) {
    std::unordered_set<T> sb(b.begin(), b.end());
    std::unordered_set<T> ajoutes;
    std::vector<T> out;
    for (arma::uword i = 0; i < a.n_elem; ++i) {
        const T x = a[i];
        if (!sb.count(x) && ajoutes.insert(x).second) out.push_back(x);
    }
    std::sort(out.begin(), out.end());
    return arma::Col<T>(out);
}

// --- ismember : 0/1 ; loc = première occurrence (0-based) ou -1
template <class T>
arma::uvec ismember_impl(const arma::Col<T>& a, const arma::Col<T>& b, arma::ivec* loc) {
    std::unordered_map<T, arma::sword> premier;
    premier.reserve(b.n_elem * 2 + 1);
    for (arma::sword j = 0; j < static_cast<arma::sword>(b.n_elem); ++j) {
        premier.emplace(b[static_cast<arma::uword>(j)], j);  // emplace garde la 1re
    }
    arma::uvec tf(a.n_elem);
    if (loc) loc->set_size(a.n_elem);
    for (arma::uword i = 0; i < a.n_elem; ++i) {
        auto it = premier.find(a[i]);
        const bool dedans = (it != premier.end());
        tf[i] = dedans ? arma::uword(1) : arma::uword(0);
        if (loc) (*loc)[i] = dedans ? it->second : arma::sword(-1);
    }
    return tf;
}

// --- unique 'rows' : lignes uniques triées lexicographiquement
template <class T>
arma::Mat<T> unique_rows_impl(const arma::Mat<T>& M) {
    const arma::uword nr = M.n_rows, nc = M.n_cols;
    std::vector<arma::uword> ordre(nr);
    std::iota(ordre.begin(), ordre.end(), arma::uword(0));
    auto avant = [&](arma::uword r1, arma::uword r2) {
        for (arma::uword c = 0; c < nc; ++c) {
            if (M(r1, c) < M(r2, c)) return true;
            if (M(r1, c) > M(r2, c)) return false;
        }
        return false;  // lignes égales
    };
    std::sort(ordre.begin(), ordre.end(), avant);

    std::vector<arma::uword> garde;
    for (std::size_t i = 0; i < ordre.size(); ++i) {
        if (i == 0) { garde.push_back(ordre[i]); continue; }
        const arma::uword r = ordre[i], p = garde.back();
        bool egal = true;
        for (arma::uword c = 0; c < nc; ++c) {
            if (M(r, c) != M(p, c)) { egal = false; break; }
        }
        if (!egal) garde.push_back(r);
    }
    arma::Mat<T> R(garde.size(), nc);
    for (std::size_t i = 0; i < garde.size(); ++i) R.row(i) = M.row(garde[i]);
    return R;
}

}  // namespace detail

// ================================================================ interfaces
// --- unique_stable
vec  unique_stable(const vec&  v) { return detail::unique_stable_impl(v); }
uvec unique_stable(const uvec& v) { return detail::unique_stable_impl(v); }
ivec unique_stable(const ivec& v) { return detail::unique_stable_impl(v); }

// --- intersect
vec  intersect(const vec&  a, const vec&  b) { return detail::intersect_impl(a, b); }
uvec intersect(const uvec& a, const uvec& b) { return detail::intersect_impl(a, b); }
ivec intersect(const ivec& a, const ivec& b) { return detail::intersect_impl(a, b); }

// --- set_union
vec  set_union(const vec&  a, const vec&  b) { return detail::union_impl(a, b); }
uvec set_union(const uvec& a, const uvec& b) { return detail::union_impl(a, b); }
ivec set_union(const ivec& a, const ivec& b) { return detail::union_impl(a, b); }

// --- setdiff
vec  setdiff(const vec&  a, const vec&  b) { return detail::setdiff_impl(a, b); }
uvec setdiff(const uvec& a, const uvec& b) { return detail::setdiff_impl(a, b); }
ivec setdiff(const ivec& a, const ivec& b) { return detail::setdiff_impl(a, b); }

// --- ismember
uvec ismember(const vec&  a, const vec&  b) { return detail::ismember_impl(a, b, nullptr); }
uvec ismember(const uvec& a, const uvec& b) { return detail::ismember_impl(a, b, nullptr); }
uvec ismember(const ivec& a, const ivec& b) { return detail::ismember_impl(a, b, nullptr); }
uvec ismember(const vec&  a, const vec&  b, ivec& loc) { return detail::ismember_impl(a, b, &loc); }
uvec ismember(const uvec& a, const uvec& b, ivec& loc) { return detail::ismember_impl(a, b, &loc); }
uvec ismember(const ivec& a, const ivec& b, ivec& loc) { return detail::ismember_impl(a, b, &loc); }

// --- accumarray
vec accumarray(const uvec& subs, const vec& val, uword n) {
    if (subs.n_elem != val.n_elem)
        throw std::logic_error("accumarray : subs et val n'ont pas la même taille");
    uword m = n;
    if (m == 0) m = (subs.n_elem == 0) ? 0 : (subs.max() + 1);
    vec s(m, arma::fill::zeros);
    for (uword i = 0; i < subs.n_elem; ++i) {
        const uword k = subs[i];
        if (k >= m) throw std::out_of_range("accumarray : indice de subs hors limites");
        s[k] += val[i];
    }
    return s;
}
vec accumarray(const uvec& subs, double val, uword n) {
    uword m = n;
    if (m == 0) m = (subs.n_elem == 0) ? 0 : (subs.max() + 1);
    vec s(m, arma::fill::zeros);
    for (uword i = 0; i < subs.n_elem; ++i) {
        const uword k = subs[i];
        if (k >= m) throw std::out_of_range("accumarray : indice de subs hors limites");
        s[k] += val;
    }
    return s;
}

// --- unique_rows
mat  unique_rows(const mat&  M) { return detail::unique_rows_impl(M); }
umat unique_rows(const umat& M) { return detail::unique_rows_impl(M); }

}  // namespace matlab
