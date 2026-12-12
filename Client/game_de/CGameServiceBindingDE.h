/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Keep cached SDK service calls inside their original prepared game
 ****************************************************************************/
#pragma once
#include "CGamePreparedBorrowDE.h"
#include "NativeGameTimingAccess.h"
#include "NativeWorldEntityAccess.h"
#include <array>
#include <atomic>

class CPhysical;

namespace mta::game_de
{
    // A physical key may have a different address from its virtual CEntity
    // base. Only its registry can perform that conversion safely.
    class NativePhysicalEntityAccess
    {
    public:
        virtual ClockResult ObservePhysicalEntity(std::uint64_t generation, CPhysical* key, NativeWorldEntity& entity) noexcept = 0;

    protected:
        ~NativePhysicalEntityAccess() = default;
    };

    class CGameServiceBindingDE;
    class CGameClientServicesDE;

    // The engine thread owns the receivers. The enclosing adapter must close
    // them before dropping the retained graph on its producer thread.
    class CGameServiceSessionDE final
    {
    public:
        explicit CGameServiceSessionDE(CGamePreparedBorrowDE& graph);
        CGameServiceSessionDE(const CGameServiceSessionDE&) = delete;
        CGameServiceSessionDE&               operator=(const CGameServiceSessionDE&) = delete;
        NativeGameTimingAccess&              Native() const noexcept { return graph.Issuer(); }
        const NativeGameConstructorServices& Services() const noexcept { return captured; }
        bool                                 InUse() const noexcept { return active.load() || validating.load() || closing.load(); }

    private:
        friend class CGameServiceBindingDE;
        friend class CGameClientServicesDE;
        ClockResult Status() const noexcept;
        void        Validate() const;
        using Receivers = std::array<const CGameServiceBindingDE*, 4>;
        void                          Attach(const Receivers& services);
        void                          Retire() noexcept;
        CGamePreparedBorrowDE&        graph;
        NativeGameConstructorServices captured;
        Receivers                     receivers{};
        const DWORD                   engineThread = GetCurrentThreadId();
        bool                          retired = false;
        // A producer can preflight cleanup from a different thread while
        // a native callback or a final validation is unwinding.
        std::atomic<bool>         closing{false};
        mutable std::atomic<bool> validating{false};
        std::atomic<unsigned>     active{0};
    };

    // Different services may call each other, but cannot recursively dispatch
    // through the same receiver. Hold the guard across native callbacks.
    class CGameServiceBindingDE
    {
    public:
        CGameServiceSessionDE& Session() const noexcept { return session; }
        CGameServiceBindingDE(const CGameServiceBindingDE&) = delete;
        CGameServiceBindingDE& operator=(const CGameServiceBindingDE&) = delete;

    protected:
        explicit CGameServiceBindingDE(CGameServiceSessionDE& value) noexcept : session(value) {}
        ~CGameServiceBindingDE() = default;

        class Operation
        {
        public:
            explicit Operation(const CGameServiceBindingDE& receiver);
            Operation(const Operation&) = delete;
            Operation& operator=(const Operation&) = delete;
            ~Operation();

            std::uint64_t     Generation() const noexcept { return binding.session.Services().generation; }
            void              Check(ClockResult status, const char* name) const;
            void              Validate() const;
            NativeWorldEntity Resolve(CEntity* wrapper) const;
            NativeWorldEntity Resolve(CEntitySAInterface* native) const;
            NativeWorldEntity Resolve(CPhysical* physical) const;
            void              Validate(const NativeWorldEntity& entity) const;

            template <class T>
            T& Owner() const
            {
                auto* provider = dynamic_cast<T*>(&binding.session.Native());
                if (!provider)
                    Check(ClockResult::NotInitialized, "game service provider");
                return *provider;
            }

        private:
            const CGameServiceBindingDE& binding;
            NativeWorldEntity            Observe(CEntity* wrapper, CEntitySAInterface* native) const;
        };
        Operation BeginOperation() const { return Operation(*this); }

    private:
        CGameServiceSessionDE& session;
        mutable bool           busy = false;
    };
}
