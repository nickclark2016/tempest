import "../common/gtao_blur_common";

[[vk::push_constant]]
GTAOBlurPushConstants gtao_blur_push_constants;

[shader("vertex")]
GTAOBlurVSOutput VSMain(uint id : SV_VertexID) {
    return gtao_blur_vs_main(id);
}

[shader("fragment")]
float FSMain(GTAOBlurVSOutput input) : SV_Target0 {
    return gtao_blur_fs_main<false>(input, gtao_blur_push_constants).r;
}
