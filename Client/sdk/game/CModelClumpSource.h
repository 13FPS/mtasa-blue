/*****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Revoke a streamed model's borrow when its source DFF is released
 *****************************************************************************/
#pragma once

struct RpClump;

namespace MtaGame
{
    class CModelClumpBorrower;

    class CModelClumpSource
    {
    public:
        CModelClumpSource() = default;
        CModelClumpSource(const CModelClumpSource&) = delete;
        CModelClumpSource& operator=(const CModelClumpSource&) = delete;
        ~CModelClumpSource() { Detach(); }

        void Detach() noexcept;
        bool IsBorrowedBy(const CModelClumpBorrower* model) const noexcept;

    private:
        friend class CModelClumpBorrower;
        CModelClumpBorrower* borrower = nullptr;
        RpClump*             source = nullptr;
    };

    // The streamed clump or atomics belong to the renderer. The model separately
    // borrows the DFF source so MakeCustomModel can reinstall it after streaming.
    // Either owner may retire first; neither side keeps a pointer to a dead peer.
    class CModelClumpBorrower
    {
    public:
        bool TrackCustomModelSource(CModelClumpSource& lease, RpClump* clump) noexcept
        {
            if (!clump || m_pCustomClump != clump)
                return false;
            if (lease.IsBorrowedBy(this))
                return true;
            lease.Detach();
            if (current)
                current->borrower = nullptr;
            current = &lease;
            lease.borrower = this;
            lease.source = clump;
            return true;
        }

    protected:
        CModelClumpBorrower() = default;
        CModelClumpBorrower(const CModelClumpBorrower&) = delete;
        CModelClumpBorrower& operator=(const CModelClumpBorrower&) = delete;
        ~CModelClumpBorrower()
        {
            if (current)
                current->borrower = nullptr;
        }
        RpClump* m_pCustomClump = nullptr;

    private:
        friend class CModelClumpSource;
        CModelClumpSource* current = nullptr;
    };

    inline bool CModelClumpSource::IsBorrowedBy(const CModelClumpBorrower* model) const noexcept
    {
        return borrower && borrower == model && borrower->m_pCustomClump == source;
    }

    inline void CModelClumpSource::Detach() noexcept
    {
        if (borrower)
        {
            if (borrower->m_pCustomClump == source)
                borrower->m_pCustomClump = nullptr;
            borrower->current = nullptr;
            borrower = nullptr;
        }
    }
}
