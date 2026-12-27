#include "../STEP_ogg/OpusTagWriter.h"
#include <fstream>

// Test-only frontend: changes are UTF-8 key/value lines in a separate file.
int main(int argc, char** argv) {
    if (argc != 4) return 3;
    std::ifstream list(argv[3], std::ios::binary);
    if (!list) return 3;
    std::vector<ste_opus::Update> changes;
    std::string key, value;
    while (std::getline(list, key)) {
        if (!std::getline(list, value)) return 3;
        changes.push_back({key, value});
    }
    FILE* input = std::fopen(argv[1], "rb");
    FILE* output = std::fopen(argv[2], "wb");
    if (!input || !output) {
        if (input) std::fclose(input);
        if (output) std::fclose(output);
        return 3;
    }
    const auto result = ste_opus::Rewrite(input, output, changes);
    const int readClose = std::fclose(input);
    const int writeClose = std::fclose(output);
    if (result == ste_opus::Result::Written && !readClose && !writeClose) return 0;
    std::remove(argv[2]);
    return result == ste_opus::Result::Unchanged ? 2 : 1;
}
