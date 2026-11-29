import "consts";
import "fsquad";
import "material";
import "scene";

public struct GTAOPushConstants {
    public uint64_t scene_constants_address;
    public uint32_t linear_depth_texture_index;
    public uint32_t point_clamp_sampler_index;

    public uint32_t slice_count;
    public uint32_t steps_per_slice;

    public float radius;
    public float thickness;
    public float power;

    public float max_depth_mip;
    public float target_width;
    public float target_height;

    public uint32_t prev_hdr_texture_index;
    public uint32_t prev_linear_depth_texture_index;
    public uint32_t linear_clamp_sampler_index;
    public float max_hdr_mip;

    public float indirect_intensity;
    public float max_luminance;
    public float edge_fade_margin;
    public float disocclusion_depth_tolerance;

    public uint32_t frame_index;
    public float depth_mip_level;
    public uint32_t _pad1;
    public uint32_t _pad2;
};

public struct GTAOVSOutput {
    public float4 position : SV_Position;
    public float2 uv       : TEXCOORD0;
};

public GTAOVSOutput gtao_vs_main(uint id) {
    let vtx = generate_quad_vertex(id);
    return GTAOVSOutput(vtx.position, vtx.uv);
}

float retrieve_linear_depth(float2 uv, Texture2D linear_depth_texture, SamplerState depth_sampler, float mip_level) {
    return linear_depth_texture.SampleLevel(depth_sampler, uv, mip_level).r;
}

struct UnprojectParams {
    float inv_p00;
    float inv_p11;
};

float3 reconstruct_view_position(float2 uv, float linear_depth, UnprojectParams params) {
    let xy = uv * 2.0f - 1.0f;
    return float3(xy.x * linear_depth * params.inv_p00, xy.y * linear_depth * params.inv_p11, -linear_depth);
}

float2 align_uv_to_texel_center(float2 uv, float2 tex_size, float2 inv_tex_size) {
    let texel = clamp(floor(uv * tex_size), float2(0.0f, 0.0f), max(tex_size - 1.0f, float2(0.0f, 0.0f)));
    return (texel + 0.5f) * inv_tex_size;
}

float compute_inverse_depth_linearity_error(float inv_c, float z1, float z2, float2 uv1, float2 uv2) {
    if (z1 <= 0.0f || any(uv1 < 0.0f || uv1 > 1.0f)) {
        return 1e20f;
    }
    let inv1 = 1.0f / max(z1, 1e-5f);
    let first_err = abs(inv1 - inv_c);
    if (z2 > 0.0f && all(uv2 >= 0.0f && uv2 <= 1.0f)) {
        let inv2 = 1.0f / max(z2, 1e-5f);
        let second_err = abs((2.0f * inv1 - inv2) - inv_c);
        return min(second_err, first_err);
    }
    return first_err;
}

