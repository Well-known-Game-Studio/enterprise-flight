for p in "$@"; do clang++ -O2 -std=c++17 -D_USE_MATH_DEFINES -D_CRT_SECURE_NO_WARNINGS -D_ALLOW_COMPILER_AND_STL_VERSION_MISMATCH $p.cpp -o $p.exe 2>&1 | grep -E "error" | head; done
