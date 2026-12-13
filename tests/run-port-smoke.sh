#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
tmp=$(mktemp -d); trap 'rm -rf "$tmp"' EXIT
cxx=${CXX:-g++}
common=(-std=c++17 -O2 -pthread -I.)
"$cxx" "${common[@]}" tests/dictionary_smoke.cpp MozcSystemLexicon.cpp LexiconRegistry.cpp -o "$tmp/dict"
"$tmp/dict" dictionaries
"$cxx" "${common[@]}" tests/android_engine_smoke.cpp AndroidEngine.cpp android-native/{converter_native,louds_native,session_native,system_ngram_native}.cpp MozcSystemLexicon.cpp LexiconRegistry.cpp -o "$tmp/engine"
"$tmp/engine" dictionaries
"$cxx" "${common[@]}" tests/android_learning_smoke.cpp AndroidLearning.cpp -o "$tmp/learn"
"$tmp/learn"
"$cxx" "${common[@]}" tests/android_extras_smoke.cpp AndroidExtras.cpp MozcSystemLexicon.cpp android-native/kana_typo_neon.cpp -o "$tmp/extras"
"$tmp/extras" dictionaries
java -jar dictionaries/android-runtime/utility/sumire-utility.jar 0031002b0032003d
java -jar dictionaries/android-runtime/utility/sumire-utility.jar 003100300030006b006d