// TODO: Use normal from G-buffer if available for more accurate reconstruction
// This should allow for GTAO to respect shading normals instead of just geometric normals
float3 reconstruct_view_normal(float2 uv, float center_depth, UnprojectParams params, Texture2D linear_depth_tex, SamplerState point_sampler, float2 step_uv, float mip_level) {
    let uv_l = uv - float2(step_uv.x, 0.0f);
    let uv_r = uv + float2(step_uv.x, 0.0f);
    let uv_u = uv - float2(0.0f, step_uv.y);
    let uv_d = uv + float2(0.0f, step_uv.y);
    let uv_ll = uv - float2(step_uv.x * 2.0f, 0.0f);
    let uv_rr = uv + float2(step_uv.x * 2.0f, 0.0f);
    let uv_uu = uv - float2(0.0f, step_uv.y * 2.0f);
    let uv_dd = uv + float2(0.0f, step_uv.y * 2.0f);

    let z_l = retrieve_linear_depth(uv_l, linear_depth_tex, point_sampler, mip_level);
    let z_r = retrieve_linear_depth(uv_r, linear_depth_tex, point_sampler, mip_level);
    let z_u = retrieve_linear_depth(uv_u, linear_depth_tex, point_sampler, mip_level);
    let z_d = retrieve_linear_depth(uv_d, linear_depth_tex, point_sampler, mip_level);
    let z_ll = retrieve_linear_depth(uv_ll, linear_depth_tex, point_sampler, mip_level);
    let z_rr = retrieve_linear_depth(uv_rr, linear_depth_tex, point_sampler, mip_level);
    let z_uu = retrieve_linear_depth(uv_uu, linear_depth_tex, point_sampler, mip_level);
    let z_dd = retrieve_linear_depth(uv_dd, linear_depth_tex, point_sampler, mip_level);

    let p_c = reconstruct_view_position(uv, center_depth, params);
    let p_l = reconstruct_view_position(uv_l, z_l, params);
    let p_r = reconstruct_view_position(uv_r, z_r, params);
    let p_u = reconstruct_view_position(uv_u, z_u, params);
    let p_d = reconstruct_view_position(uv_d, z_d, params);

    // 5-tap second-difference linearity selector in inverse-depth (1/z) space prevents
    // steep receding surfaces from choosing a smaller first-order step across silhouette gaps.
    let inv_c = 1.0f / max(center_depth, 1e-5f);
    let err_r = compute_inverse_depth_linearity_error(inv_c, z_r, z_rr, uv_r, uv_rr);
    let err_l = compute_inverse_depth_linearity_error(inv_c, z_l, z_ll, uv_l, uv_ll);
    let err_d = compute_inverse_depth_linearity_error(inv_c, z_d, z_dd, uv_d, uv_dd);
    let err_u = compute_inverse_depth_linearity_error(inv_c, z_u, z_uu, uv_u, uv_uu);

    let dp_dx = (err_r < err_l) ? (p_r - p_c) : (p_c - p_l);
    let dp_dy = (err_d < err_u) ? (p_d - p_c) : (p_c - p_u);
    let len_dx_sq = dot(dp_dx, dp_dx);
    let len_dy_sq = dot(dp_dy, dp_dy);
    if (len_dx_sq < 1e-12f || len_dy_sq < 1e-12f) {
        return float3(0.0f, 0.0f, 1.0f);
    }
    let dir_x = dp_dx * rsqrt(len_dx_sq);
    let dir_y = dp_dy * rsqrt(len_dy_sq);
    let normal = cross(dir_y, dir_x);
    let len_sq = dot(normal, normal);
    return select(len_sq < 1e-8f, float3(0.0f, 0.0f, 1.0f), normal * rsqrt(max(len_sq, 1e-8f)));
}

uint hilbert_index(uint pos_x, uint pos_y) {
    var index = 0u;
    var x = pos_x;
    var y = pos_y;
    for (var cur_level = 32u; cur_level > 0u; cur_level >>= 1u) {
        let region_x = select((x & cur_level) > 0u, 1u, 0u);
        let region_y = select((y & cur_level) > 0u, 1u, 0u);
        index += cur_level * cur_level * ((3u * region_x) ^ region_y);
        if (region_y == 0u) {
            if (region_x == 1u) {
                x = 63u - x;
                y = 63u - y;
            }
            let temp = x;
            x = y;
            y = temp;
        }
    }
    return index;
}

uint32_t compute_sample_bitmask<let N : uint32_t>(float min_horizon, float max_horizon, float dither) {
    // Validate horizons
    if (min_horizon >= max_horizon || min_horizon >= 1.0f || max_horizon <= 0.0f) {
        return 0u;
    }

    // Clamp to prevent out-of-bounds bit indices
    let start_bit = min(uint(max(min_horizon * float(N) + dither, 0.0f)), N);
    let end_bit = min(uint(max(max_horizon * float(N) + dither, 0.0f)), N);

    if (end_bit <= start_bit) {
        return 0u;
    }

    let span = end_bit - start_bit;
    let span_mask = select(span >= 32, 0xFFFFFFFFu, (1u << min(span, 31u)) - 1u);
    return span_mask << start_bit;
}

