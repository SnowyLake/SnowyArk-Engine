[[vk::binding(0, 0)]] Texture2D<float4> _Texture;
[[vk::binding(0, 1)]] SamplerState _Sampler;

struct FragmentInput
{
    [[vk::location(0)]] float4 color;
    [[vk::location(1)]] float2 uv;
};

[shader("fragment")]
float4 main(FragmentInput input) : SV_Target
{
    // Decode ImGui's sRGB vertex colors before blending into the sRGB render target.
    const float3 low = input.color.rgb / 12.92;
    const float3 high = pow((input.color.rgb + 0.055) / 1.055, 2.4);
    const float3 linearColor = lerp(high, low, step(input.color.rgb, 0.04045));
    return float4(linearColor, input.color.a) * _Texture.Sample(_Sampler, input.uv);
}
