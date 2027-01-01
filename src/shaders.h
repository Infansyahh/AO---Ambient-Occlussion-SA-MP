#pragma once

#include <d3d9.h>
#include <string>

namespace lightao {

struct CompiledShaderSet {
    IDirect3DPixelShader9* occlusionPS = nullptr;
    IDirect3DPixelShader9* blurPS = nullptr;
    IDirect3DPixelShader9* compositePS = nullptr;
    int compiledSampleCount = 0;

    void Release();
    bool IsValid() const {
        return occlusionPS != nullptr && blurPS != nullptr && compositePS != nullptr;
    }
};

// Compiles embedded HLSL SM3.0 shaders via Windows D3DCompiler_47.dll (fallback D3DCompiler_43.dll).
bool CompileLightAOShaders(IDirect3DDevice9* device,
                           int sampleCount,
                           CompiledShaderSet& outShaders,
                           std::string& outError);

} // namespace lightao
