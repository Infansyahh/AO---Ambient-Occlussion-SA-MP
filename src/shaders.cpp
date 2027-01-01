#include "shaders.h"
#include "logger.h"

#include <windows.h>
#include <d3dcompiler.h>
#include <cstdio>

namespace lightao {

namespace {

using D3DCompileFn = HRESULT(WINAPI*)(LPCVOID, SIZE_T, LPCSTR,
                                      const D3D_SHADER_MACRO*, ID3DInclude*,
                                      LPCSTR, LPCSTR, UINT, UINT,
                                      ID3DBlob**, ID3DBlob**);

D3DCompileFn LoadD3DCompile(std::string& outLoadedDll) {
    static D3DCompileFn cachedFn = nullptr;
    static std::string cachedDll;
    if (cachedFn) {
        outLoadedDll = cachedDll;
        return cachedFn;
    }

    const char* candidates[] = {
        "d3dcompiler_47.dll",
        "d3dcompiler_43.dll"
    };
    for (const char* dllName : candidates) {
        HMODULE mod = LoadLibraryA(dllName);
        if (mod) {
            auto fn = reinterpret_cast<D3DCompileFn>(GetProcAddress(mod, "D3DCompile"));
            if (fn) {
                cachedFn = fn;
                cachedDll = dllName;
                outLoadedDll = cachedDll;
                return cachedFn;
            }
        }
    }
    return nullptr;
}

// Embedded HLSL SM 3.0 shaders for Occlusion Pass, Edge-Preserving Blur, and Composite Pass.
const char* kOcclusionShaderSource = R"HLSL(
sampler2D DepthSampler : register(s0);

// c0: (proj11, proj22, proj33, proj43)
// c1: (intensity, radius, bias, aspect)
// c2: (fadeStart, fadeEnd, invWidth, invHeight)
float4 gProj     : register(c0);
float4 gAoParams : register(c1);
float4 gFadeTex  : register(c2);

float LinearizeDepth(float rawZ) {
    float denom = max(gProj.z - rawZ, 1e-5);
    return (-gProj.w) / denom;
}

float3 ReconstructViewPos(float2 uv, float linearZ) {
    float2 ndc = float2(uv.x * 2.0 - 1.0, 1.0 - uv.y * 2.0);
    return float3(ndc.x * linearZ / gProj.x, ndc.y * linearZ / gProj.y, linearZ);
}

float2 PackDepth16(float normDepth) {
    float d = saturate(normDepth) * 255.0;
    float hi = floor(d);
    float lo = frac(d);
    return float2(hi / 255.0, lo);
}

float3 ReconstructNormal(float2 uv, float3 centerPos, float2 invTex) {
    // Clamp neighbor taps inside safe interior so screen borders never spike normals
    float2 uvL = float2(max(uv.x - invTex.x, invTex.x), uv.y);
    float2 uvR = float2(min(uv.x + invTex.x, 1.0 - invTex.x), uv.y);
    float2 uvU = float2(uv.x, max(uv.y - invTex.y, invTex.y));
    float2 uvD = float2(uv.x, min(uv.y + invTex.y, 1.0 - invTex.y));

    float3 posL = ReconstructViewPos(uvL, LinearizeDepth(tex2D(DepthSampler, uvL).r));
    float3 posR = ReconstructViewPos(uvR, LinearizeDepth(tex2D(DepthSampler, uvR).r));
    float3 posU = ReconstructViewPos(uvU, LinearizeDepth(tex2D(DepthSampler, uvU).r));
    float3 posD = ReconstructViewPos(uvD, LinearizeDepth(tex2D(DepthSampler, uvD).r));

    // Pick smaller depth delta on each axis to avoid edge halos and border spikes
    float3 dX = (abs(posR.z - centerPos.z) < abs(centerPos.z - posL.z))
        ? (posR - centerPos)
        : (centerPos - posL);
    float3 dY = (abs(posD.z - centerPos.z) < abs(centerPos.z - posU.z))
        ? (posD - centerPos)
        : (centerPos - posU);

    // In LH D3D9 view space (+X right, +Y up, +Z into screen),
    // dX points +X and dY points -Y, so cross(dX, dY) points toward camera (-Z).
    return normalize(cross(dX, dY) + float3(0.0, 0.0, -1e-6));
}

float4 main(float2 uv : TEXCOORD0) : COLOR0 {
    float rawZ = tex2D(DepthSampler, uv).r;
    float linearZ = LinearizeDepth(rawZ);

    float fadeStart = gFadeTex.x;
    float fadeEnd   = gFadeTex.y;
    float2 invTex   = gFadeTex.zw;
    float2 packedZ  = PackDepth16(linearZ / max(fadeEnd, 1.0));

    // Skybox, near-plane border garbage, or beyond Distance Fade: zero occlusion
    if (rawZ <= 0.0001 || rawZ >= 0.9999 || linearZ >= fadeEnd) {
        return float4(1.0, packedZ.x, packedZ.y, 1.0);
    }

    // Smoothly fade out within outermost 3 half-res texels (~6 full-res px) to prevent edge lines
    float2 distToEdge = min(uv, 1.0 - uv);
    float edgeFade = saturate(min(distToEdge.x / max(invTex.x * 3.0, 1e-5),
                                  distToEdge.y / max(invTex.y * 3.0, 1e-5)));
    if (edgeFade <= 0.001) {
        return float4(1.0, packedZ.x, packedZ.y, 1.0);
    }

    float3 viewPos = ReconstructViewPos(uv, linearZ);
    float3 normal  = ReconstructNormal(uv, viewPos, invTex);

    float intensity = gAoParams.x;
    float radius    = gAoParams.y;
    float bias      = gAoParams.z;
    float aspect    = gAoParams.w;

    // Interleaved gradient noise for stable per-pixel spiral rotation
    float2 pixelPos = uv / max(invTex, float2(1e-5, 1e-5));
    float randAngle = frac(52.9829189 * frac(dot(pixelPos, float2(0.06711056, 0.00583715)))) * 6.2831853;

    // Projected screen-space sampling radius, clamped to preserve texture cache coherence
    float screenRadius = clamp(radius * gProj.y * 0.5 / max(linearZ, 0.1), invTex.y * 2.0, 0.065);
    float invRadius = 1.0 / max(radius, 0.05);
    float biasNorm  = bias * invRadius;

    float2 safeMin = invTex * 2.0;
    float2 safeMax = 1.0 - safeMin;

    float occlusion = 0.0;
    float validCount = 0.0;
    const float kTurns = 7.0;
    const float kInvSamples = 1.0 / float(NUM_SAMPLES);

    [unroll]
    for (int i = 0; i < NUM_SAMPLES; ++i) {
        float alpha = (float(i) + 0.5) * kInvSamples;
        float angle = alpha * kTurns * 6.2831853 + randAngle;
        float2 dir  = float2(cos(angle) / max(aspect, 0.5), sin(angle));
        float2 sUv  = uv + dir * (alpha * screenRadius);

        // Skip off-screen or outer-border samples so CLAMP never creates fake edge occlusion
        if (sUv.x > safeMin.x && sUv.x < safeMax.x &&
            sUv.y > safeMin.y && sUv.y < safeMax.y) {
            float sRawZ = tex2Dlod(DepthSampler, float4(sUv, 0.0, 0.0)).r;
            if (sRawZ > 0.0001 && sRawZ < 0.9999) {
                float sLinZ = LinearizeDepth(sRawZ);
                float3 sPos = ReconstructViewPos(sUv, sLinZ);

                float3 u = (sPos - viewPos) * invRadius;
                float uu = dot(u, u);
                float un = dot(u, normal);

                float falloff = max(1.0 - uu, 0.0);
                float sampleOcc = falloff * falloff * max((un - biasNorm) / (uu + 0.04), 0.0);
                occlusion += sampleOcc;
                validCount += 1.0;
            }
        }
    }

    float normFactor = (validCount > 0.5) ? (1.0 / validCount) : 0.0;
    float ao = saturate(1.0 - (2.4 * intensity * normFactor) * occlusion);
    ao = max(ao, 0.05);

    // Distance Fade + Screen-Border Fade
    float distFade = saturate((fadeEnd - linearZ) / max(fadeEnd - fadeStart, 0.001));
    ao = lerp(1.0, ao, distFade * edgeFade);

    return float4(ao, packedZ.x, packedZ.y, 1.0);
}
)HLSL";

const char* kBlurShaderSource = R"HLSL(
sampler2D AoSampler : register(s0);

// c0: (stepX, stepY, blurSharpness, 0)
float4 gBlurParams : register(c0);

float UnpackDepth16(float2 gb) {
    return gb.x + gb.y / 255.0;
}

float4 main(float2 uv : TEXCOORD0) : COLOR0 {
    float4 center = tex2D(AoSampler, uv);
    float centerAo = center.r;
    float centerZ  = UnpackDepth16(center.gb);

    float2 stepUv    = gBlurParams.xy;
    float sharpness  = gBlurParams.z * 25.0;

    float totalAo = centerAo;
    float totalW  = 1.0;

    static const float kSpatial[4] = { 0.88, 0.62, 0.35, 0.16 };

    [unroll]
    for (int i = 1; i <= 4; ++i) {
        float2 off = stepUv * float(i);
        float spatialW = kSpatial[i - 1];

        float4 sPos = tex2D(AoSampler, uv + off);
        float zPos  = UnpackDepth16(sPos.gb);
        float wPos  = spatialW * exp(-abs(zPos - centerZ) * sharpness);
        totalAo += sPos.r * wPos;
        totalW  += wPos;

        float4 sNeg = tex2D(AoSampler, uv - off);
        float zNeg  = UnpackDepth16(sNeg.gb);
        float wNeg  = spatialW * exp(-abs(zNeg - centerZ) * sharpness);
        totalAo += sNeg.r * wNeg;
        totalW  += wNeg;
    }

    float blurredAo = totalAo / max(totalW, 1e-5);
    return float4(blurredAo, center.g, center.b, 1.0);
}
)HLSL";

