#pragma once
#include "CollisionEvents2D.h"
#include <box2d/box2d.h>

namespace anv
{
    class Scene;

    class CollisionListener
    {
    public:
        // Dispatch only after stepping this scene's physics world.
        static void PollCollision(b2WorldId world, Scene& scene);

    private:
        explicit CollisionListener(Scene& scene) : m_Scene(scene) {}

        void BeginCollision();
        void EndCollision();
        void BeginSensor();
        void EndSensor();
        bool dispatch_event(PhysicsCollisionEvent2D& event);

        // A listener exists only for the current poll. Neither the scene nor
        // Box2D's per-step event arrays are retained across frames/reloads.
        Scene& m_Scene;
        b2ContactEvents m_WorldContactEvents{};
        b2SensorEvents m_WorldSensorEvents{};
    };
}
