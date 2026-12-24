// Scaleform blends into a transparent target, so its color arrives multiplied by alpha.
Texture2D<float4> Premultiplied : register(t0);
RWTexture2D<unorm float4> Straight : register(u0);

[numthreads(8, 8, 1)]
void CS_Main(uint3 pixel : SV_DispatchThreadID)
{
	const float4 color = Premultiplied[pixel.xy];
	Straight[pixel.xy] = color.a > 0.0f ? float4(color.rgb / color.a, color.a) : 0.0f;
}
