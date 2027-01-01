#include <Tez/Core/Array.hxx>
#include <Tez/Core/EventSystem.hxx>
#include <Tez/ECS/World.hxx>
#include <cstdio>
#include <string>

using namespace Tez;

///
/// Boot test without a window or GPU: brings up memory, arrays, events and the
/// ECS, and checks the basics of each.
///
namespace
{

int failures = 0;

void Check(bool ok, const char* what)
{
    std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) ++failures;
}

struct TestEvent : IEvent
{
    int value;
};

struct Payload : IComponent
{
    int value{0};
};

void CheckMemory()
{
    Chunk chunk(1024);
    const Handle<int> first = chunk.AllocateHandle<int>();
    *first.Get()            = 42;
    chunk.AllocateHandle<char>(1 << 20);
    Check(*first.Get() == 42, "handles stay valid when a chunk grows");

    const RawHandle raw = chunk.AllocateRaw(64);
    *raw.Get()          = Byte{7};
    chunk.AllocateRaw(1 << 20);
    Check(*raw.Get() == Byte{7}, "raw handles stay valid when the arena grows");
}

void CheckArray()
{
    DynamicArray<std::string> original;
    for (int i = 0; i < 100; ++i) original.PushBack("item " + std::to_string(i));

    DynamicArray<std::string> copy = original;
    original[5]                    = "changed";
    Check(copy.Size() == 100 && copy[5] == "item 5" && copy[99] == "item 99", "array copies are independent");
}

void CheckEvents()
{
    EventSystem& events           = EventSystem::GetInstance();
    int calls                     = 0;
    EventSubscriptionToken* token = nullptr;

    EventSubscriptionToken once = events.Subscribe<TestEvent>([&](const TestEvent&) { token->Release(); });
    EventSubscriptionToken kept = events.Subscribe<TestEvent>([&](const TestEvent& e) { calls += e.value; });
    token                       = &once;

    events.Invoke(TestEvent{{}, 1});
    events.Invoke(TestEvent{{}, 10});
    Check(calls == 11 && !once.IsLive() && kept.IsLive(), "unsubscribing inside a callback keeps the others");
}

void CheckEcs()
{
    World world;
    const Entity stale                     = world.CreateEntity();
    world.AddComponent<Payload>(stale).value = 1;
    world.DestroyEntity(stale);

    const Entity live                     = world.CreateEntity();
    world.AddComponent<Payload>(live).value = 2;
    Check(!world.IsEntityValid(stale) && world.GetComponent<Payload>(live).value == 2, "entities are recycled safely");
}

} // namespace

int main()
{
    CheckMemory();
    CheckArray();
    CheckEvents();
    CheckEcs();
    return failures == 0 ? 0 : 1;
}
