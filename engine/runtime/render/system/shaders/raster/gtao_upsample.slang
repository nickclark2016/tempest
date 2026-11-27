import "../common/fsquad";
import "../common/material";

struct GTAOUpsamplePushConstants {
    uint32_t low_res_texture;
    uint32_t linear_depth_texture;
    uint32_t point_clamp_sampler_index;
    float depth_discontinuity_threshold;
    float2 low_res_size;
    float2 inv_low_res_size;
};

[[vk::push_constant]]
GTAOUpsamplePushConstants gtao_upsample_push_constants;

struct VSOutput {
    float4 position : SV_Position;
    float2 uv       : TEXCOORD0;
};

[shader("vertex")]
VSOutput VSMain(uint id : SV_VertexID) {
    let vtx = generate_quad_vertex(id);
    return VSOutput(vtx.position, vtx.uv);
}

struct FragmentOutput {
    float4 indirect_and_visibility : SV_Target0;
};

[shader("fragment")]
FragmentOutput FSMain(VSOutput input) {
    let point_clamp_sampler = bindless_samplers[gtao_upsample_push_constants.point_clamp_sampler_index];
    let low_res_texture = bindless_textures[gtao_upsample_push_constants.low_res_texture];
    let linear_depth_texture = bindless_textures[gtao_upsample_push_constants.linear_depth_texture];

    let center_depth = linear_depth_texture.SampleLevel(point_clamp_sampler, input.uv, 0.0f).r;
    if (center_depth <= 0.0f) {
        return FragmentOutput(float4(0.0f, 0.0f, 0.0f, 1.0f));
    }

    let low_coord = input.uv * gtao_upsample_push_constants.low_res_size - 0.5f;
    let base_coord = floor(low_coord);
    let frac_coord = low_coord - base_coord;

    let inv_low = gtao_upsample_push_constants.inv_low_res_size;
    let uv00 = (base_coord + float2(0.5f, 0.5f)) * inv_low;
    let uv10 = (base_coord + float2(1.5f, 0.5f)) * inv_low;
    let uv01 = (base_coord + float2(0.5f, 1.5f)) * inv_low;
    let uv11 = (base_coord + float2(1.5f, 1.5f)) * inv_low;

    let d00 = linear_depth_texture.SampleLevel(point_clamp_sampler, uv00, 1.0f).r;
    let d10 = linear_depth_texture.SampleLevel(point_clamp_sampler, uv10, 1.0f).r;
    let d01 = linear_depth_texture.SampleLevel(point_clamp_sampler, uv01, 1.0f).r;
    let d11 = linear_depth_texture.SampleLevel(point_clamp_sampler, uv11, 1.0f).r;

    let v00 = low_res_texture.SampleLevel(point_clamp_sampler, uv00, 0.0f);
    let v10 = low_res_texture.SampleLevel(point_clamp_sampler, uv10, 0.0f);
    let v01 = low_res_texture.SampleLevel(point_clamp_sampler, uv01, 0.0f);
    let v11 = low_res_texture.SampleLevel(point_clamp_sampler, uv11, 0.0f);

    let bw00 = (1.0f - frac_coord.x) * (1.0f - frac_coord.y);
    let bw10 = frac_coord.x * (1.0f - frac_coord.y);
    let bw01 = (1.0f - frac_coord.x) * frac_coord.y;
    let bw11 = frac_coord.x * frac_coord.y;

    let sigma = max(center_depth * max(gtao_upsample_push_constants.depth_discontinuity_threshold, 1e-4f), 1e-4f);
    let inv_sigma = 1.0f / sigma;

    let diff00 = abs(d00 - center_depth);
    let diff10 = abs(d10 - center_depth);
    let diff01 = abs(d01 - center_depth);
    let diff11 = abs(d11 - center_depth);

    let w00 = select(d00 > 0.0f, bw00 * exp(-diff00 * inv_sigma), 0.0f);
    let w10 = select(d10 > 0.0f, bw10 * exp(-diff10 * inv_sigma), 0.0f);
    let w01 = select(d01 > 0.0f, bw01 * exp(-diff01 * inv_sigma), 0.0f);
    let w11 = select(d11 > 0.0f, bw11 * exp(-diff11 * inv_sigma), 0.0f);

    let total_weight = w00 + w10 + w01 + w11;
    if (total_weight > 1e-5f) {
        let blended = (v00 * w00 + v10 * w10 + v01 * w01 + v11 * w11) / total_weight;
        return FragmentOutput(blended);
    }

    // Closest-depth fallback when all 4 bilateral weights underflow
    var best_diff = select(d00 > 0.0f, diff00, 1e20f);
    var best_val = v00;
    if (d10 > 0.0f && diff10 < best_diff) {
        best_diff = diff10;
        best_val = v10;
    }
    if (d01 > 0.0f && diff01 < best_diff) {
        best_diff = diff01;
        best_val = v01;
    }
    if (d11 > 0.0f && diff11 < best_diff) {
        best_val = v11;
    }
    return FragmentOutput(best_val);
}
