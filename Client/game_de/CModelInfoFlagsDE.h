/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Preserve MTA model flag defaults across edits and streaming
 ****************************************************************************/
#pragma once
#include "CModelInfoFlagResetDE.h"
#include "CModelInfoUnmodifiedDE.h"
#include "NativeModelFlagsAccess.h"
#include <optional>
#include <stdexcept>

namespace mta::game_de
{
    class CModelInfoFlagsDE : public CModelInfoUnmodifiedDE, public CModelInfoFlagResetDE
    {
    public:
        unsigned short GetFlags() final override
        {
            FlagOperation operation(busy);
            return RequireWord().value;
        }
        unsigned short GetOriginalFlags() final override
        {
            FlagOperation operation(busy);
            const auto    current = RequireWord();
            return originalFlags.value_or(current.value);
        }
        void SetFlags(unsigned short flags) final override
        {
            FlagOperation operation(busy);
            if (const auto current = ReadWord())
            {
                Write(*current, flags);
                if (!originalFlags)
                    originalFlags = current->value;
            }
        }
        void ResetModelFlags() final override { Restore(originalFlags, 0xffff); }

        void SetIdeFlag(eModelIdeFlag flag, bool enabled) final override
        {
            const auto field = GetIdeField(flag);
            if (!field.mask)
                return;
            FlagOperation operation(busy);
            const auto    current = ReadWord();
            if (!current)
                return;
            // Turning a special type off only clears that exact type. The
            // backface setting has inverted polarity in the stored word.
            if (!enabled && (current->value & field.mask) != field.enabled)
                return;
            auto bits = enabled ? field.enabled : field.disabled;
            if (enabled && flag == eModelIdeFlag::DRAW_LAST)
                bits |= Additive;
            Write(*current, static_cast<std::uint16_t>((current->value & ~field.mask) | bits));
        }
        void SetAlphaTransparencyEnabled(bool enabled) final override
        {
            FlagOperation operation(busy);
            if (const auto current = ReadWord())
            {
                // Alpha alone never enables additive blending and has its
                // own first-value record, independent of bulk IDE changes.
                Write(*current, static_cast<std::uint16_t>((current->value & ~Alpha) | (enabled ? Alpha : 0)));
                if (!originalAlpha)
                    originalAlpha = current->value;
            }
        }
        void ResetAlphaTransparency() final override { Restore(originalAlpha, Alpha); }

    protected:
        CModelInfoFlagsDE(std::uint32_t model, NativeModelClassificationAccess& classification, CGame& game, NativeModelBackingReferenceAccess& owner,
                          const NativeModelBackingReferenceToken& reference, CCoreInterface& core)
            : CModelInfoUnmodifiedDE(model, classification, game, owner, reference, core),
              access(dynamic_cast<NativeModelFlagsAccess*>(&classification)),
              generation(reference.ownerGeneration)
        {
        }

    private:
        static constexpr std::uint16_t Alpha = 0x02, Additive = 0x04, CollisionLoaded = 0x80;
        NativeModelFlagsAccess* const  access;
        const std::uint64_t            generation;
        std::uint64_t                  allocationSerial{};
        std::uintptr_t                 modelAddress{};
        std::optional<std::uint16_t>   originalFlags, originalAlpha;
        bool                           busy = false;

        struct FlagOperation
        {
            bool& active;
            explicit FlagOperation(bool& active) : active(active)
            {
                if (active)
                    throw std::runtime_error("DE model flag operation is already in progress");
                active = true;
            }
            ~FlagOperation() { active = false; }
        };
        std::optional<NativeModelFlagWord> ReadWord()
        {
            const auto* before = GetInterface();
            if (!before)
                return std::nullopt;
            NativeModelFlagWord word;
            if (!access || access->ReadModelFlags(NativeModelIndex(), word) != ClockResult::Ok || word.ownerGeneration != generation ||
                !word.allocationSerial || word.modelAddress != reinterpret_cast<std::uintptr_t>(before) || GetInterface() != before)
                throw std::runtime_error("DE model flags could not be verified against the current allocation");
            if (allocationSerial != word.allocationSerial || modelAddress != word.modelAddress)
            {
                // A wrapper can outlive several model allocations. Neither
                // original belongs to a successor that reused this slot.
                originalFlags.reset();
                originalAlpha.reset();
                allocationSerial = word.allocationSerial;
                modelAddress = word.modelAddress;
            }
            return word;
        }
        NativeModelFlagWord RequireWord()
        {
            const auto word = ReadWord();
            if (!word)
                throw std::runtime_error("DE model flag metadata is absent");
            return *word;
        }
        void Write(const NativeModelFlagWord& current, std::uint16_t flags)
        {
            // Collision streaming owns this bit even during a full reset.
            flags = static_cast<std::uint16_t>((flags & ~CollisionLoaded) | (current.value & CollisionLoaded));
            if (access->CompareAndSetModelFlags(NativeModelIndex(), current, flags) != ClockResult::Ok)
                throw std::runtime_error("DE model owner refused the flag update");
        }
        void Restore(std::optional<std::uint16_t>& original, std::uint16_t mask)
        {
            // A first write may be in flight before it has saved its default.
            // A reentrant game reset must retry after that write completes.
            FlagOperation operation(busy);
            if (!original)
                return;
            const auto current = RequireWord();
            if (original)  // Reading a replacement discards stale defaults.
            {
                Write(current, static_cast<std::uint16_t>((current.value & ~mask) | (*original & mask)));
                original.reset();
            }
        }
    };
}
