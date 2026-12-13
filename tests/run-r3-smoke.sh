#!/usr/bin/env bash
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
build="$(mktemp -d)"
trap 'rm -rf "$build"' EXIT
cmake -S "$root/desktop-zenz" -B "$build/zenz" -DCMAKE_BUILD_TYPE=Release
cmake --build "$build/zenz" --target zenz_port_test -j 3
"$build/zenz/zenz_port_test"
cmake -S "$root/desktop-ai" -B "$build/ai" -DCMAKE_BUILD_TYPE=Release
cmake --build "$build/ai" --target SumireDesktopAi -j 3
printf '70726f6265\n\n\n' | "$build/ai/SumireDesktopAi" | grep -x OK
c++ -std=c++17 -O1 "$root/tests/r3_policy_test.cpp" "$root/AndroidNgWords.cpp" "$root/AndroidEnglishGrammar.cpp" "$root/AndroidLearning.cpp" -o "$build/policy"
"$build/policy" "$root/dictionaries/android-runtime/english/verb-forms.tsv" "$build/policy-data"
