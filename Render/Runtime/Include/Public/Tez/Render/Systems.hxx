#pragma once

#include <Tez/Core/Assert.hxx>
#include <Tez/Core/Log.hxx>
#include <Tez/Core/Math.hxx>
#include <Tez/Core/Types.hxx>
#include <Tez/ECS/Database.hxx>
#include <Tez/ECS/Types.hxx>
#include <Tez/Render/Components.hxx>
#include <Tez/Render/Renderer.hxx>
#include <algorithm>

namespace Tez::Render
{

///
/// @brief Computes world-space matrices for every Transform component.
/// @note Must tick before SceneBuildSystem; it only reads/writes Transform fields,
///       never other component storages.
///
struct TransformSystem : System<TransformSystem>
{
    explicit TransformSystem(Database& entityManager)
        : System<TransformSystem>(entityManager)
    {
    }

    void Init() override {}

    void Kill() override {}

    void Tick(Float32) override
    {
        Database& db = GetEntityManager();
        db.ForEachComponent<Transform>(
            [](Entity, Transform& t)
            {
                if (!t.worldDirty) return;

                Mat4f m = IdentityMat4();
                m       = Translate(m, t.position);
                m       = m * Mat4Cast(t.rotation);
                m       = Scale(m, t.scale);

                t.localToWorld = m;

                /// glm has no mat3(mat4) constructor; take the upper 3x3 column-wise.
                Mat4f normal   = Inverse(Transpose(m));
                t.normalMatrix = Mat3f(Vec3f(normal[0].x, normal[0].y, normal[0].z),
                                       Vec3f(normal[1].x, normal[1].y, normal[1].z),
                                       Vec3f(normal[2].x, normal[2].y, normal[2].z));
                t.worldDirty   = false;
            });
    }
};

///
/// @brief Translates the ECS scene into the Renderer's dense per-frame snapshot.
/// @note Must tick after TransformSystem and before RenderSystem.
///
struct SceneBuildSystem : System<SceneBuildSystem>
{
    SceneBuildSystem(Database& entityManager, Renderer& renderer)
        : System<SceneBuildSystem>(entityManager)
        , _renderer(renderer)
    {
    }

    void Init() override {}

    void Kill() override {}

