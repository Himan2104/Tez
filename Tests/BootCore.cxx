#include <Tez/Core/Array.hxx>
#include <Tez/Core/EventSystem.hxx>
#include <Tez/Core/FixedString.hxx>
#include <Tez/Core/SimpleString.hxx>
#include <Tez/Core/String.hxx>
#include <Tez/ECS/World.hxx>
#include <cstdio>
#include <string>
#include <type_traits>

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
    Chunk chunk(1 << 16);
    const Handle<int> first = chunk.AllocateHandle<int>();
    *first.Get()            = 42;
    const RawHandle raw     = chunk.AllocateRaw(64);
    *raw.Get()              = Byte{7};

#ifdef TEZ_ALLOW_MEMORY_CHUNK_RESIZE
    chunk.AllocateHandle<char>(1 << 20);
    chunk.AllocateRaw(1 << 20);
#endif
    Check(*first.Get() == 42 && *raw.Get() == Byte{7}, "handles stay valid when a chunk grows");
}

void CheckStrings()
{
    static_assert(std::is_trivially_copyable_v<FixedString<8>>);
    const FixedString<8> fixed = "crab";
    Check(fixed == "crab" && fixed.Size() == 4, "FixedString");

    SimpleString simple = "hello";
    for (int i = 0; i < 10; ++i) simple.Append(simple.View().substr(0, 5));
    Check(simple.Size() == 55 && simple.View().ends_with("hellohello"), "SimpleString, adding its own text");

    /// One character each of 1, 2, 3 and 4 UTF-8 bytes.
    const String text(u"a\u00E9\u0939\U0001F980");
    Check(text == "a\xC3\xA9\xE0\xA4\xB9\xF0\x9F\xA6\x80" && text.Length() == 4 && String(text.ToUtf16()) == text,
          "String, UTF-8 and UTF-16 both ways");
    Check(String("\xC0\x80") == "\xEF\xBF\xBD\xEF\xBF\xBD", "String replaces malformed UTF-8");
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
    CheckStrings();
    CheckArray();
    CheckEvents();
    CheckEcs();
    return failures == 0 ? 0 : 1;
}
