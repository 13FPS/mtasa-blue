/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Preserve checked stock player texture, voice and unload semantics
 ****************************************************************************/
#include "CModelInfoCJDE.h"
#include <string>

namespace mta::game_de
{
    void CModelInfoStockPlayerDE::RequireServiceResult(ClockResult result, const char* operation)
    {
        if (result != ClockResult::Ok)
            throw std::runtime_error(std::string("DE stock player model owner refused ") + operation + ": " + std::to_string(static_cast<unsigned>(result)));
    }

    void CModelInfoStockPlayerDE::VerifySameAllocation(const NativeModelAllocationIdentity& allocation, std::uintptr_t before, const char* operation)
    {
        if (!allocation.ownerGeneration || allocation.ownerGeneration != CurrentBackingReference().ownerGeneration || !allocation.allocationSerial ||
            allocation.modelAddress != before || ReadStockInterface(owner, NativeModelIndex()) != before)
            throw std::runtime_error(std::string("DE stock player model allocation changed during ") + operation);
    }

    NativeModelTextureDictionaryObservation CModelInfoStockPlayerDE::ReadTextureDictionary()
    {
        auto& service = RequireModelService<NativeModelTextureDictionaryAccess>("DE stock player model requires the texture-dictionary service");

        const auto before = ReadStockInterface(owner, NativeModelIndex());
        if (!before)
            throw std::runtime_error("DE stock player model metadata is absent");
        NativeModelTextureDictionaryObservation observation{};
        RequireServiceResult(service.ReadModelTextureDictionary(NativeModelIndex(), observation), "texture-dictionary read");
        VerifySameAllocation(observation.allocation, before, "texture-dictionary read");
        return observation;
    }

    NativeModelPedVoiceObservation CModelInfoStockPlayerDE::ReadPedVoice()
    {
        auto& service = RequireModelService<NativeModelPedVoiceAccess>("DE stock player model requires the ped-voice service");

        const auto before = ReadStockInterface(owner, NativeModelIndex());
        if (!before)
            throw std::runtime_error("DE stock player model metadata is absent");
        NativeModelPedVoiceObservation observation{};
        RequireServiceResult(service.ReadModelPedVoice(NativeModelIndex(), observation), "ped-voice read");
        VerifySameAllocation(observation.allocation, before, "ped-voice read");
        return observation;
    }

    void CModelInfoStockPlayerDE::ForgetStaleTextureDefault(const NativeModelAllocationIdentity& allocation)
    {
        if (originalTextureDictionary && !SameModelAllocation(originalTextureDictionary->allocation, allocation))
            originalTextureDictionary.reset();
    }

    unsigned short CModelInfoStockPlayerDE::GetTextureDictionaryID()
    {
        Operation  operation(operationActive);
        const auto observation = ReadTextureDictionary();
        ForgetStaleTextureDefault(observation.allocation);
        return observation.dictionary;
    }

    void CModelInfoStockPlayerDE::SetTextureDictionaryID(unsigned short dictionary)
    {
        Operation  operation(operationActive);
        const auto observation = ReadTextureDictionary();
        ForgetStaleTextureDefault(observation.allocation);

        auto& service = RequireModelService<NativeModelTextureDictionaryAccess>("DE stock player model requires the texture-dictionary service");
        RequireServiceResult(service.SetModelTextureDictionary(NativeModelIndex(), observation, dictionary), "texture-dictionary update");
        // A refused first transfer owns no reset. Once acknowledged, keep
        // the old dictionary even if the following readback is unavailable.
        if (!originalTextureDictionary)
            originalTextureDictionary = observation;

        const auto after = ReadTextureDictionary();
        if (!SameModelAllocation(observation.allocation, after.allocation))
        {
            ForgetStaleTextureDefault(after.allocation);
            throw std::runtime_error("DE stock player model allocation changed during texture-dictionary update");
        }
        VerifySameAllocation(observation.allocation, observation.allocation.modelAddress, "texture-dictionary update");
        if (after.dictionary != dictionary)
            throw std::runtime_error("DE stock player model texture-dictionary update was not acknowledged");
    }

    void CModelInfoStockPlayerDE::ResetTextureDictionaryID()
    {
        Operation operation(operationActive);
        if (!originalTextureDictionary)
            return;

        const auto observation = ReadTextureDictionary();
        ForgetStaleTextureDefault(observation.allocation);
        if (!originalTextureDictionary)
            return;

        auto&      service = RequireModelService<NativeModelTextureDictionaryAccess>("DE stock player model requires the texture-dictionary service");
        const auto target = originalTextureDictionary->dictionary;
        RequireServiceResult(service.SetModelTextureDictionary(NativeModelIndex(), observation, target), "texture-dictionary reset");

        const auto after = ReadTextureDictionary();
        if (!SameModelAllocation(observation.allocation, after.allocation))
        {
            ForgetStaleTextureDefault(after.allocation);
            throw std::runtime_error("DE stock player model allocation changed during texture-dictionary reset");
        }
        VerifySameAllocation(observation.allocation, observation.allocation.modelAddress, "texture-dictionary reset");
        if (after.dictionary != target)
            throw std::runtime_error("DE stock player model texture-dictionary reset was not acknowledged");
        originalTextureDictionary.reset();
    }

    bool CModelInfoStockPlayerDE::ForceUnload()
    {
        Operation  operation(operationActive);
        const auto before = ReadStockInterface(owner, NativeModelIndex());
        if (!before)
            throw std::runtime_error("DE stock player model metadata is absent");
        auto& service = RequireModelService<NativeModelForceUnloadAccess>("DE stock player model requires the forced-unload service");

        NativeModelAllocationIdentity allocation{};
        bool                          unloaded = false;
        const auto                    cycle = CurrentBackingReference();
        RequireServiceResult(service.ForceUnloadModel(cycle, allocation, unloaded), "forced unload");
        VerifySameAllocation(allocation, before, "forced unload");
        if (cycle.serial != CurrentBackingReference().serial)
            throw std::runtime_error("DE stock player model reference changed during forced unload");
        return unloaded;
    }

    void CModelInfoStockPlayerDE::GetVoice(short* voiceType, short* voice)
    {
        if (!voiceType && !voice)
            return;
        Operation  operation(operationActive);
        const auto observation = ReadPedVoice();
        // Publish only after the provider's complete allocation bookend. Keep
        // Classic's type-then-voice order when callers alias the two outputs.
        if (voiceType)
            *voiceType = observation.type;
        if (voice)
            *voice = observation.firstVoice;
    }

    void CModelInfoStockPlayerDE::SetVoice(short voiceType, short voice)
    {
        Operation  operation(operationActive);
        const auto observation = ReadPedVoice();
        auto&      service = RequireModelService<NativeModelPedVoiceAccess>("DE stock player model requires the ped-voice service");
        RequireServiceResult(service.SetModelPedVoice(NativeModelIndex(), observation, voiceType, voice), "ped-voice update");

        const auto after = ReadPedVoice();
        if (!SameModelAllocation(observation.allocation, after.allocation))
            throw std::runtime_error("DE stock player model allocation changed during ped-voice update");
        VerifySameAllocation(observation.allocation, observation.allocation.modelAddress, "ped-voice update");
        if (after.type != voiceType || after.firstVoice != voice)
            throw std::runtime_error("DE stock player model ped-voice update was not acknowledged");
    }
}
