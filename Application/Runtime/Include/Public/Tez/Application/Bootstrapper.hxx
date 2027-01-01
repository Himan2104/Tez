#pragma once

#include <Tez/Application/IApplication.hxx>
#include <type_traits>
#include <utility>

namespace Tez
{
///
/// @brief Process entry point that constructs, runs and reclaims the user's
///        application.
/// @note The application is heap-allocated; its lifetime is bound to the call.
///
class Bootstrapper final
{
public:
    ///
    /// @brief Constructs the application instance, runs it to completion and
    ///        reclaims it.
    /// @tparam T Concrete IApplication derived type to construct.
    /// @tparam Args Constructor argument types forwarded to T.
    /// @param args Arguments forwarded to T's constructor.
    /// @return int Exit code of the process.
    ///
    template <typename T, typename... Args>
    static int Start(Args&&... args)
    {
        static_assert(std::derived_from<T, IApplication>,
                      "Bootstrapper::Start requires a Tez::IApplication derived type.");

        _application = new T(std::forward<Args>(args)...);
        const int exitCode = _application->Run();
        delete _application;
        _application = nullptr;
        return exitCode;
    }

private:
    ///
    /// @brief The live application instance, owned by the Bootstrapper.
    ///
    inline static IApplication* _application = nullptr;
};
} // namespace Tez
