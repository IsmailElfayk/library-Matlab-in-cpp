#!/usr/bin/env bash
# =====================================================================
#  Renomme toute la bibliothèque (namespace, en-têtes, cible CMake,
#  commande de compilation, pkg-config) d'un seul coup.
#
#      scripts/rename-project.sh <nouveau_nom>
#
#  <nouveau_nom> doit être un identifiant C++ valide en minuscules
#  (lettres, chiffres, _ ; commençant par une lettre), par ex. matcpp, mlpp.
#
#  Exemple :
#      scripts/rename-project.sh matcpp
#  puis :  #include <matcpp.hpp> / using namespace matcpp;
#
#  À lancer depuis la racine du dépôt. Idempotent tant qu'on part de « matlab ».
# =====================================================================
set -euo pipefail

NEW="${1:-}"
OLD="matlab"
if [[ -z "$NEW" ]]; then
  echo "Usage : scripts/rename-project.sh <nouveau_nom>" >&2; exit 1
fi
if ! [[ "$NEW" =~ ^[a-z][a-z0-9_]*$ ]]; then
  echo "Nom invalide : « $NEW » (attendu : minuscules, chiffres, _, commençant par une lettre)" >&2
  exit 1
fi
UP_OLD="MATLAB"
UP_NEW="$(printf '%s' "$NEW" | tr '[:lower:]' '[:upper:]')"

cd "$(dirname "$0")/.."

# Fichiers texte à traiter (on exclut .git et le script lui-même)
mapfile -t FILES < <(grep -rIl -e "$OLD" -e "${UP_OLD}_" . \
  --exclude-dir=.git --exclude="rename-project.sh" 2>/dev/null || true)

for f in "${FILES[@]}"; do
  sed -i \
    -e "s@${OLD}::@${NEW}::@g" \
    -e "s@namespace ${OLD}@namespace ${NEW}@g" \
    -e "s@${UP_OLD}_@${UP_NEW}_@g" \
    -e "s@${OLD}@${NEW}@g" \
    "$f"
done

# Renommage des fichiers et dossiers
[[ -f include/${OLD}.hpp ]]      && mv include/${OLD}.hpp      include/${NEW}.hpp
[[ -d include/${OLD} ]]          && mv include/${OLD}          include/${NEW}
[[ -f tools/${OLD}-c++.in ]]     && mv tools/${OLD}-c++.in     tools/${NEW}-c++.in
[[ -f tools/${OLD}.pc.in ]]      && mv tools/${OLD}.pc.in      tools/${NEW}.pc.in
[[ -f tests/test_${OLD}.cpp ]]   && mv tests/test_${OLD}.cpp   tests/test_${NEW}.cpp

echo "Renommé « ${OLD} » → « ${NEW} »."
echo "Vérifiez qu'il ne reste rien :  grep -rn '${OLD}' . --exclude-dir=.git"