    void Tick(Float32) override
    {
        Database& db         = GetEntityManager();
        SceneSnapshot& scene = _renderer.FrameScene();

        scene.Reset();

        db.ForEachComponent<InstanceSlot>([](Entity, InstanceSlot& s) { s.slot = kInvalidSlot; });

        Bool hasCamera = false;
        db.ForEachComponent<Camera>(
            [&](Entity, Camera& c)
            {
                if (!c.active || hasCamera) return;
                hasCamera             = true;
                scene.camera.viewProj = c.viewProj;
                scene.camera.position = c.position;
                Vec2u extent          = _renderer.GetFrameExtent();
                scene.camera.extent =
                    Vec2f(static_cast<Float32>(extent.x), static_cast<Float32>(extent.y));
            });
        if (!hasCamera)
        {
            TEZ_LOG_WARNING(
                "Render::SceneBuildSystem: no active camera found; using identity projection.");
        }

        db.ForEachComponent<Light>(
            [&](Entity, Light& l)
            {
                if (scene.lights.Size() >= kMaxLights)
                {
                    TEZ_LOG_WARNING("Render::SceneBuildSystem: light count exceeds kMaxLights; "
                                    "extras ignored this frame.");
                    return;
                }

                LightData d{};
                d.direction = Vec4f(l.direction, 0.0f);
                d.intensity = l.intensity;
                d.range     = l.range;
                switch (l.type)
                {
                case Light::Type::Directional: d.position = Vec4f(0.0f, 0.0f, 0.0f, 0.0f); break;
                case Light::Type::Point: d.position = Vec4f(l.position, 1.0f); break;
                case Light::Type::Spot:
                    d.position     = Vec4f(l.position, 2.0f);
                    d.spotInnerCos = static_cast<Float32>(Cos(Radians(l.innerAngle)));
                    d.spotOuterCos = static_cast<Float32>(Cos(Radians(l.outerAngle)));
                    break;
                }
                scene.lights.PushBack(d);
            });

        db.ForEachComponent<Mesh>(
            [&](Entity e, Mesh& m)
            {
                if (m.meshId == kInvalidAssetId) return;
                Transform* t = db.TryGetComponent<Transform>(e);
                if (t == nullptr) return;
                Material* mat = db.TryGetComponent<Material>(e);
                if (mat == nullptr || mat->materialId == kInvalidAssetId) return;

                RenderFlags* rf  = db.TryGetComponent<RenderFlags>(e);
                RenderFlag flags = rf != nullptr ? rf->flags : RenderFlag::Opaque;
                if (!Contains(flags, RenderFlag::Opaque) &&
                    !Contains(flags, RenderFlag::Transparent))
                    return;

                InstanceRecord r{};
                r.data.model      = t->localToWorld;
                r.data.meshId     = m.meshId;
                r.data.materialId = mat->materialId;
                r.data.flags      = flags;
                r.firstIndex      = m.firstIndex;
                r.indexCount      = m.indexCount;
                r.entity          = e;
                scene.instances.PushBack(r);
            });

        {
            InstanceRecord* data = scene.instances.Data();
            const SizeT n        = scene.instances.Size();
            const Vec3f camPos   = scene.camera.position;

            auto distanceToCamera = [camPos](const InstanceRecord& r)
            { return Length(Vec3f(r.data.model[3]) - camPos); };

            std::sort(data, data + n,
                      [&](const InstanceRecord& a, const InstanceRecord& b)
                      {
                          const Bool aOpaque = Contains(a.data.flags, RenderFlag::Opaque);
                          const Bool bOpaque = Contains(b.data.flags, RenderFlag::Opaque);
                          if (aOpaque != bOpaque) return aOpaque;
                          if (!aOpaque)
                          {
                              /// Blending needs back-to-front order across all meshes.
                              const auto da = distanceToCamera(a);
                              const auto db = distanceToCamera(b);
                              if (da != db) return da > db;
                          }
                          if (a.data.meshId != b.data.meshId) return a.data.meshId < b.data.meshId;
                          if (a.data.materialId != b.data.materialId)
                              return a.data.materialId < b.data.materialId;
                          if (a.firstIndex != b.firstIndex) return a.firstIndex < b.firstIndex;
                          if (a.indexCount != b.indexCount) return a.indexCount < b.indexCount;
                          return a.entity < b.entity;
                      });
        }

        {
            const SizeT count = scene.instances.Size();
            SizeT i           = 0;
            while (i < count)
            {
                const InstanceRecord& first = scene.instances[i];
                SizeT j                     = i + 1;
                while (j < count)
                {
                    const InstanceRecord& cur = scene.instances[j];
                    if (cur.data.meshId != first.data.meshId ||
                        cur.data.materialId != first.data.materialId ||
                        cur.firstIndex != first.firstIndex || cur.indexCount != first.indexCount ||
                        Contains(cur.data.flags, RenderFlag::Opaque) !=
                            Contains(first.data.flags, RenderFlag::Opaque))
                        break;
                    ++j;
                }

                DrawBatch b{};
                b.firstInstance = static_cast<UInt32>(i);
                b.count         = static_cast<UInt32>(j - i);
                b.meshId        = first.data.meshId;
                b.materialId    = first.data.materialId;
                b.firstIndex    = first.firstIndex;
                b.indexCount    = first.indexCount;
                scene.batches.PushBack(b);
                i = j;
            }
        }

        for (SizeT k = 0; k < scene.instances.Size(); ++k)
        {
            const Entity e = scene.instances[k].entity;
            if (!db.IsEntityValid(e)) continue;

            if (InstanceSlot* s = db.TryGetComponent<InstanceSlot>(e))
                s->slot = static_cast<SlotId>(k);
            else
                db.AddComponent<InstanceSlot>(e).slot = static_cast<SlotId>(k);
        }
    }

    Renderer& _renderer;
};

///
/// @brief Drives the Renderer once per frame: upload, record, submit, present.
/// @note Must be registered last among render systems; the snapshot it consumes is
///       produced by SceneBuildSystem within the same tick.
///
struct RenderSystem : System<RenderSystem>
{
    RenderSystem(Database& entityManager, Renderer& renderer)
        : System<RenderSystem>(entityManager)
        , _renderer(renderer)
    {
    }

    void Init() override {}

    void Kill() override {}

    void Tick(Float32) override
    {
        _renderer.RenderFrame();
    }

    Renderer& _renderer;
};

} // namespace Tez::Render
