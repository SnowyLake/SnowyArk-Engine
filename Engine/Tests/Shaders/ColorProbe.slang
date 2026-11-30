[[vk::binding(1, 0)]] Sampler2D<float4> _Texture;

struct ExpectedColor
{
    float4 value;
};

[[vk::binding(0, 0)]] ConstantBuffer<ExpectedColor> _Expected;

struct VertexOutput
{
    float4 sv_position : SV_Position;
    [[vk::location(0)]] float2 uv;
};

[shader("vertex")]
VertexOutput MainVertex(uint vertexId : SV_VulkanVertexID)
{
    VertexOutput output;
    output.uv = float2((vertexId << 1) & 2, vertexId & 2);
    output.sv_position = float4(output.uv * 2.0 - 1.0, 0.0, 1.0);
    return output;
}

[shader("fragment")]
float4 MainFragment(VertexOutput input) : SV_Target
{
    float4 color = _Texture.Sample(input.uv);
    // Negative expected alpha selects pixels that differ from the expected color.
    float4 expected = float4(_Expected.value.rgb, abs(_Expected.value.a));
    bool matches = all(abs(color - expected) <= 0.01);
    if (matches != (_Expected.value.a >= 0.0))
    {
        // WHY: An occlusion query counts the surviving samples so this color test needs no texture readback.
        discard;
    }
    return color;
}
