import "fsquad";
import "material";

public struct GTAOBlurPushConstants {
    public uint32_t linear_depth_texture;
    public uint32_t gtao_blur_input_texture;
    public uint32_t point_clamp_sampler_index;
    public float depth_discontinuity_threshold;
    public float2 blur_direction;
    public float depth_mip_level;
    public uint32_t _pad0;
    public float2 full_res_size;
    public float2 inv_full_res_size;
};

public struct GTAOBlurVSOutput {
    public float4 position : SV_Position;
    public float2 uv       : TEXCOORD0;
};

public GTAOBlurVSOutput gtao_blur_vs_main(uint id) {
    let vtx = generate_quad_vertex(id);
    return GTAOBlurVSOutput(vtx.position, vtx.uv);
}

static const float gaussian_kernel_weights[5] = {
    0.204163f, // offset 0
    0.180174f, // offset 1
    0.123832f, // offset 2
    0.066282f, // offset 3
    0.027631f  // offset 4
};

float sample_aligned_depth(
        float2 uv,
        Texture2D linear_depth_texture,
        SamplerState point_clamp_sampler,
        float2 full_res_size,
        float2 inv_full_res_size) {
    let texel = clamp(floor(uv * full_res_size), float2(0.0f, 0.0f), max(full_res_size - 1.0f, float2(0.0f, 0.0f)));
    let aligned_uv = (texel + 0.5f) * inv_full_res_size;
    return linear_depth_texture.SampleLevel(point_clamp_sampler, aligned_uv, 0.0f).r;
}

void accumulate_tap_linear(
        float4 sample_val,
        float sample_depth,
        bool valid,
        float center_depth,
        float dz,
        float neg_inv_sigma_log2e,
        float step_offset,
        float spatial_weight,
        inout float4 total_val,
        inout float total_weight) {
    let expected_depth = center_depth + dz * step_offset;
    let delta_depth = abs(sample_depth - expected_depth);

    let depth_weight = exp2(delta_depth * neg_inv_sigma_log2e);
    let weight = select(valid, spatial_weight * depth_weight, 0.0f);

    total_val += weight * sample_val;
    total_weight += weight;
}

public float4 gtao_blur_fs_main<let SSIL_ENABLED : bool>(GTAOBlurVSOutput input, GTAOBlurPushConstants pc) {
    let point_clamp_sampler = bindless_samplers[pc.point_clamp_sampler_index];
    let linear_depth_texture = bindless_textures[pc.linear_depth_texture];

    let center_depth = sample_aligned_depth(input.uv, linear_depth_texture, point_clamp_sampler, pc.full_res_size, pc.inv_full_res_size);

    // Skybox sentinel (0.0) written by LinearDepthMipPass
    if (center_depth <= 0.0f) {
        if (SSIL_ENABLED) {
            return float4(0.0f, 0.0f, 0.0f, 1.0f);
        } else {
            return float4(1.0f, 0.0f, 0.0f, 0.0f);
        }
    }

    let input_ao_texture = bindless_textures[pc.gtao_blur_input_texture];
    let blur_dir = pc.blur_direction;

    let center_val = input_ao_texture.SampleLevel(point_clamp_sampler, input.uv, 0.0f);
    let uv_p1 = input.uv + blur_dir;
    let uv_m1 = input.uv - blur_dir;
    let depth_p1 = sample_aligned_depth(uv_p1, linear_depth_texture, point_clamp_sampler, pc.full_res_size, pc.inv_full_res_size);
    let depth_m1 = sample_aligned_depth(uv_m1, linear_depth_texture, point_clamp_sampler, pc.full_res_size, pc.inv_full_res_size);
    let val_p1 = input_ao_texture.SampleLevel(point_clamp_sampler, uv_p1, 0.0f);
    let val_m1 = input_ao_texture.SampleLevel(point_clamp_sampler, uv_m1, 0.0f);

    let in_bounds_p1 = all(uv_p1 >= 0.0f && uv_p1 <= 1.0f);
    let in_bounds_m1 = all(uv_m1 >= 0.0f && uv_m1 <= 1.0f);
    let valid_p1 = in_bounds_p1 && (depth_p1 > 0.0f);
    let valid_m1 = in_bounds_m1 && (depth_m1 > 0.0f);

    static const float sentinel = 1e20f;
    let dz_fwd = select(valid_p1, depth_p1 - center_depth, sentinel);
    let dz_bwd = select(valid_m1, center_depth - depth_m1, sentinel);
    let min_dz = select(abs(dz_fwd) < abs(dz_bwd), dz_fwd, dz_bwd);
    let dz = select(valid_p1 || valid_m1, min_dz, 0.0f);

    static const float log2e = 1.44269504f;
    let neg_inv_sigma_log2e = -log2e / max(pc.depth_discontinuity_threshold * center_depth, 1e-4f);

    var total_val = center_val * gaussian_kernel_weights[0];
    var total_weight = gaussian_kernel_weights[0];

    let w1 = gaussian_kernel_weights[1];
    accumulate_tap_linear(val_p1, depth_p1, valid_p1, center_depth, dz, neg_inv_sigma_log2e, 1.0f, w1, total_val, total_weight);
    accumulate_tap_linear(val_m1, depth_m1, valid_m1, center_depth, dz, neg_inv_sigma_log2e, -1.0f, w1, total_val, total_weight);

    // Accumulate taps on 2 to 4 radii
    [unroll]
    for (var r = 2; r <= 4; ++r) {
        let spatial_weight = gaussian_kernel_weights[r];
        let step_f = float(r);
        let offset = step_f * blur_dir;

        let uv_pos = input.uv + offset;
        let uv_neg = input.uv - offset;

        let d_pos = sample_aligned_depth(uv_pos, linear_depth_texture, point_clamp_sampler, pc.full_res_size, pc.inv_full_res_size);
        let d_neg = sample_aligned_depth(uv_neg, linear_depth_texture, point_clamp_sampler, pc.full_res_size, pc.inv_full_res_size);
        let val_pos = input_ao_texture.SampleLevel(point_clamp_sampler, uv_pos, 0.0f);
        let val_neg = input_ao_texture.SampleLevel(point_clamp_sampler, uv_neg, 0.0f);

        let valid_pos = all(uv_pos >= 0.0f && uv_pos <= 1.0f) && (d_pos > 0.0f);
        let valid_neg = all(uv_neg >= 0.0f && uv_neg <= 1.0f) && (d_neg > 0.0f);

        accumulate_tap_linear(val_pos, d_pos, valid_pos, center_depth, dz, neg_inv_sigma_log2e, +step_f, spatial_weight, total_val, total_weight);
        accumulate_tap_linear(val_neg, d_neg, valid_neg, center_depth, dz, neg_inv_sigma_log2e, -step_f, spatial_weight, total_val, total_weight);
    }

    return total_val / total_weight;
}