const char* kCompositeShaderSource = R"HLSL(
sampler2D AoSampler    : register(s0);
sampler2D DepthSampler : register(s1);

// c0: (debugMode, proj33, proj43, fadeEnd)
float4 gCompParams : register(c0);

float LinearizeDepth(float rawZ) {
    float denom = max(gCompParams.y - rawZ, 1e-5);
    return (-gCompParams.z) / denom;
}

float4 main(float2 uv : TEXCOORD0) : COLOR0 {
    float mode = gCompParams.x;

    // Mode 2: Depth View (Debug View)
    if (mode > 1.5) {
        float rawZ = tex2D(DepthSampler, uv).r;
        float linZ = LinearizeDepth(rawZ);
        float normZ = saturate(linZ / max(gCompParams.w, 1.0));
        float vis = (rawZ >= 0.9999) ? 1.0 : normZ;
        return float4(vis, vis, vis, 1.0);
    }

    // Mode 0 (Normal multiplicative composite) & Mode 1 (AO Only Debug View)
    float ao = tex2D(AoSampler, uv).r;
    return float4(ao, ao, ao, 1.0);
}
)HLSL";

bool CompileSinglePS(IDirect3DDevice9* device,
                     D3DCompileFn compileFn,
                     const char* source,
                     const char* name,
                     const D3D_SHADER_MACRO* macros,
                     IDirect3DPixelShader9** outShader,
                     std::string& outError) {
    ID3DBlob* bytecode = nullptr;
    ID3DBlob* errorBlob = nullptr;

    HRESULT hr = compileFn(
        source,
        std::strlen(source),
        name,
        macros,
        nullptr,
        "main",
        "ps_3_0",
        D3DCOMPILE_OPTIMIZATION_LEVEL3,
        0,
        &bytecode,
        &errorBlob);

    if (FAILED(hr) || !bytecode) {
        outError = std::string(name) + " compile failed: ";
        if (errorBlob && errorBlob->GetBufferPointer()) {
            outError += static_cast<const char*>(errorBlob->GetBufferPointer());
        } else {
            char buf[64];
            std::snprintf(buf, sizeof(buf), "HRESULT 0x%08lX", static_cast<unsigned long>(hr));
            outError += buf;
        }
        if (errorBlob) errorBlob->Release();
        if (bytecode) bytecode->Release();
        return false;
    }

    if (errorBlob) {
        errorBlob->Release();
    }

    hr = device->CreatePixelShader(
        static_cast<const DWORD*>(bytecode->GetBufferPointer()),
        outShader);
    bytecode->Release();

    if (FAILED(hr) || !(*outShader)) {
        char buf[128];
        std::snprintf(buf, sizeof(buf), "%s CreatePixelShader failed: HRESULT 0x%08lX",
                      name, static_cast<unsigned long>(hr));
        outError = buf;
        return false;
    }

    return true;
}

} // namespace

