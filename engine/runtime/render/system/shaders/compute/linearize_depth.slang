import "../common/consts";
import "../common/material";
import "../common/scene";

// Set 2, Binding 0: Storage Images
[[vk::binding(0, 2)]] RWTexture2D<float> bindless_storage_float[];

struct LinearizeDepthPushConstants {
    uint64_t scene_constants_address;
    uint32_t src_texture_index;
    uint32_t dst_storage_index;

    uint32_t src_width;
    uint32_t src_height;
    uint32_t dst_width;
    uint32_t dst_height;

    uint32_t mip_level;
    uint32_t _pad0;
    uint32_t _pad1;
    uint32_t _pad2;
};

[[vk::push_constant]]
ConstantBuffer<LinearizeDepthPushConstants> push_constants;

[shader("compute")]
[numthreads(8, 8, 1)]
void CSMain(uint3 dispatch_thread_id : SV_DispatchThreadID) {
    if (dispatch_thread_id.x >= push_constants.dst_width || dispatch_thread_id.y >= push_constants.dst_height) {
        return;
    }

    let src_tex = bindless_textures[push_constants.src_texture_index];
    let dst_storage = bindless_storage_float[push_constants.dst_storage_index];

    if (push_constants.mip_level == 0u) {
        let raw_depth = src_tex.Load(int3(int2(dispatch_thread_id.xy), 0)).r;
        if (raw_depth <= 1e-5f) {
            dst_storage[dispatch_thread_id.xy] = 0.0f;
            return;
        }

        let scene = (SceneGlobals*)push_constants.scene_constants_address;
        let uv = (float2(dispatch_thread_id.xy) + 0.5f) /
                 float2(float(push_constants.dst_width), float(push_constants.dst_height));
        let ndc = float4(uv * 2.0f - 1.0f, raw_depth, 1.0f);
        let view_pos = mul(scene.camera.inv_projection, ndc);
        let linear_depth = max(-view_pos.z / max(abs(view_pos.w), 1e-6f), 0.0f);
        dst_storage[dispatch_thread_id.xy] = linear_depth;
    } else {
        let base_coord = int2(dispatch_thread_id.xy) * 2;
        let max_coord = int2(int(push_constants.src_width) - 1, int(push_constants.src_height) - 1);

        let coord00 = min(base_coord + int2(0, 0), max_coord);
        let coord10 = min(base_coord + int2(1, 0), max_coord);
        let coord01 = min(base_coord + int2(0, 1), max_coord);
        let coord11 = min(base_coord + int2(1, 1), max_coord);

        let depth00 = src_tex.Load(int3(coord00, 0)).r;
        let depth10 = src_tex.Load(int3(coord10, 0)).r;
        let depth01 = src_tex.Load(int3(coord01, 0)).r;
        let depth11 = src_tex.Load(int3(coord11, 0)).r;

        // Smooth depth-weighted bilateral average relative to the closest valid tap
        // preserves silhouette edges without discontinuous average-to-min snapping.
        var closest = 0.0f;
        var valid_count = 0.0f;

        if (depth00 > 0.0f) {
            closest = depth00;
            valid_count += 1.0f;
        }
        if (depth10 > 0.0f) {
            closest = select(valid_count > 0.0f, min(closest, depth10), depth10);
            valid_count += 1.0f;
        }
        if (depth01 > 0.0f) {
            closest = select(valid_count > 0.0f, min(closest, depth01), depth01);
            valid_count += 1.0f;
        }
        if (depth11 > 0.0f) {
            closest = select(valid_count > 0.0f, min(closest, depth11), depth11);
            valid_count += 1.0f;
        }

        if (valid_count <= 0.0f) {
            dst_storage[dispatch_thread_id.xy] = 0.0f;
        } else {
            let inv_sigma = 1.0f / max(closest * 0.04f, 1e-4f);
            var weighted_sum = 0.0f;
            var weight_sum = 0.0f;

            if (depth00 > 0.0f) {
                let weight = exp(-max(depth00 - closest, 0.0f) * inv_sigma);
                weighted_sum += depth00 * weight;
                weight_sum += weight;
            }
            if (depth10 > 0.0f) {
                let weight = exp(-max(depth10 - closest, 0.0f) * inv_sigma);
                weighted_sum += depth10 * weight;
                weight_sum += weight;
            }
            if (depth01 > 0.0f) {
                let weight = exp(-max(depth01 - closest, 0.0f) * inv_sigma);
                weighted_sum += depth01 * weight;
                weight_sum += weight;
            }
            if (depth11 > 0.0f) {
                let weight = exp(-max(depth11 - closest, 0.0f) * inv_sigma);
                weighted_sum += depth11 * weight;
                weight_sum += weight;
            }

            dst_storage[dispatch_thread_id.xy] = weighted_sum / max(weight_sum, 1e-6f);
        }
    }
}