void march_slice_direction<let SSIL_ENABLED : bool>(
        float3 view_position,
        float3 view_normal,
        float3 view_direction,
        float3 slice_tangent,
        float normal_angle,
        float2 full_res_size,
        float2 target_size,
        float2 inv_target_size,
        float max_depth_mip,
        float2 uv,
        float2 uv_direction,
        float sampling_direction,
        float step_offset,
        float sector_dither,
        uint32_t step_count,
        float thickness,
        float radius,
        UnprojectParams unproject_params,
        Texture2D linear_depth_texture,
        SamplerState depth_sampler,
        bool ssil_active,
        float4x4 inv_view,
        float4x4 prev_view_proj,
        Texture2D prev_hdr_texture,
        Texture2D prev_linear_depth_texture,
        SamplerState linear_clamp_sampler,
        float max_hdr_mip,
        float max_luminance,
        float edge_fade_margin,
        float disocclusion_depth_tolerance,
        inout uint visibility_mask,
        inout float3 slice_indirect) {
    let min_step_scale = length(inv_target_size) / max(length(uv_direction), 1e-6f);
    if (min_step_scale > 1.0f) {
        return;
    }

    let inv_step_count = 1.0f / (float(step_count) + 0.1f);
    let inv_sector_count = rcp(32.0f);
    let dir_px_len = length(uv_direction * full_res_size);
    var prev_step_scale = 0.0f;
    for (var step = 0u; step < step_count; ++step) {
        let t = (float(step) + step_offset + 0.1f) * inv_step_count;
        let step_scale = lerp(min_step_scale, 1.0f, t * t);
        let step_footprint_px = max((step_scale - prev_step_scale) * dir_px_len, 1.0f);
        prev_step_scale = step_scale;

        let sample_uv = uv + uv_direction * (step_scale * sampling_direction);
        
        if (any(sample_uv < 0.0f || sample_uv > 1.0f)) {
            break; // This will never go back into the valid UV range
        }

        let mip = clamp(floor(log2(max(step_footprint_px, 1.0f)) - 3.0f), 0.0f, max_depth_mip);
        let inv_full_res_size = 1.0f / max(full_res_size, float2(1.0f, 1.0f));
        let sample_uv_eval = select(mip <= 0.5f, align_uv_to_texel_center(sample_uv, full_res_size, inv_full_res_size), sample_uv);
        let sample_depth = retrieve_linear_depth(sample_uv_eval, linear_depth_texture, depth_sampler, mip);
        
        // Skybox sentinel (0.0) written by LinearDepthMipPass
        if (sample_depth <= 0.0f) {
            continue;
        }
        let sample_view_position = reconstruct_view_position(sample_uv_eval, sample_depth, unproject_params);
        let delta_front = sample_view_position - view_position;
        let dist_sq = dot(delta_front, delta_front);

        // Smooth tangent-plane fade suppresses self-hits without discrete mip-step cutoffs.
        let plane_bias = (1e-3f + 2e-4f * mip) * max(-view_position.z, 0.1f);
        let height_above_plane = dot(delta_front, view_normal);
        if (dist_sq <= 1e-6f || dist_sq > radius * radius || height_above_plane <= 0.0f) {
            continue;
        }
        let plane_fade = saturate(height_above_plane / max(plane_bias * 4.0f, 1e-5f));

        let dist_ratio_sq = dist_sq / (radius * radius);
        let falloff = saturate(1.0f - dist_ratio_sq);
        let effective_thickness = thickness * falloff;

        // Compute the position of the sample point relative to the back of the slice
        let delta_back = delta_front - view_direction * effective_thickness;

        let front_t = dot(delta_front, slice_tangent);
        let front_v = dot(delta_front, view_direction);
        let back_v = dot(delta_back, view_direction);

        let side = select(front_t >= 0.0f, 1.0f, -1.0f);
        let abs_t = abs(front_t);
        let theta_front = side * atan2(abs_t, front_v);
        let theta_back = side * atan2(abs_t, back_v);

        let psi_front_raw = clamp(theta_front - normal_angle, -PI * 0.5f, PI * 0.5f);
        let psi_back = clamp(theta_back - normal_angle, -PI * 0.5f, PI * 0.5f);
        let horizon_falloff = falloff * plane_fade;
        let psi_front = lerp(psi_back, psi_front_raw, horizon_falloff);
        let horizons = sin(float2(psi_front, psi_back)) * 0.5f + 0.5f;

        let clamped_horizons = clamp(horizons, 0.0f, 1.0f);

        let min_h = min(clamped_horizons.x, clamped_horizons.y);
        let max_h = max(clamped_horizons.x, clamped_horizons.y);

        let sample_bitmask = compute_sample_bitmask<32>(min_h, max_h, sector_dither);
        let new_bits = sample_bitmask & ~visibility_mask;
        visibility_mask |= sample_bitmask;

        if (SSIL_ENABLED && ssil_active && new_bits != 0u) {
            let sample_world_pos = mul(inv_view, float4(sample_view_position, 1.0f)).xyz;
            let prev_clip = mul(prev_view_proj, float4(sample_world_pos, 1.0f));
            if (prev_clip.w > 0.0f) {
                let prev_uv = (prev_clip.xy / prev_clip.w) * 0.5f + 0.5f;
                if (all(prev_uv >= 0.0f && prev_uv <= 1.0f)) {
                    let prev_depth = prev_linear_depth_texture.SampleLevel(depth_sampler, prev_uv, 0.0f).r;
                    let rel_depth_diff = abs(prev_depth - prev_clip.w) / max(prev_clip.w, 1e-4f);
                    let disocc_weight = (prev_depth > 0.0f)
                        ? (1.0f - smoothstep(disocclusion_depth_tolerance * 0.5f,
                                             disocclusion_depth_tolerance * 1.5f,
                                             rel_depth_diff))
                        : 0.0f;
                    if (disocc_weight > 0.0f) {
                        // Cap HDR mip to avoid coarse mip bleeding from sunlit surfaces across shadow edges
                        let hdr_mip = clamp(log2(max(step_footprint_px, 1.0f)), 0.0f, min(max_hdr_mip, 2.0f));
                        var radiance = prev_hdr_texture.SampleLevel(linear_clamp_sampler, prev_uv, hdr_mip).rgb;

                        // Smooth soft-knee luminance compression to suppress firefly spikes without threshold popping
                        // Values derived from ITU-R BT.709/sRGB primaries
                        let lum = dot(radiance, float3(0.2126f, 0.7152f, 0.0722f));
                        let knee = 0.5f * max_luminance;
                        if (lum > knee && lum > 1e-5f) {
                            let excess = lum - knee;
                            let headroom = max(max_luminance - knee, 1e-4f);
                            let compressed_lum = knee + headroom * (excess / (excess + headroom));
                            radiance *= (compressed_lum / lum);
                        }

                        // Smooth screen-edge fade to avoid hard clipping at frustum boundaries
                        let edge_dist = min(min(prev_uv.x, 1.0f - prev_uv.x), min(prev_uv.y, 1.0f - prev_uv.y));
                        let edge_fade = smoothstep(0.0f, max(edge_fade_margin, 1e-4f), edge_dist);
                        radiance *= edge_fade * disocc_weight;

                        // Horizon mapping already weights by receiver cosine; weight by newly covered sectors only.
                        slice_indirect += radiance * (float(countbits(new_bits)) * inv_sector_count);
                    }
                }
            }
        }
    }
}

