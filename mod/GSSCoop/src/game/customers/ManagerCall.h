#pragma once
// A ShiftsManager call with its parameters built the engine's way, so out parameters such as an FText are valid.
// Game thread only.
#include "game/engine/Log.h"
#include "game/engine/ObjectLookup.h"
#include "game/engine/PropertyText.h"

#include <cstring>
#include <optional>
#include <string_view>
#include <Unreal/CoreUObject/UObject/Class.hpp>
#include <Unreal/CoreUObject/UObject/UnrealType.hpp>
#include <Unreal/UObject.hpp>

namespace gsscoop::game
{

class ManagerCall
{
  public:
    explicit ManagerCall(const wchar_t* function) : m_manager(find_first_of(STR("ShiftsManager")))
    {
        m_function = m_manager ? m_manager->GetFunctionByNameInChain(function) : nullptr;
        if (m_function)
        {
            m_parms.emplace(m_function);
        }
    }

    template <class T> ManagerCall& with(std::string_view name, T value)
    {
        RC::Unreal::FProperty* prop = nullptr;
        if (m_function)
        {
            for (RC::Unreal::FProperty* p : function_params(m_function))
            {
                if (narrow(p->GetName()) == name)
                {
                    prop = p;
                }
            }
        }
        if (!prop || static_cast<std::size_t>(prop->GetSize()) != sizeof(T))
        {
            m_ok = false;
            return *this;
        }
        std::memcpy(prop->ContainerPtrToValuePtr<void>(m_parms->data()), &value, sizeof(T));
        return *this;
    }

    bool run()
    {
        if (!m_ok || !m_function || !m_manager)
        {
            return false;
        }
        m_manager->ProcessEvent(m_function, m_parms->data());
        return true;
    }

  private:
    RC::Unreal::UObject* m_manager{};
    RC::Unreal::UFunction* m_function{};
    std::optional<ParmsBlock> m_parms;
    bool m_ok{true};
};

} // namespace gsscoop::game
