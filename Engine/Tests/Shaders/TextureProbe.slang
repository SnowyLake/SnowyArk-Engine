[[vk::binding(1, 0)]] Sampler2D<float4> _Texture;

struct VertexInput
{
    [[vk::location(0)]] float2 position;
    [[vk::location(1)]] float3 color;
    [[vk::location(2)]] float2 uv;
};

struct VertexOutput
{
    float4 sv_position : SV_Position;
    [[vk::location(0)]] float3 color;
    [[vk::location(1)]] float2 uv;
};

[shader("vertex")]
VertexOutput MainVertex(VertexInput input)
{
    VertexOutput output;
    output.sv_position = float4(input.position, 0.0, 1.0);
    output.color = input.color;
    output.uv = input.uv;
    return output;
}

[shader("fragment")]
float4 MainFragment(VertexOutput input) : SV_Target
{
    return _Texture.Sample(input.uv) * float4(input.color, 1.0);
}
