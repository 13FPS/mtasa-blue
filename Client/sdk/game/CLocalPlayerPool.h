/*****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Resolve the local actor through the current game's pool
 *****************************************************************************/
#pragma once
#include "CPools.h"

namespace MtaGame
{
    // Classic exposes its local ped at reference 1. Other backends can
    // identify the actor selected by the game as pool generations change.
    class CLocalPlayerPool
    {
    public:
        // Pool access and teardown are serialized on the game thread. Track
        // live handles in their original pool so clients can release a claim
        // even after the prepared game's GetPools() has expired. Invalidating
        // the handles before destruction leaves no allocation or module-owned
        // deleter behind in a client that outlives the pool.
        class ClientCleanup
        {
        public:
            ClientCleanup() noexcept = default;
            ClientCleanup(const ClientCleanup& other) noexcept { Bind(other.owner); }
            ClientCleanup& operator=(const ClientCleanup& other) noexcept
            {
                if (owner != other.owner)
                    Bind(other.owner);
                return *this;
            }
            ~ClientCleanup() { Bind(nullptr); }

            explicit operator bool() const noexcept { return owner != nullptr; }
            bool     BelongsTo(const CLocalPlayerPool* pool) const noexcept { return owner && owner == pool; }
            void     Clear(CPed* player, CClientEntity* client) const noexcept
            {
                if (owner)
                    owner->ClearLocalPlayerClient(player, client);
            }

        private:
            friend class CLocalPlayerPool;
            explicit ClientCleanup(CLocalPlayerPool& pool) noexcept { Bind(&pool); }
            void Bind(CLocalPlayerPool* pool) const noexcept
            {
                if (owner)
                {
                    if (previous)
                        previous->next = next;
                    else
                        owner->firstCleanup = next;
                    if (next)
                        next->previous = previous;
                }
                owner = pool;
                previous = nullptr;
                next = pool ? pool->firstCleanup : nullptr;
                if (next)
                    next->previous = this;
                if (pool)
                    pool->firstCleanup = this;
            }
            mutable CLocalPlayerPool*    owner = nullptr;
            mutable const ClientCleanup* previous = nullptr;
            mutable const ClientCleanup* next = nullptr;
        };

        ClientCleanup GetClientCleanup() noexcept { return ClientCleanup(*this); }
        CLocalPlayerPool(const CLocalPlayerPool&) = delete;
        CLocalPlayerPool&            operator=(const CLocalPlayerPool&) = delete;
        virtual SClientEntity<CPed>* GetLocalPlayerRow() = 0;
        // A failed association can precede delivery of the wrapper to the
        // client. A null player still requires an exact client match.
        virtual void ClearLocalPlayerClient(CPed* player, CClientEntity* client) noexcept = 0;

    protected:
        CLocalPlayerPool() = default;
        ~CLocalPlayerPool()
        {
            while (firstCleanup)
                firstCleanup->Bind(nullptr);
        }

    private:
        const ClientCleanup* firstCleanup = nullptr;
    };

    inline CPed* GetLocalPlayerPed(CPools* pools)
    {
        if (auto* local = dynamic_cast<CLocalPlayerPool*>(pools))
        {
            auto* row = local->GetLocalPlayerRow();
            return row ? row->pEntity : nullptr;
        }
        return pools ? pools->GetPedFromRef(1) : nullptr;
    }
}
