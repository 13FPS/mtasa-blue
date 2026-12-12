/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Admit a single game and validate retained services across engine callbacks
 ****************************************************************************/
#include "CGameServiceBindingDE.h"
#include <algorithm>
#include <stdexcept>
#include <string>

namespace mta::game_de
{
    namespace
    {
        void RequireService(ClockResult status, const char* name)
        {
            if (status != ClockResult::Ok)
                throw std::runtime_error(std::string("DE game service refused ") + name + " (status " + std::to_string(static_cast<unsigned>(status)) + ")");
        }
    }

    CGameServiceSessionDE::CGameServiceSessionDE(CGamePreparedBorrowDE& graph) : graph(graph)
    {
        RequireService(graph.ReadServices(captured), "service graph");
        if (!captured.Complete())
            RequireService(ClockResult::NotInitialized, "incomplete service graph");
    }

    ClockResult CGameServiceSessionDE::Status() const noexcept
    {
        if (GetCurrentThreadId() != engineThread)
            return ClockResult::WrongThread;
        if (retired || closing)
            return ClockResult::Stopped;
        if (validating)
            return ClockResult::Busy;
        validating = true;
        NativeGameConstructorServices current;
        const auto                    result = graph.ReadServices(current);
        validating = false;
        if (result != ClockResult::Ok)
            return result;
        if (retired || closing || !captured.Same(current))
            return ClockResult::BindingChanged;
        return ClockResult::Ok;
    }

    void CGameServiceSessionDE::Validate() const
    {
        RequireService(Status(), "service graph");
    }

    void CGameServiceSessionDE::Attach(const Receivers& services)
    {
        Validate();
        if (graph.attached)
            RequireService(ClockResult::OwnerConflict, "service owner");
        graph.attached = this;
        receivers = services;
    }

    void CGameServiceSessionDE::Retire() noexcept
    {
        retired = true;
        if (graph.attached == this)
            graph.attached = nullptr;
        receivers = {};
    }

    CGameServiceBindingDE::Operation::Operation(const CGameServiceBindingDE& receiver) : binding(receiver)
    {
        auto& scope = binding.session;
        if (GetCurrentThreadId() != scope.engineThread)
            RequireService(ClockResult::WrongThread, "SDK operation");
        if (binding.busy)
            RequireService(ClockResult::Busy, "nested SDK operation");
        // A second receiver built from the same public session reference
        // must not bypass the registered receiver's reentry or archive state.
        if (std::find(scope.receivers.begin(), scope.receivers.end(), &receiver) == scope.receivers.end())
            RequireService(ClockResult::NotInitialized, "detached SDK service");
        // Count admission itself because a validation callback can cause
        // the producer to close publication and attempt a drain.
        ++scope.active;
        const auto status = scope.Status();
        if (status != ClockResult::Ok)
        {
            --scope.active;
            RequireService(status, "service graph");
        }
        binding.busy = true;
    }

    CGameServiceBindingDE::Operation::~Operation()
    {
        binding.busy = false;
        --binding.session.active;
    }

    void CGameServiceBindingDE::Operation::Validate() const
    {
        binding.session.Validate();
    }

    void CGameServiceBindingDE::Operation::Check(ClockResult status, const char* name) const
    {
        RequireService(status, name);
        Validate();
    }

    NativeWorldEntity CGameServiceBindingDE::Operation::Observe(CEntity* wrapper, CEntitySAInterface* native) const
    {
        if (!wrapper && !native)
            RequireService(ClockResult::InvalidArgument, "null entity");
        NativeWorldObservation observed{};
        Check(Owner<NativeWorldIdentityAccess>().ObserveWorldEntity(Generation(), wrapper, native, observed), "entity lookup");
        const auto& entity = observed.entity;
        if (entity.generation != Generation() || !entity.version || !entity.native || (native && native != entity.native) ||
            (wrapper && wrapper != entity.wrapper))
            RequireService(ClockResult::BindingChanged, "entity identity");
        return entity;
    }

    NativeWorldEntity CGameServiceBindingDE::Operation::Resolve(CEntity* wrapper) const
    {
        return Observe(wrapper, nullptr);
    }

    NativeWorldEntity CGameServiceBindingDE::Operation::Resolve(CEntitySAInterface* native) const
    {
        return Observe(nullptr, native);
    }

    NativeWorldEntity CGameServiceBindingDE::Operation::Resolve(CPhysical* physical) const
    {
        if (!physical)
            RequireService(ClockResult::InvalidArgument, "null physical entity");
        NativeWorldEntity result{};
        Check(Owner<NativePhysicalEntityAccess>().ObservePhysicalEntity(Generation(), physical, result), "physical entity lookup");
        if (!result.wrapper)
            RequireService(ClockResult::BindingChanged, "unregistered physical entity");
        Validate(result);
        return result;
    }

    void CGameServiceBindingDE::Operation::Validate(const NativeWorldEntity& entity) const
    {
        if (Resolve(entity.native) != entity)
            RequireService(ClockResult::BindingChanged, "entity allocation");
    }
}
