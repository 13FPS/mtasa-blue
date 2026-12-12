/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Pin a late-borrowed game facade until Core retires its adapter
 ****************************************************************************/

#pragma once

// Core can ask for its game interface before the adapter has constructed its
// session facade. Retrying is safe only while no pointer has been published.
// Afterward Core pins that identity until explicit revocation, may withhold it
// during a readiness gap, and never swaps it behind clients that cached it.
template <typename Game>
class CGameAdapterPublication final
{
public:
    template <typename Ready, typename Borrow>
    Game* Resolve(Game*& published, bool onOwnerThread, Ready&& ready, Borrow&& borrow)
    {
        // Check before reading or mutating publication state. Core getters may
        // be queried from worker threads while the owner is publishing or
        // retiring the adapter facade.
        if (!onOwnerThread)
            return nullptr;
        if (m_revoked)
            return nullptr;
        if (m_lookupActive)
            return nullptr;

        m_lookupActive = true;
        struct LookupGuard
        {
            bool& active;
            ~LookupGuard() { active = false; }
        } guard{m_lookupActive};

        // Keep readiness and borrowing inside the re-entry guard. Either call
        // can enter other Core code while the adapter finishes its startup.
        if (!ready())
            return nullptr;
        // A live facade stays pinned while admission is temporarily absent.
        // Never ask the provider for a replacement behind cached SDK users.
        if (published)
            return published;

        Game* candidate = nullptr;
        if (borrow(candidate) && candidate && !m_revoked)
            published = candidate;
        return published;
    }

    void Revoke(Game*& published) noexcept
    {
        // This runs before Shutdown/Stop. Clearing first prevents a reentrant
        // Core getter from handing out a facade whose provider is retiring.
        published = nullptr;
        m_revoked = true;
    }

    bool IsRevoked() const noexcept { return m_revoked; }

private:
    bool m_lookupActive = false;
    bool m_revoked = false;
};
