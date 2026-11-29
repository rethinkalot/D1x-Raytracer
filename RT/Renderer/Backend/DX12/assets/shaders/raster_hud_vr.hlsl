// Match raster_tri's layout/pixel shader, retaining clip W for perspective-correct UI.
struct VertexInput {
    float3 Position : POSITION;
    float2 TexCoord : TEXCOORD;
    float4 Color : COLOR;
    uint TextureIndex : TEXTURE_INDEX;
};
struct VertexShaderOutput {
    float4 Position : SV_POSITION;
    float2 TexCoord : TEXCOORD;
    float4 Color : COLOR;
    uint TextureIndex : TEXTURE_INDEX;
};
VertexShaderOutput VertexShaderEntry(VertexInput IN) {
    VertexShaderOutput OUT;
    OUT.Position=float4(IN.Position.xy,0,IN.Position.z);
    OUT.TexCoord=IN.TexCoord;
    OUT.Color=IN.Color;
    OUT.TextureIndex=IN.TextureIndex;
    return OUT;
}
