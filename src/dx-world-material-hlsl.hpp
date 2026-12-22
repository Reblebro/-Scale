#pragma once
namespace dxfractal {
// This is the original GL world array, not the separate DX preview atlas.
// Set a WRAP sampler and provide derivatives from the uniform pixel path.
inline constexpr char MaterialArrayHlsl[]=R"HLSL(
Texture2DArray<float4> worldMaterialArray : register(t3);
SamplerState worldMaterialSampler : register(s3);

bool dxWorldMaterialUsesArray(float rawMaterial,float2 uv,bool terrainSurface,float quality) {
    if(isnan(rawMaterial)||rawMaterial<0.||rawMaterial>=38.)return false;
    const int layer=(int)rawMaterial;
    const float tag=rawMaterial-(float)layer;
    if(layer==14)return false;
    if(layer==13 && !terrainSurface && abs(tag-.2275390625)<.0001)return false;
    if(quality==3. && !terrainSurface && tag>.229 && tag<.24)return false;
    if(quality==3. && terrainSurface && layer==3 && tag>.21 && tag<.226 &&
        uv.y>=-97. && uv.y<=-96.)return false;
    return !terrainSurface || !((layer>=1 && layer<=13 && layer!=11)||layer==15);
}
float3 dxSampleWorldMaterial(int layer,float2 uv,float2 uvDx,float2 uvDy,float lodBias) {
    const float footprintScale=exp2(clamp(lodBias,-16.,16.));
    return worldMaterialArray.SampleGrad(worldMaterialSampler,float3(uv,(float)layer),
        uvDx*footprintScale,uvDy*footprintScale).rgb;
}
)HLSL";
}
