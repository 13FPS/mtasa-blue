/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Keep the full streaming SDK receiver bound to its original loaded game
 ****************************************************************************/
#pragma once
#include "NativeStreamingSessionAccess.h"
#include "CGameServiceBindingDE.h"
#include <array>
#include <map>

namespace mta::game_de
{
    class CStreamingSessionDE final : public CStreamingDE, public CGameServiceBindingDE
    {
    public:
        explicit CStreamingSessionDE(CGameServiceSessionDE& session) noexcept : CStreamingDE(session.Native()), CGameServiceBindingDE(session) {}
        void                           RequestModel(DWORD model, DWORD flags) override;
        void                           RequestSpecialModel(DWORD model, const char* name, DWORD channel) override;
        void                           RemoveModel(std::uint32_t model) override;
        bool                           HasModelLoaded(DWORD model) override;
        void                           LoadAllRequestedModels(bool onlyPriority, const char* tag) override;
        void                           LoadScene(const CVector* position) override;
        void                           LoadSceneCollision(const CVector* position) override;
        std::uint32_t                  GetNumPedsLoaded() const override;
        bool                           IsModelInLoadedPedGroup(std::uint16_t model) const override;
        std::uint32_t                  GetNumLoadedVehicles() const override;
        bool                           IsModelInLoadedVehicleGroup(std::uint16_t model) const override;
        std::optional<std::uint8_t>    GetModelStreamingFlags(std::uint32_t model) override;
        std::optional<eModelLoadState> GetModelLoadState(std::uint32_t model) override;
        CStreamingInfo*                GetStreamingInfo(uint32 id) override;
        void                           ReinitStreaming() override;
        unsigned char                  AddArchive(const wchar_t* path) override;
        void                           RemoveArchive(unsigned char archive) override;
        void          SetStreamingInfo(unsigned int id, unsigned char stream, unsigned int offset, unsigned short size, unsigned int next = -1) override;
        bool          SetStreamingBufferSize(uint32 size) override;
        uint32        GetStreamingBufferSize() override;
        void          MakeSpaceFor(std::uint32_t bytes) override;
        std::uint32_t GetMemoryUsed() const override;
        void          RemoveBigBuildings() override;

    private:
        // Existing startup operations use the same owner. Bookend them too,
        // because Deathmatch can keep the receiver after GetStreaming returns.
        template <class Fn>
        auto Dispatch(Fn fn) const
        {
            auto operation = BeginOperation();
            if constexpr (std::is_void_v<decltype(fn())>)
            {
                fn();
                operation.Validate();
            }
            else
            {
                auto result = fn();
                operation.Validate();
                return result;
            }
        }

        std::shared_ptr<const NativeStreamingDirectory>        ReadDirectory(const Operation& operation) const;
        static uint32                                          ReadBlocks(const Operation& operation);
        void                                                   Refresh(const NativeStreamingDirectory& directory);
        // Stable SDK addresses. A caller can write its view, so never use
        // these copies as the authority for a subsequent owner operation.
        std::map<uint32, CStreamingInfo>              views;
        std::array<std::uint64_t, INVALID_ARCHIVE_ID> archives{};
    };
    static_assert(!std::is_abstract_v<CStreamingSessionDE>);
}
