// tonemap.slang

public float3 uncharted_2_curve(float3 rgb, float shoulder_strength, float linear_strength, float linear_angle,
                                float toe_strength, float toe_numerator, float toe_denominator) {
    float safe_denom = max(toe_denominator, 1e-6);
    return ((rgb * (shoulder_strength * rgb + linear_angle * linear_strength) + toe_strength * toe_numerator) /
            (rgb * (shoulder_strength * rgb + linear_strength) + toe_strength * safe_denom)) -
           toe_numerator / safe_denom;
}

public float3 uncharted_2(float3 rgb, float shoulder_strength, float linear_strength, float linear_angle,
                          float toe_strength, float toe_numerator, float toe_denominator, float white_point) {
    float3 curr = uncharted_2_curve(rgb, shoulder_strength, linear_strength, linear_angle, toe_strength,
                                    toe_numerator, toe_denominator);
    float3 white_scale = uncharted_2_curve(float3(white_point, white_point, white_point), shoulder_strength,
                                           linear_strength, linear_angle, toe_strength, toe_numerator,
                                           toe_denominator);
    float3 safe_white_scale = max(white_scale, float3(1e-6, 1e-6, 1e-6));
    return saturate(curr / safe_white_scale);
}

public float3 uncharted_2(float3 rgb) {
    float A = 0.15;
    float B = 0.50;
    float C = 0.10;
    float D = 0.20;
    float E = 0.02;
    float F = 0.30;
    return ((rgb * (A * rgb + C * B) + D * E) / (rgb * (A * rgb + B) + D * F)) - E / F;
}

internal static const float3x3 ACESInputMatrix = {
    { 0.59719, 0.35458, 0.04823 },
    { 0.07600, 0.90834, 0.01566 },
    { 0.02840, 0.13383, 0.83777 }
};

internal static const float3x3 ACESOutputMatrix = {
    { 1.60475, -0.53159, -0.07378 },
    { -0.10208, 1.10813, -0.00610 },
    { -0.00327, -0.07276, 1.07602 }
};

internal float3 RRTAndODTFit(float3 v) {
    float3 x = v * (v + 0.0245786) - 0.000090537;
    float3 y = v * (0.983729 * v + 0.432951) + 0.238081;
    return x / y;
}

internal float3 ACESFitted(float3 color) {
    color = mul(ACESInputMatrix, color);
    color = RRTAndODTFit(color);
    color = mul(ACESOutputMatrix, color);
    return saturate(color);
}

public float3 ACES(float3 color) {
    return ACESFitted(color);
}
