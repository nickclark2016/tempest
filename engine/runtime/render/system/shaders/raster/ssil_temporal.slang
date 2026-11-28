import "../common/camera";
import "../common/fsquad";
import "../common/material";
import "../common/scene";

struct SsilTemporalPushConstants {
    uint64_t scene_constants_address;
    uint32_t current_ssil_texture;
    uint32_t history_ssil_texture;
    uint32_t linear_depth_texture;
    uint32_t prev_linear_depth_texture;
    uint32_t point_clamp_sampler_index;
    uint32_t linear_clamp_sampler_index;
    float blend_alpha;
    float disocclusion_depth_tolerance;
    float depth_mip_level;
    uint32_t _pad0;
    float2 inv_target_size;
    float2 _pad1;
};

[[vk::push_constant]]
SsilTemporalPushConstants pc;

struct VSOutput {
    float4 position : SV_Position;
    float2 uv       : TEXCOORD0;
};

[shader("vertex")]
VSOutput VSMain(uint id : SV_VertexID) {
    let vtx = generate_quad_vertex(id);
    return VSOutput(vtx.position, vtx.uv);
}

[shader("fragment")]
float4 FSMain(VSOutput input) : SV_Target0 {
    let scene = (SceneGlobals*)pc.scene_constants_address;
    let point_clamp_sampler = bindless_samplers[pc.point_clamp_sampler_index];
    let linear_clamp_sampler = bindless_samplers[pc.linear_clamp_sampler_index];

    let linear_depth_tex = bindless_textures[pc.linear_depth_texture];
    let center_depth = linear_depth_tex.SampleLevel(point_clamp_sampler, input.uv, pc.depth_mip_level).r;
    if (center_depth <= 0.0f) {
        return float4(0.0f, 0.0f, 0.0f, 1.0f);
    }

    let current_tex = bindless_textures[pc.current_ssil_texture];
    let current = current_tex.SampleLevel(point_clamp_sampler, input.uv, 0.0f);

    let history_valid = ((scene.indirect_lighting_flags & 1u) != 0u) &&
                        (pc.history_ssil_texture != ~0u) && (pc.prev_linear_depth_texture != ~0u);
    if (!history_valid) {
        return current;
    }

    // Reconstruct world-space position from linear view-space depth and reproject into previous frame
    let xy = input.uv * 2.0f - 1.0f;
    let view_pos = float3(
        xy.x * center_depth * scene.camera.inv_projection[0][0],
        xy.y * center_depth * scene.camera.inv_projection[1][1],
        -center_depth);
    let world_pos = mul(scene.camera.inv_view, float4(view_pos, 1.0f)).xyz;
    let prev_clip = mul(scene.camera.prev_view_proj, float4(world_pos, 1.0f));
    if (prev_clip.w <= 0.0f) {
        return current;
    }

    let prev_uv = (prev_clip.xy / prev_clip.w) * 0.5f + 0.5f;
    if (any(prev_uv < 0.0f || prev_uv > 1.0f)) {
        return current;
    }

    let prev_linear_depth_tex = bindless_textures[pc.prev_linear_depth_texture];
    let prev_depth = prev_linear_depth_tex.SampleLevel(point_clamp_sampler, prev_uv, pc.depth_mip_level).r;
    let rel_depth_diff = abs(prev_depth - prev_clip.w) / max(prev_clip.w, 1e-4f);
    let tol = max(pc.disocclusion_depth_tolerance, 1e-3f);
    let history_weight = select(
        prev_depth > 0.0f,
        1.0f - smoothstep(tol * 0.5f, tol * 1.5f, rel_depth_diff),
        0.0f);
    if (history_weight <= 1e-4f) {
        return current;
    }

    // 3x3 variance-guided neighborhood clamping on the spatially blurred current frame
    var m1 = current;
    var m2 = current * current;
    [unroll]
    for (var dy = -1; dy <= 1; ++dy) {
        [unroll]
        for (var dx = -1; dx <= 1; ++dx) {
            if (dx == 0 && dy == 0) {
                continue;
            }
            let sample_uv = input.uv + float2(float(dx), float(dy)) * pc.inv_target_size;
            let tap = current_tex.SampleLevel(point_clamp_sampler, sample_uv, 0.0f);
            m1 += tap;
            m2 += tap * tap;
        }
    }

    let mean = m1 * (1.0f / 9.0f);
    let stddev = sqrt(max(m2 * (1.0f / 9.0f) - mean * mean, float4(0.0f)));
    let clamp_min = mean - 1.5f * stddev;
    let clamp_max = mean + 1.5f * stddev;

    let history_tex = bindless_textures[pc.history_ssil_texture];
    var history = history_tex.SampleLevel(linear_clamp_sampler, prev_uv, 0.0f);
    history = clamp(history, clamp_min, clamp_max);

    let effective_alpha = lerp(1.0f, pc.blend_alpha, history_weight);
    return lerp(history, current, effective_alpha);
}
