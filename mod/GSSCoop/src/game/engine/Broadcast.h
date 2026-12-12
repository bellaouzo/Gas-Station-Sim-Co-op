#pragma once
// Fires a dynamic multicast delegate the way the engine does: every bound function is called through
// ProcessEvent with the same parameter block, laid out as the delegate's signature. Plain-data parameters
// only, as with FunctionCall. Game thread only.
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string_view>
#include <vector>

namespace RC::Unreal
{
class UObject;
class UFunction;
} // namespace RC::Unreal

namespace gsscoop::game
{

class Broadcast
{
  public:
    // delegate: the property name on owner, e.g. L"OnTrashTruckOrdered" on GlobalEventSubsystem
    Broadcast(RC::Unreal::UObject* owner, const wchar_t* delegate);

    bool valid() const { return m_signature != nullptr; }

    template <class T> bool set(std::string_view param, T value)
    {
        void* p = slot(param, sizeof(T));
        if (p)
        {
            std::memcpy(p, &value, sizeof(T));
        }
        return p != nullptr;
    }

    // How many bound functions ran; -1 if the delegate wasn't found.
    int invoke();

  private:
    void* slot(std::string_view param, std::size_t size);

    RC::Unreal::UObject* m_owner{};
    void* m_delegate{};
    RC::Unreal::UFunction* m_signature{};
    std::vector<std::uint8_t> m_parms;
};

} // namespace gsscoop::game
