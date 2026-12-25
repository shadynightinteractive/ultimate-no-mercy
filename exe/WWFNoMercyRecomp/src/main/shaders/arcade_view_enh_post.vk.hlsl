// Enhanced-mode linear HDR post-processing shaders for the Vulkan backend
// (mirroring Direct3D 12's HLSL_ENH_POST in arcade_view_d3d12.cpp):
// 1/4-res soft-knee bloom extract, separable 9-tap Gaussian blur, and ACES filmic tonemap.
struct EnhPostC { float4 p0; float4 p1; };
[[vk::push_constant]] EnhPostC pc;
[[vk::binding(0, 1)]] Texture2D tex0;
[[vk::binding(0, 2)]] SamplerState smp;
[[vk::binding(0, 3)]] Texture2D tex2;
struct VO { float4 pos : SV_Position; float2 uv : TEXCOORD0; };
float3 aces(float3 x) {
    return saturate((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14));
}
float4 ps_bloom_extract(VO i) : SV_Target {
    float2 d = pc.p0.xy;
    float3 c = 0.25 * (
        tex0.Sample(smp, i.uv + float2(-d.x, -d.y)).rgb +
        tex0.Sample(smp, i.uv + float2( d.x, -d.y)).rgb +
        tex0.Sample(smp, i.uv + float2(-d.x,  d.y)).rgb +
        tex0.Sample(smp, i.uv + float2( d.x,  d.y)).rgb);
    float lum = dot(c, float3(0.2126, 0.7152, 0.0722));
    float thresh = pc.p0.z;
    float knee = pc.p0.w;
    float soft = clamp(lum - thresh + knee, 0.0, 2.0 * knee);
    soft = (soft * soft) / max(4.0 * knee, 1e-4);
    float contrib = max(soft, lum - thresh) / max(lum, 1e-4);
    return float4(min(c * saturate(contrib), 6.0), 1.0);
}
float4 ps_bloom_blur(VO i) : SV_Target {
    static const float w[5] = { 0.227027, 0.1945946, 0.1216216, 0.054054, 0.016216 };
    float2 step_uv = pc.p0.xy;
    float3 sum = tex0.Sample(smp, i.uv).rgb * w[0];
    for (int k = 1; k < 5; k++) {
        float2 off = step_uv * float(k);
        sum += (tex0.Sample(smp, i.uv + off).rgb + tex0.Sample(smp, i.uv - off).rgb) * w[k];
    }
    return float4(sum, 1.0);
}
float4 ps_tonemap(VO i) : SV_Target {
    float3 hdr = tex0.Sample(smp, i.uv).rgb;
    float3 bloom = tex2.Sample(smp, i.uv).rgb;
    float3 col = (hdr + bloom * pc.p0.y) * pc.p0.x;
    col = aces(col);
    float lum = dot(col, float3(0.2126, 0.7152, 0.0722));
    col = saturate(lerp(lum.xxx, col, pc.p0.z));
    return float4(pow(col, 1.0 / 2.2), 1.0);
}