public float4 gtao_fs_main<let SSIL_ENABLED : bool>(GTAOVSOutput vs_out, GTAOPushConstants pc) {
    let scene = (SceneGlobals*)pc.scene_constants_address;
    let point_clamp_sampler = bindless_samplers[pc.point_clamp_sampler_index];
    let linear_depth_texture = bindless_textures[pc.linear_depth_texture_index];
    let target_size = float2(pc.target_width, pc.target_height);
    let inv_target_size = 1.0f / max(target_size, float2(1.0f, 1.0f));
    let receiver_uv = align_uv_to_texel_center(vs_out.uv, scene.screen_size, scene.inv_screen_size);
    let linear_depth = retrieve_linear_depth(receiver_uv, linear_depth_texture, point_clamp_sampler, 0.0f);

    // Skybox sentinel (0.0) written by LinearDepthMipPass
    if (linear_depth <= 0.0f) {
        if (SSIL_ENABLED) {
            return float4(0.0f, 0.0f, 0.0f, 1.0f);
        } else {
            return float4(1.0f, 0.0f, 0.0f, 0.0f);
        }
    }

    let unproject_params = UnprojectParams(
        scene.camera.inv_projection[0][0],
        scene.camera.inv_projection[1][1]
    );

    let view_position = reconstruct_view_position(receiver_uv, linear_depth, unproject_params);
    let view_normal = reconstruct_view_normal(receiver_uv, linear_depth, unproject_params, linear_depth_texture, point_clamp_sampler, scene.inv_screen_size, 0.0f);
    let view_direction = normalize(-view_position);

    let pixel_pos = floor(vs_out.position.xy);
    let h_idx = hilbert_index(uint(pixel_pos.x) & 63u, uint(pixel_pos.y) & 63u);
    let spatial_angle = frac(float(h_idx) * 0.8191725134f);
    let spatial_step = frac(float(h_idx) * 0.6710436067f);
    let spatial_sector = frac(float(h_idx) * 0.5497004779f);

    let frame_phase = float(pc.frame_index & 63u);
    let noise_angle = select(SSIL_ENABLED, frac(spatial_angle + frame_phase * 0.61803399f), spatial_angle);
    let noise_step = select(SSIL_ENABLED, frac(spatial_step + frame_phase * 0.75487766f), spatial_step);
    let noise_sector = select(SSIL_ENABLED, frac(spatial_sector + frame_phase * 0.56984029f), spatial_sector);
    let base_angle = noise_angle * PI;

    let proj_radius = (pc.radius / max(linear_depth, 0.1f)) * 0.5f;
    let raw_radius_uv = proj_radius * float2(scene.camera.projection[0][0], abs(scene.camera.projection[1][1]));
    let radius_clamp = min(1.0f, 0.35f / max(max(raw_radius_uv.x, raw_radius_uv.y), 1e-6f));
    let radius_uv = raw_radius_uv * radius_clamp;
    let slice_count = max(pc.slice_count, 1u); // Ensure there is at least one slice to sample
    let step_count = max(pc.steps_per_slice, 1u); // Ensure there is at least one step to sample in each slice
    
    var total_visibility = 0.0f;
    var total_indirect = float3(0.0f, 0.0f, 0.0f);
    var total_weight = 0.0f;

    let inv_slice_count = rcp(float(slice_count));
    let inv_sector_count = rcp(32.0f);

    let ssil_active = SSIL_ENABLED && ((scene.indirect_lighting_flags & 1u) != 0u) &&
                      (pc.prev_hdr_texture_index != ~0u) && (pc.prev_linear_depth_texture_index != ~0u);
    let safe_prev_hdr_idx = select(ssil_active, pc.prev_hdr_texture_index, pc.linear_depth_texture_index);
    let safe_prev_depth_idx = select(ssil_active, pc.prev_linear_depth_texture_index, pc.linear_depth_texture_index);
    let prev_hdr_texture = bindless_textures[safe_prev_hdr_idx];
    let prev_linear_depth_texture = bindless_textures[safe_prev_depth_idx];
    let linear_clamp_sampler = bindless_samplers[pc.linear_clamp_sampler_index];

    let sample_origin = view_position + view_normal * (1e-4f * linear_depth);
    for (var slice = 0u; slice < slice_count; ++slice) {
        let phi = base_angle + float(slice) * PI * inv_slice_count;
        let dir = float2(cos(phi), sin(phi));
        let dir_uv = float2(dir.x, -dir.y) * radius_uv; // Flip Y to account for screen space UV orientation

        let plane_normal = normalize(cross(float3(dir, 0.0f), view_direction));
        let slice_tangent = cross(view_direction, plane_normal);
        let proj_normal = view_normal - plane_normal * dot(view_normal, plane_normal);
        let proj_normal_len = length(proj_normal);
        if (proj_normal_len <= 1e-4f) {
            continue;
        }
        let n_proj = proj_normal / proj_normal_len;
        let normal_angle = atan2(dot(n_proj, slice_tangent), dot(n_proj, view_direction));

        var slice_bitfield = 0u;
        var slice_indirect = float3(0.0f, 0.0f, 0.0f);
        
        // March the slice in the positive direction along the slice normal
        march_slice_direction<SSIL_ENABLED>(sample_origin,
            view_normal,
            view_direction,
            slice_tangent,
            normal_angle,
            scene.screen_size,
            target_size,
            inv_target_size,
            pc.max_depth_mip,
            receiver_uv,
            dir_uv,
            1.0f,
            noise_step,
            noise_sector,
            step_count,
            pc.thickness,
            pc.radius,
            unproject_params,
            linear_depth_texture,
            point_clamp_sampler,
            ssil_active,
            scene.camera.inv_view,
            scene.camera.prev_view_proj,
            prev_hdr_texture,
            prev_linear_depth_texture,
            linear_clamp_sampler,
            pc.max_hdr_mip,
            pc.max_luminance,
            pc.edge_fade_margin,
            pc.disocclusion_depth_tolerance,
            slice_bitfield,
            slice_indirect);

        // March the slice in the negative direction along the slice normal
        march_slice_direction<SSIL_ENABLED>(sample_origin,
            view_normal,
            view_direction,
            slice_tangent,
            normal_angle,
            scene.screen_size,
            target_size,
            inv_target_size,
            pc.max_depth_mip,
            receiver_uv,
            dir_uv,
            -1.0f,
            frac(noise_step + 0.5f),
            frac(noise_sector + 0.5f),
            step_count,
            pc.thickness,
            pc.radius,
            unproject_params,
            linear_depth_texture,
            point_clamp_sampler,
            ssil_active,
            scene.camera.inv_view,
            scene.camera.prev_view_proj,
            prev_hdr_texture,
            prev_linear_depth_texture,
            linear_clamp_sampler,
            pc.max_hdr_mip,
            pc.max_luminance,
            pc.edge_fade_margin,
            pc.disocclusion_depth_tolerance,
            slice_bitfield,
            slice_indirect);
        
        let occluded_sectors = countbits(slice_bitfield);
        let slice_visibility = 1.0f - float(occluded_sectors) * inv_sector_count;
        total_visibility += slice_visibility * proj_normal_len;
        if (SSIL_ENABLED) {
            total_indirect += slice_indirect * proj_normal_len;
        }
        total_weight += proj_normal_len;
    }

    let average_visibility = select(total_weight > 1e-5f, clamp(total_visibility / total_weight, 0.0f, 1.0f), 1.0f);
    let power = select(pc.power > 0.0f, pc.power, 1.0f);
    let final_visibility = pow(average_visibility, power);
    if (SSIL_ENABLED) {
        let indirect_irradiance = select(total_weight > 1e-5f, total_indirect / total_weight, float3(0.0f, 0.0f, 0.0f));
        return float4(max(indirect_irradiance * pc.indirect_intensity, float3(0.0f, 0.0f, 0.0f)), final_visibility);
    } else {
        return float4(final_visibility, 0.0f, 0.0f, 0.0f);
    }
}
