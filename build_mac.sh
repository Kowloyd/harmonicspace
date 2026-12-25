#!/bin/bash
# Builds AU + VST3 + Standalone and installs the plugins for this user.
set -e
cd "$(dirname "$0")"
command -v cmake >/dev/null || { echo "CMake nije instaliran: https://cmake.org/download ili 'brew install cmake'"; exit 1; }
xcrun --find clang++ >/dev/null 2>&1 || { echo "Xcode nije podesen. Instalirajte Xcode iz App Store-a i jednom ga otvorite."; exit 1; }
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel
# The long tests (about 4 min) are left out here: ctest --test-dir build -R "reverb|cloud"
ctest --test-dir build -C Release -E "reverb|cloud" --output-on-failure
echo; echo "== Apple AU provjera =="
killall -9 AudioComponentRegistrar 2>/dev/null || true
if auval -v aumf Hrm1 Hspc | tail -n 5 && [ "${PIPESTATUS[0]}" = 0 ]; then echo "AU je prosao provjeru."; else echo "AU provjera NIJE prosla. Posaljite ispis komande: auval -v aumf Hrm1 Hspc"; fi
echo; echo "Gotovo. Ponovo pokrenite DAW."
