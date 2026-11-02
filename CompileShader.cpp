#include <cstdio>
#include <d3dcompiler.h>
#include <memory>
#include <string>
#include <wrl/client.h>

int wmain(int argc, wchar_t** argv) {
    if (argc != 6)
        return 1;
    auto ascii = [](const wchar_t* text) { return std::string(text, text + wcslen(text)); };
    std::string entry = ascii(argv[2]);
    std::string profile = ascii(argv[3]);
    std::string name = ascii(argv[4]);
    Microsoft::WRL::ComPtr<ID3DBlob> code, errors;
    HRESULT hr =
        D3DCompileFromFile(argv[1], nullptr, D3D_COMPILE_STANDARD_FILE_INCLUDE, entry.c_str(),
                           profile.c_str(), D3DCOMPILE_ENABLE_STRICTNESS | D3DCOMPILE_OPTIMIZATION_LEVEL3, 0,
                           code.GetAddressOf(), errors.GetAddressOf());
    if (FAILED(hr)) {
        if (errors)
            std::fwrite(errors->GetBufferPointer(), 1, errors->GetBufferSize(), stderr);
        return 1;
    }
    std::unique_ptr<FILE, decltype(&std::fclose)> output(_wfopen(argv[5], L"wb"), &std::fclose);
    if (!output)
        return 1;
    std::fprintf(output.get(),
                 "#pragma once\nnamespace glass::material::shaders {\ninline constexpr unsigned char %s[]{\n",
                 name.c_str());
    const auto* bytes = static_cast<const unsigned char*>(code->GetBufferPointer());
    for (size_t i = 0; i < code->GetBufferSize(); ++i)
        std::fprintf(output.get(), "%u,%s", static_cast<unsigned>(bytes[i]), i % 24 == 23 ? "\n" : "");
    std::fputs("\n};\n}\n", output.get());
    return std::fflush(output.get()) == 0 && !std::ferror(output.get()) ? 0 : 1;
}
