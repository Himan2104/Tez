/// Tez base rendering pipeline.
///
/// Slang replacement for the former base.vert/base.frag GLSL pair; both stages
/// ship in one SPIR-V module and are selected by entry point (baseVS / baseFS)
/// at pipeline creation.
///
/// GPU layouts below must stay in sync with the CPU-side structs:
///   CameraData    (96 B) -> set 0 binding 0, uniform buffer (VS|FS)
///   LightData     (48 B) -> set 0 binding 1, uniform buffer (FS), 32 entries + count
///   mat4          (64 B) -> set 0 binding 2, storage buffer (VS), column-major
///   PushConstants       -> push constants (VS|FS), float4 at offset 0, uint at offset 16
///
/// Matrices arrive in SPIR-V memory in the engine's glm column-major layout.
/// Slang's logical matrix equals A_glm (verified: mul((1,0,0,0), C) returns
/// row 0 of C), but it is emitted with a RowMajor buffer mapping, so the
/// loaded SPIR-V value is A_glm^T and mul(v, X) lowers to
/// OpMatrixTimesVector(X_spirv, v). Feeding transpose(X) therefore yields
/// exactly the engine's column-vector transform A_glm * v.

struct CameraData
{
    float4x4 viewProj;
    float2   extent;
    float    pad0;
    float    pad1;
    float3   position;
};

struct LightData
{
    float4 position;      /// w encodes the kind: 0 directional, 1 point, 2 spot
    float4 direction;     /// travel direction for directional lights; cone axis for spots
    float intensity;
    float range;
    float spotInnerCos;
    float spotOuterCos;
};

struct LightsUbo
{
    LightData lights[32];
    int count;
};

struct PushConstants
{
    float4 baseColor;
    uint flags;
};

/// Push constants are declared as a global in this Slang version (the
/// attribute is not accepted on entry-point parameters). Layout: baseColor
/// at offset 0, flags at offset 16, matching the CPU-side PushConstants.
[vk::push_constant]
PushConstants uPush;

/// Descriptor set 0 (descriptor types are inferred from the resource kind).
[vk::binding(0)]
ConstantBuffer<CameraData> uCamera;

[vk::binding(1)]
ConstantBuffer<LightsUbo> uLights;

[vk::binding(2)]
StructuredBuffer<float4x4> uInstances;

/// Stage inputs and outputs. Location 0 is reserved for the Vulkan Position
/// built-in, so varyings start at location 1.
struct VertexInput
{
    [vk::location(0)] float3 position;
    [vk::location(1)] float3 normal;
    [vk::location(2)] float2 uv;
    uint instanceId : SV_VulkanInstanceID;
};

struct VertexOutput
{
    [vk::location(1)] float3 worldPosition;
    [vk::location(2)] float3 worldNormal;
    [vk::location(3)] float2 uv;
    [vk::location(4)] float4 baseColor;
    float4 position : SV_Position;
};

struct FragmentInput
{
    [vk::location(1)] float3 worldPosition;
    [vk::location(2)] float3 worldNormal;
    [vk::location(3)] float2 uv;
    [vk::location(4)] float4 baseColor;
};

[shader("vertex")]
void baseVS(VertexInput in, out VertexOutput out)
{
    float4x4 model = uInstances[in.instanceId];

    /// Slang's mul(rowVec, mat) is the row-vector product v * M, which equals
    /// transpose(M) * v. The logical matrix equals the engine's glm matrix, so
    /// feeding transpose(model) yields exactly the engine's column-vector
    /// transform model * v (verified against the emitted SPIR-V).
    float4 worldPosition = mul(float4(in.position, 1.0), transpose(model));
    float3 worldNormal   = mul(in.normal, transpose(float3x3(model)));

    out.worldPosition = worldPosition.xyz;
    out.worldNormal   = worldNormal;
    out.uv            = in.uv;
    out.baseColor     = uPush.baseColor;
    out.position      = mul(worldPosition, transpose(uCamera.viewProj));
}

static const float kAmbient = 0.15;

float DistanceAttenuation(float range, float distance)
{
    return range > 0.0 ? clamp(1.0 - distance / range, 0.0, 1.0) : 1.0;
}

[shader("fragment")]
void baseFS(in FragmentInput in, out float4 fragColor : SV_Target)
{
    float3 normal   = normalize(in.worldNormal);
    float3 viewDir  = normalize(uCamera.position - in.worldPosition);

    float diffuse = 0.0;
    for (int i = 0; i < uLights.count; ++i)
    {
        LightData light = uLights.lights[i];

        float3 toLight;
        float  attenuation = 1.0;

        if (light.position.w < 0.5)
        {
            /// Directional: `direction` is the travel direction, so the light
            /// arrives from -direction.
            toLight = -light.direction.xyz;
        }
        else
        {
            /// Point and spot: falloff from the light position.
            toLight    = light.position.xyz - in.worldPosition;
            float distance = length(toLight);
            toLight      /= max(distance, 1e-6);
            attenuation  = DistanceAttenuation(light.range, distance);
        }

        if (light.position.w > 1.5)
        {
            /// Spot: cone falloff from outer to inner angle.
            float cone = smoothstep(light.spotOuterCos, light.spotInnerCos,
                                     dot(toLight, light.direction.xyz));
            attenuation *= cone;
        }

        diffuse += max(dot(normal, toLight), 0.0) * light.intensity * attenuation;
    }

    fragColor = float4(in.baseColor.rgb * (kAmbient + diffuse), in.baseColor.a);
}
