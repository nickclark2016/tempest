import "../common/consts";
import "../common/material";

// Set 2, Binding 0: Storage Images
[[vk::binding(0, 2)]] RWTexture2D<float4> bindless_storage_float4[];

struct DownsampleHdrPushConstants {
    uint32_t src_texture_index;
    uint32_t dst_storage_index;
    uint32_t depth_texture_index;
    uint32_t linear_clamp_sampler_index;

    uint32_t src_width;
    uint32_t src_height;
    uint32_t dst_width;
    uint32_t dst_height;

    uint32_t mip_level;
    float max_luminance;
    uint32_t _pad0;
    uint32_t _pad1;
};

[[vk::push_constant]]
ConstantBuffer<DownsampleHdrPushConstants> push_constants;

float3 clamp_radiance_and_mask_skybox(float3 radiance, float depth, float max_luminance) {
    if (depth <= 1e-5f) {
        return float3(0.0f);
    }

    let luma = dot(radiance, float3(0.2126f, 0.7152f, 0.0722f));
    if (max_luminance > 0.0f && luma > max_luminance) {
        return radiance * (max_luminance / max(luma, 1e-6f));
    }
    return radiance;
}

[shader("compute")]
[numthreads(8, 8, 1)]
void CSMain(uint3 dispatch_thread_id : SV_DispatchThreadID) {
    if (dispatch_thread_id.x >= push_constants.dst_width || dispatch_thread_id.y >= push_constants.dst_height) {
        return;
    }

    let src_tex = bindless_textures[push_constants.src_texture_index];
    let dst_storage = bindless_storage_float4[push_constants.dst_storage_index];

    if (push_constants.mip_level == 1u) {
        let depth_tex = bindless_textures[push_constants.depth_texture_index];
        let base_coord = int2(dispatch_thread_id.xy) * 2;
        let max_coord = int2(int(push_constants.src_width) - 1, int(push_constants.src_height) - 1);

        let c00 = min(base_coord + int2(0, 0), max_coord);
        let c10 = min(base_coord + int2(1, 0), max_coord);
        let c01 = min(base_coord + int2(0, 1), max_coord);
        let c11 = min(base_coord + int2(1, 1), max_coord);

        let r00 = clamp_radiance_and_mask_skybox(src_tex.Load(int3(c00, 0)).rgb, depth_tex.Load(int3(c00, 0)).r, push_constants.max_luminance);
        let r10 = clamp_radiance_and_mask_skybox(src_tex.Load(int3(c10, 0)).rgb, depth_tex.Load(int3(c10, 0)).r, push_constants.max_luminance);
        let r01 = clamp_radiance_and_mask_skybox(src_tex.Load(int3(c01, 0)).rgb, depth_tex.Load(int3(c01, 0)).r, push_constants.max_luminance);
        let r11 = clamp_radiance_and_mask_skybox(src_tex.Load(int3(c11, 0)).rgb, depth_tex.Load(int3(c11, 0)).r, push_constants.max_luminance);

        let avg = (r00 + r10 + r01 + r11) * 0.25f;
        dst_storage[dispatch_thread_id.xy] = float4(avg, 1.0f);
    } else {
        let linear_clamp = bindless_samplers[push_constants.linear_clamp_sampler_index];
        let uv = (float2(dispatch_thread_id.xy) + 0.5f) / float2(float(push_constants.dst_width), float(push_constants.dst_height));
        let avg = src_tex.SampleLevel(linear_clamp, uv, 0).rgb;
        dst_storage[dispatch_thread_id.xy] = float4(avg, 1.0f);
    }
}
