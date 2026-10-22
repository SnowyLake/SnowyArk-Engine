[[vk::binding(1, 0)]] Sampler2D<float4> _SceneColor;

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
    return _SceneColor.Sample(input.uv);
}
