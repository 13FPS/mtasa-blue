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
        // the handles when the claim ends keeps a later client at the same
        // address safe from delayed cleanup. Destruction also retires handles
        // acquired before a claim could be established.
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
        ~CLocalPlayerPool() { ExpireClientCleanups(); }

        // This registry can have only one local claim at a time. Retire
        // every copy, including those held across a reentrant SDK call.
        void ExpireClientCleanups() noexcept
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
