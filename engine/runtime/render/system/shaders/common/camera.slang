// camera.slang

struct Camera {
    float4x4 projection;
    float4x4 inv_projection;
    float4x4 view;
    float4x4 inv_view;
    float4x4 prev_view_proj;
    float4 eye;
};
