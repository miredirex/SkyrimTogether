#pragma once

#include <Misc/GameVM.h>

struct TESForm;
struct TESObjectREFR;
struct PapyrusFunctionRegisterEvent;

/**
 * @brief Handles registering and executing Papyrus functions.
 */
struct PapyrusService
{
    PapyrusService(entt::dispatcher& aDispatcher) noexcept;
    ~PapyrusService() noexcept = default;

    TP_NOCOPYMOVE(PapyrusService);

    const void* Get(const String& acNamespace, const String& acFunction) const noexcept;

    void HandlePapyrusFunctionEvent(const PapyrusFunctionRegisterEvent&) noexcept;

private:
    Map<String, void*> m_functions;

    entt::scoped_connection m_papyrusFunctionRegisterConnection;
};

/**
 * @brief Lazily resolved address of a native Papyrus function.
 *
 * Registrations reach PapyrusService through the runner queue, so a lookup can run before the function is known.
 * A miss is not cached: the next call looks it up again instead of calling a null pointer forever.
 */
struct PapyrusFunctionAddress
{
    PapyrusFunctionAddress(const PapyrusService& acService, const char* acpNamespace, const char* acpName) noexcept
        : m_cService(acService)
        , m_cpNamespace(acpNamespace)
        , m_cpName(acpName)
    {
    }

    const void* Get() const noexcept
    {
        if (!m_pAddress)
        {
            m_pAddress = m_cService.Get(m_cpNamespace, m_cpName);

            if (!m_pAddress && !m_warned)
            {
                spdlog::error("Papyrus native {}.{} is not registered, skipping call", m_cpNamespace, m_cpName);
                m_warned = true;
            }
        }

        return m_pAddress;
    }

private:
    const PapyrusService& m_cService;
    const char* m_cpNamespace;
    const char* m_cpName;
    mutable const void* m_pAddress = nullptr;
    mutable bool m_warned = false;
};

template <class Return, class Type, class... Args> struct PapyrusFunction
{
    using TFunction = Return(__fastcall*)(BSScript::IVirtualMachine*, uint32_t, const Type*, Args...);

    PapyrusFunction(const PapyrusService& acService, const char* acpNamespace, const char* acpName) noexcept
        : m_address(acService, acpNamespace, acpName)
    {
    }

    Return operator()(const Type* apThis, Args... args) const noexcept
    {
        const auto pFunction = reinterpret_cast<TFunction>(m_address.Get());
        if (!pFunction)
            return Return();

        return pFunction(GameVM::Get()->virtualMachine, 0, apThis, std::forward<Args>(args)...);
    }

private:
    PapyrusFunctionAddress m_address;
};

template <class Return, class... Args> struct GlobalPapyrusFunction
{
    using TFunction = Return(__fastcall*)(BSScript::IVirtualMachine*, Args...);

    GlobalPapyrusFunction(const PapyrusService& acService, const char* acpNamespace, const char* acpName) noexcept
        : m_address(acService, acpNamespace, acpName)
    {
    }

    Return operator()(Args... args) const noexcept
    {
        const auto pFunction = reinterpret_cast<TFunction>(m_address.Get());
        if (!pFunction)
            return Return();

        return pFunction(GameVM::Get()->virtualMachine, std::forward<Args>(args)...);
    }

private:
    PapyrusFunctionAddress m_address;
};

struct RefrOrInventoryObj
{
    const TESObjectREFR* pRefr;
    TESForm* pInventoryForm;
    uint16_t itemCount;
};

template <class Return, class Type, class... Args> struct LatentPapyrusFunction
{
    using TFunction = Return(__fastcall*)(BSScript::IVirtualMachine*, uint32_t, const RefrOrInventoryObj&, Args...);

    LatentPapyrusFunction(const PapyrusService& acService, const char* acpNamespace, const char* acpName) noexcept
        : m_address(acService, acpNamespace, acpName)
    {
    }

    Return operator()(const Type* apThis, Args... args) const noexcept
    {
        const auto pFunction = reinterpret_cast<TFunction>(m_address.Get());
        if (!pFunction)
            return Return();

        RefrOrInventoryObj self{apThis, nullptr, 0};

        return pFunction(GameVM::Get()->virtualMachine, 0, self, std::forward<Args>(args)...);
    }

private:
    PapyrusFunctionAddress m_address;
};

#define PAPYRUS_FUNCTION(returnType, scope, name, ...) static PapyrusFunction<returnType, scope, __VA_ARGS__> s_p##name(World::Get().ctx().at<PapyrusService>(), #scope, #name);
#define GLOBAL_PAPYRUS_FUNCTION(returnType, scope, name, ...) static GlobalPapyrusFunction<returnType, __VA_ARGS__> s_p##name(World::Get().ctx().at<PapyrusService>(), #scope, #name);
#define LATENT_PAPYRUS_FUNCTION(returnType, scope, name, ...) static LatentPapyrusFunction<returnType, scope, __VA_ARGS__> s_p##name(World::Get().ctx().at<PapyrusService>(), #scope, #name);
