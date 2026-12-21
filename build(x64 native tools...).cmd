cmake -B build -G "Visual Studio 18 2026" -A x64 -DGGML_CUDA=ON -DCMAKE_CUDA_FLAGS="-forward-slash-prefix-opts"
cmake --build build --config Release --parallel