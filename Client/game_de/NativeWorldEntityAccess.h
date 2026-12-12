/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Bind world membership and query hits to one allocation in a loaded session
 ****************************************************************************/
#pragma once
#include "CWorldGroundDE.h"
#include <cstdint>

class CPhysical;

namespace mta::game_de
{
    // Both addresses are opaque lookup keys. An engine owner must resolve them
    // through its own pool registry, never by calling into an unknown wrapper.
    // Unregistered entities may have just the native key. The version must change
    // on either an allocation change or a change of SDK wrapper registration.
    struct NativeWorldEntity
    {
        CEntity*            wrapper{};
        CEntitySAInterface* native{};
        std::uint64_t       generation{}, version{};
        std::uint32_t       slot{};

        bool operator==(const NativeWorldEntity& other) const noexcept
        {
            return wrapper == other.wrapper && native == other.native && generation == other.generation && version == other.version && slot == other.slot;
        }
        bool operator!=(const NativeWorldEntity& other) const noexcept { return !(*this == other); }
    };

    enum class NativeWorldMembership : std::uint8_t
    {
        Unknown,
        Detached,
        Attached
    };

    struct NativeWorldObservation
    {
        NativeWorldEntity     entity;
        NativeWorldMembership membership = NativeWorldMembership::Unknown;
    };

    class NativeWorldIdentityAccess
    {
    public:
        // Exactly one lookup key is supplied. The engine is the sole source of
        // membership. A trace can resolve identities even when linkage is unknown.
        virtual ClockResult ObserveWorldEntity(std::uint64_t generation, CEntity* wrapper, CEntitySAInterface* native,
                                               NativeWorldObservation& output) noexcept = 0;

    protected:
        ~NativeWorldIdentityAccess() = default;
    };

    // A type-specific owner can qualify membership without claiming general
    // world coverage. Identity lookups for camera/audio need no list census.
    class NativeWorldMembershipAccess
    {
    public:
        virtual ClockResult ObserveWorldMembership(std::uint64_t generation, CEntity* wrapper, CEntitySAInterface* native,
                                                   NativeWorldObservation& output) noexcept = 0;
        // Recheck identity AND old membership at the point of mutation. A bare
        // building/dummy slot number cannot authorize general entity writes.
        virtual ClockResult ChangeWorldMembership(const NativeWorldObservation& expected, NativeWorldMembership target, eDebugCaller caller) noexcept = 0;

    protected:
        ~NativeWorldMembershipAccess() = default;
    };

    // An unregistered native key cannot supply an SDK wrapper or a durable
    // identity. Resolve and verify a static pool allocation within a single
    // callback, keeping the complete precondition local to that operation.
    class NativeWorldStaticAccess
    {
    public:
        virtual ClockResult SetStaticWorldMembership(std::uint64_t generation, CEntitySAInterface* native, NativeWorldMembership target) noexcept = 0;

    protected:
        ~NativeWorldStaticAccess() = default;
    };

    // The full service supplies both identity and membership for general
    // entities. Only that service satisfies the client preparation check.
    class NativeWorldEntityAccess : public NativeWorldIdentityAccess, public NativeWorldMembershipAccess
    {
    public:
        ClockResult ObserveWorldMembership(std::uint64_t generation, CEntity* wrapper, CEntitySAInterface* native,
                                           NativeWorldObservation& output) noexcept override
        {
            return ObserveWorldEntity(generation, wrapper, native, output);
        }

    protected:
        ~NativeWorldEntityAccess() = default;
    };

    // Only the registry may convert an opaque physical key to a virtual entity base.
    class NativePhysicalEntityAccess
    {
    public:
        virtual ClockResult ObservePhysicalEntity(std::uint64_t generation, CPhysical* key, NativeWorldEntity& entity) noexcept = 0;

    protected:
        ~NativePhysicalEntityAccess() = default;
    };
}
