import "../common/gtao_common";

[[vk::push_constant]]
GTAOPushConstants gtao_push_constants;

[shader("vertex")]
GTAOVSOutput VSMain(uint id : SV_VertexID) {
    return gtao_vs_main(id);
}

[shader("fragment")]
float4 FSMain(GTAOVSOutput vs_out) : SV_Target0 {
    return gtao_fs_main<true>(vs_out, gtao_push_constants);
}