void CompiledShaderSet::Release() {
    if (occlusionPS) {
        occlusionPS->Release();
        occlusionPS = nullptr;
    }
    if (blurPS) {
        blurPS->Release();
        blurPS = nullptr;
    }
    if (compositePS) {
        compositePS->Release();
        compositePS = nullptr;
    }
    compiledSampleCount = 0;
}

bool CompileLightAOShaders(IDirect3DDevice9* device,
                           int sampleCount,
                           CompiledShaderSet& outShaders,
                           std::string& outError) {
    outShaders.Release();
    if (!device) {
        outError = "Null D3D9 device";
        return false;
    }

    std::string dllName;
    D3DCompileFn compileFn = LoadD3DCompile(dllName);
    if (!compileFn) {
        outError = "Failed to load d3dcompiler_47.dll or d3dcompiler_43.dll";
        return false;
    }

    char sampleStr[16];
    std::snprintf(sampleStr, sizeof(sampleStr), "%d", sampleCount);
    D3D_SHADER_MACRO macros[] = {
        {"NUM_SAMPLES", sampleStr},
        {nullptr, nullptr}
    };

    CompiledShaderSet temp{};
    if (!CompileSinglePS(device, compileFn, kOcclusionShaderSource, "LightAO_OcclusionPS", macros, &temp.occlusionPS, outError)) {
        temp.Release();
        return false;
    }
    if (!CompileSinglePS(device, compileFn, kBlurShaderSource, "LightAO_BlurPS", nullptr, &temp.blurPS, outError)) {
        temp.Release();
        return false;
    }
    if (!CompileSinglePS(device, compileFn, kCompositeShaderSource, "LightAO_CompositePS", nullptr, &temp.compositePS, outError)) {
        temp.Release();
        return false;
    }

    temp.compiledSampleCount = sampleCount;
    outShaders = temp;
    Logger::Instance().Info("Compiled LightAO HLSL SM3.0 shaders via %s (samples=%d)",
                            dllName.c_str(), sampleCount);
    return true;
}

} // namespace lightao
