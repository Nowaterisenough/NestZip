#include <Windows.h>
#include <filesystem>
#include <string_view>

// Stand in for the native extractor when testing invalid payloads and failed startups.
int main(int argc, char** argv) {
    if (argc != 2 || std::string_view(argv[1]) != "--extract-update") return 23;
    wchar_t source[32768]{};
    const auto size = GetEnvironmentVariableW(L"NESTZIP_TEST_RUNTIME", source, ARRAYSIZE(source));
    if (!size || size >= ARRAYSIZE(source)) return 1;
    namespace fs = std::filesystem;
    std::error_code error;
    fs::copy(source, fs::current_path(), fs::copy_options::recursive, error);
    return error ? 1 : 0;
}
