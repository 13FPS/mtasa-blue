        NativePedReferenceToken    peerToken{};
        NativePedPoolReader::Value peerValue{};
        PlayerPeer                 damageSource{};
        PlayerAttachment           attachment{};
        unsigned                   attachmentWrites{}, detachCalls{}, speechCalls{}, audioCalls{}, removals{};
        std::uint32_t              itemSlot{}, removedModel{};
        std::uint8_t               removedBone{}, removedDirection{255};
        bool                       burning{}, wearing{}, vehicleTest{}, ignoreEffect{}, pedDetach{}, corruptAttachment{};
        std::function<void()>      duringCollect;
        ClockResult                RecheckPedPoolHandle(const NativePedPoolReader::Value& selected) noexcept override
        {
            if (peerToken.version && selected.handle == peerValue.handle && selected.nativePed == peerValue.nativePed)
                return status;
            return Owner::RecheckPedPoolHandle(selected);
        }
        ClockResult ResolvePedReference(const NativePedReferenceToken& selected, NativePedPoolReader::Value& output) noexcept override
        {
            if (peerToken.version && Same(selected, peerToken))
            {
                output = peerValue;
                return status;
            }
            return Owner::ResolvePedReference(selected, output);
        }

        ClockResult IdentifyNonPedPeer(Token, CPools&, CEntity&, std::uint64_t&) noexcept override { return ClockResult::NotInitialized; }

        ClockResult ReadPlayerDamageSource(Token selected, PlayerPeer& source) noexcept override
        {
            source = damageSource;
            return Admit(selected);
        }

        ClockResult WritePlayerDamageSource(Token selected, PlayerPeer source) noexcept override
        {
            damageSource = source;
            return Admit(selected);
        }

        ClockResult ReadPlayerAttachment(Token selected, PlayerAttachment& output) noexcept override
        {
            output = attachment;
            return Admit(selected);
        }

        ClockResult WritePlayerAttachment(Token selected, PlayerPeer expected, const PlayerAttachment& next) noexcept override
        {
            if (expected != attachment.parent)
                return ClockResult::BindingChanged;
            ++attachmentWrites;
            if (!ignoreEffect)
                attachment = next;
            return Admit(selected);
        }

        ClockResult DetachPlayer(Token selected, PlayerPeer expected, const CVector&, bool, bool pedOnly) noexcept override
        {
            if (expected != attachment.parent || !expected.entity)
                return ClockResult::BindingChanged;
            ++detachCalls;
            pedDetach = pedOnly;
            attachment = {};
            return Admit(selected);
        }

        ClockResult ReadPlayerVehicle(Token selected, CPools&, CVehicle*& output) noexcept override
        {
            output = nullptr;
            return Admit(selected);
        }
        ClockResult ReadPlayerTargetObject(Token selected, CEntitySAInterface*& output) noexcept override
        {
            output = nullptr;
            return Admit(selected);
        }
        ClockResult ReadPedWearingGoggles(Token selected, bool& output) noexcept override
        {
            output = wearing;
            return Admit(selected);
        }
        ClockResult ReadPedOnFire(Token selected, bool& output) noexcept override
        {
            output = burning;
            return Admit(selected);
        }
        ClockResult ReadPlayerVehicleTest(Token selected, bool& output) noexcept override
        {
            output = vehicleTest;
            return Admit(selected);
        }
        ClockResult ChangePlayerEffect(Token selected, PlayerEffect property, bool enabled, bool& applied) noexcept override
        {
            applied = true;
            if (!ignoreEffect)
            {
                switch (property)
                {
                    case PlayerEffect::Fire:
                        burning = enabled;
                        break;
                    case PlayerEffect::Goggles:
                        wearing = enabled;
                        break;
                    case PlayerEffect::InVehicleTest:
                        vehicleTest = enabled;
                        break;
                }
            }
            return Admit(selected);
        }
        ClockResult RemovePlayerItemModel(Token selected, std::uint32_t model) noexcept override
        {
            removedModel = model;
            return Admit(selected);
        }
        ClockResult SelectPlayerItemSlot(Token selected, std::uint32_t slot) noexcept override
        {
            if (!ignoreEffect)
                itemSlot = slot;
            return Admit(selected);
        }
        ClockResult ReadPedCurrentWeaponSlot(Token selected, std::uint32_t& slot) noexcept override
        {
            slot = itemSlot;
            return Admit(selected);
        }
        ClockResult RemovePlayerBodyPart(Token selected, std::uint8_t bone, std::uint8_t direction) noexcept override
        {
            ++removals;
            removedBone = bone;
            removedDirection = direction;
            return Admit(selected);
        }
        ClockResult EmitPlayerItemSound(Token selected, EPedWeaponAudioEventType) noexcept override
        {
            ++audioCalls;
            return Admit(selected);
        }
        ClockResult CollectPlayerAttachments(Token selected, std::vector<SSatchelsData>& output) noexcept override
        {
            if (corruptAttachment)
                output.emplace_back(nullptr, nullptr, nullptr);
            if (duringCollect)
                std::exchange(duringCollect, {})();
            return Admit(selected);
        }
        ClockResult SpeakAsPlayer(Token selected, ePedSpeechContext, float probability) noexcept override
        {
            ++speechCalls;
            return probability == 0.5f ? Admit(selected) : ClockResult::InvalidArgument;
        }
