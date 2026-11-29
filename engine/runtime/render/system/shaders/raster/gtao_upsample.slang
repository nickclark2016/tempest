import "../common/fsquad";
import "../common/material";

struct GTAOUpsamplePushConstants {
    uint32_t low_res_texture;
    uint32_t linear_depth_texture;
    uint32_t point_clamp_sampler_index;
    float depth_discontinuity_threshold;
    float2 low_res_size;
    float2 inv_low_res_size;
    float2 full_res_size;
    float2 inv_full_res_size;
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

float2 align_uv_to_full_texel_center(float2 uv, float2 full_size, float2 inv_full_size) {
    let texel = clamp(floor(uv * full_size), float2(0.0f, 0.0f), max(full_size - 1.0f, float2(0.0f, 0.0f)));
    return (texel + 0.5f) * inv_full_size;
}

float select_min_slope(float center_depth, float depth_pos, float depth_neg, float2 uv_pos, float2 uv_neg) {
    let valid_pos = all(uv_pos >= 0.0f && uv_pos <= 1.0f) && (depth_pos > 0.0f);
    let valid_neg = all(uv_neg >= 0.0f && uv_neg <= 1.0f) && (depth_neg > 0.0f);
    static const float sentinel = 1e20f;
    let dz_fwd = select(valid_pos, depth_pos - center_depth, sentinel);
    let dz_bwd = select(valid_neg, center_depth - depth_neg, sentinel);
    let min_dz = select(abs(dz_fwd) < abs(dz_bwd), dz_fwd, dz_bwd);
    return select(valid_pos || valid_neg, min_dz, 0.0f);
}

[shader("fragment")]
FragmentOutput FSMain(VSOutput input) {
    let point_clamp_sampler = bindless_samplers[gtao_upsample_push_constants.point_clamp_sampler_index];
    let low_res_texture = bindless_textures[gtao_upsample_push_constants.low_res_texture];
    let linear_depth_texture = bindless_textures[gtao_upsample_push_constants.linear_depth_texture];

    let full_size = gtao_upsample_push_constants.full_res_size;
    let inv_full_size = gtao_upsample_push_constants.inv_full_res_size;
    let center_depth_uv = align_uv_to_full_texel_center(input.uv, full_size, inv_full_size);
    let center_depth = linear_depth_texture.SampleLevel(point_clamp_sampler, center_depth_uv, 0.0f).r;
    if (center_depth <= 0.0f) {
        return FragmentOutput(float4(0.0f, 0.0f, 0.0f, 1.0f));
    }

    let uv_r = center_depth_uv + float2(inv_full_size.x, 0.0f);
    let uv_l = center_depth_uv - float2(inv_full_size.x, 0.0f);
    let uv_d = center_depth_uv + float2(0.0f, inv_full_size.y);
    let uv_u = center_depth_uv - float2(0.0f, inv_full_size.y);

    let depth_r = linear_depth_texture.SampleLevel(point_clamp_sampler, uv_r, 0.0f).r;
    let depth_l = linear_depth_texture.SampleLevel(point_clamp_sampler, uv_l, 0.0f).r;
    let depth_d = linear_depth_texture.SampleLevel(point_clamp_sampler, uv_d, 0.0f).r;
    let depth_u = linear_depth_texture.SampleLevel(point_clamp_sampler, uv_u, 0.0f).r;

    let dz_dx = select_min_slope(center_depth, depth_r, depth_l, uv_r, uv_l);
    let dz_dy = select_min_slope(center_depth, depth_d, depth_u, uv_d, uv_u);

    let low_coord = input.uv * gtao_upsample_push_constants.low_res_size - 0.5f;
    let base_coord = floor(low_coord);
    let frac_coord = low_coord - base_coord;

    let inv_low = gtao_upsample_push_constants.inv_low_res_size;
    let uv00 = (base_coord + float2(0.5f, 0.5f)) * inv_low;
    let uv10 = (base_coord + float2(1.5f, 0.5f)) * inv_low;
    let uv01 = (base_coord + float2(0.5f, 1.5f)) * inv_low;
    let uv11 = (base_coord + float2(1.5f, 1.5f)) * inv_low;

    let depth_uv00 = align_uv_to_full_texel_center(uv00, full_size, inv_full_size);
    let depth_uv10 = align_uv_to_full_texel_center(uv10, full_size, inv_full_size);
    let depth_uv01 = align_uv_to_full_texel_center(uv01, full_size, inv_full_size);
    let depth_uv11 = align_uv_to_full_texel_center(uv11, full_size, inv_full_size);

    let d00 = linear_depth_texture.SampleLevel(point_clamp_sampler, depth_uv00, 0.0f).r;
    let d10 = linear_depth_texture.SampleLevel(point_clamp_sampler, depth_uv10, 0.0f).r;
    let d01 = linear_depth_texture.SampleLevel(point_clamp_sampler, depth_uv01, 0.0f).r;
    let d11 = linear_depth_texture.SampleLevel(point_clamp_sampler, depth_uv11, 0.0f).r;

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

    let delta_px00 = (depth_uv00 - center_depth_uv) * full_size;
    let delta_px10 = (depth_uv10 - center_depth_uv) * full_size;
    let delta_px01 = (depth_uv01 - center_depth_uv) * full_size;
    let delta_px11 = (depth_uv11 - center_depth_uv) * full_size;

    let expected00 = center_depth + dz_dx * delta_px00.x + dz_dy * delta_px00.y;
    let expected10 = center_depth + dz_dx * delta_px10.x + dz_dy * delta_px10.y;
    let expected01 = center_depth + dz_dx * delta_px01.x + dz_dy * delta_px01.y;
    let expected11 = center_depth + dz_dx * delta_px11.x + dz_dy * delta_px11.y;

    let diff00 = abs(d00 - expected00);
    let diff10 = abs(d10 - expected10);
    let diff01 = abs(d01 - expected01);
    let diff11 = abs(d11 - expected11);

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
