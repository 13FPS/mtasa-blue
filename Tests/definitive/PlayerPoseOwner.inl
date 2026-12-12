        static constexpr std::size_t                             PlayerPoseBoneCapacity = 256;
        std::array<bool, PlayerPoseBoneCapacity>                 poseBonePresent{};
        std::array<RwMatrix, PlayerPoseBoneCapacity>             poseBoneMatrices{};
        std::array<PlayerBoneQuaternion, PlayerPoseBoneCapacity> poseBoneRotations{};
        std::array<std::uintptr_t, 64>                           poseFrames{}, poseLTMs{};
        std::array<void*, 64>                                    poseNodes{};
        bool                                                     poseDistanceFade{}, poseScaleHasClump = true, poseHasClump = true, poseHasHierarchy = true;
        bool                                                     poseDontUpdateHierarchy{}, poseSafeFallback{}, poseIgnoreScale{};
        int                                                      poseVisibilityResult = 1;
        bool                                                     poseVisible{};
        CVector            poseScale{1.0f, 1.0f, 1.0f}, posePedBonePosition{}, poseTransformedBonePosition{}, poseSafePosition{};
        CPedIKSAInterface* poseIKInterface{};
        std::uint32_t      poseAlpha{};
        unsigned           poseUpdates{}, poseLightingCalls{}, poseRenderCalls{}, poseBoneMatrixUpdates{}, poseBonePositionWrites{}, poseBoneRotationWrites{};
        unsigned poseScaleCalls{}, poseVisibilityReads{}, poseFrameReads{}, poseLTMReads{}, poseAlphaWrites{}, poseIKReads{}, poseNodeReads{}, poseIKCreates{},
            poseIKDestructions{};
        ClockResult           poseEffect = ClockResult::Ok;
        std::function<void()> poseOnCall;

        struct PlayerPoseIK final : CPedIK
        {
            explicit PlayerPoseIK(unsigned& count) : destructionCounter(&count) {}
            ~PlayerPoseIK() override { ++*destructionCounter; }
            DWORD     flags{};
            unsigned* destructionCounter{};
            void      SetFlag(DWORD flag) override { flags |= flag; }
            void      ClearFlag(DWORD flag) override { flags &= ~flag; }
            bool      IsFlagSet(DWORD flag) override { return (flags & flag) != 0; }
            void      RotateTorso(void*, LimbOrientation*, bool) override {}
        };

        bool PoseBoneIndex(eBone bone, std::size_t& index) const noexcept
        {
            const auto boneIndex = static_cast<std::int32_t>(bone);
            if (boneIndex < 0 || static_cast<std::size_t>(boneIndex) >= PlayerPoseBoneCapacity)
                return false;
            index = static_cast<std::size_t>(boneIndex);
            return true;
        }
        ClockResult PoseAdmit(const NativePedReferenceToken& selected) const noexcept
        {
            if (!Same(selected, token))
                return ClockResult::OwnerConflict;
            if (status != ClockResult::Ok)
                return status;
            if (localAddress != value.nativePed)
                return ClockResult::BindingChanged;
            return poseEffect;
        }
        void PoseCallback() noexcept
        {
            if (!poseOnCall)
                return;
            auto callback = std::move(poseOnCall);
            try
            {
                callback();
            }
            catch (...)
            {
                poseEffect = ClockResult::WriteFailure;
            }
        }
        ClockResult UpdatePlayerRpHAnim(const NativePedReferenceToken& selected) noexcept override
        {
            ++poseUpdates;
            poseDontUpdateHierarchy = false;
            PoseCallback();
            return PoseAdmit(selected);
        }
        ClockResult SetPlayerScaleInternal(const NativePedReferenceToken& selected, const CVector& scale, bool& applied) noexcept override
        {
            ++poseScaleCalls;
            applied = poseScaleHasClump;
            if (applied && !poseIgnoreScale)
                poseScale = scale;
            PoseCallback();
            return PoseAdmit(selected);
        }
        ClockResult SetupPlayerLighting(const NativePedReferenceToken& selected) noexcept override
        {
            ++poseLightingCalls;
            PoseCallback();
            return PoseAdmit(selected);
        }
        ClockResult RenderPlayer(const NativePedReferenceToken& selected) noexcept override
        {
            ++poseRenderCalls;
            PoseCallback();
            return PoseAdmit(selected);
        }
        ClockResult ReadPlayerFullyVisible(const NativePedReferenceToken& selected, bool& visible) noexcept override
        {
            ++poseVisibilityReads;
            visible = !poseDistanceFade && poseVisibilityResult == 1;
            PoseCallback();
            return PoseAdmit(selected);
        }
        ClockResult ReadPlayerFrame(const NativePedReferenceToken& selected, int id, RwFrame*& frame) noexcept override
        {
            ++poseFrameReads;
            frame = id >= 0 && static_cast<std::size_t>(id) < poseFrames.size() ? reinterpret_cast<RwFrame*>(poseFrames[id]) : nullptr;
            PoseCallback();
            return PoseAdmit(selected);
        }
        ClockResult ReadPlayerLTM(const NativePedReferenceToken& selected, int id, RwMatrix*& matrix) noexcept override
        {
            ++poseLTMReads;
            matrix = id >= 0 && static_cast<std::size_t>(id) < poseLTMs.size() ? reinterpret_cast<RwMatrix*>(poseLTMs[id]) : nullptr;
            PoseCallback();
            return PoseAdmit(selected);
        }
        ClockResult WritePlayerAlpha(const NativePedReferenceToken& selected, std::uint32_t alpha) noexcept override
        {
            ++poseAlphaWrites;
            poseAlpha = alpha;
            PoseCallback();
            return PoseAdmit(selected);
        }
        ClockResult ReadPlayerBoneRwMatrix(const NativePedReferenceToken& selected, eBone bone, RwMatrix*& matrix) noexcept override
        {
            std::size_t index{};
            matrix = PoseBoneIndex(bone, index) && poseBonePresent[index] ? &poseBoneMatrices[index] : nullptr;
            PoseCallback();
            return PoseAdmit(selected);
        }
        ClockResult WritePlayerBoneMatrix(const NativePedReferenceToken& selected, eBone bone, const CMatrix& matrix, bool& applied) noexcept override
        {
            std::size_t index{};
            applied = PoseBoneIndex(bone, index) && poseBonePresent[index];
            if (applied)
            {
                auto& destination = poseBoneMatrices[index];
                destination.right = {matrix.vRight.fX, matrix.vRight.fY, matrix.vRight.fZ};
                destination.at = {matrix.vFront.fX, matrix.vFront.fY, matrix.vFront.fZ};
                destination.up = {matrix.vUp.fX, matrix.vUp.fY, matrix.vUp.fZ};
                destination.pos = {matrix.vPos.fX, matrix.vPos.fY, matrix.vPos.fZ};
                ++poseBoneMatrixUpdates;
            }
            PoseCallback();
            return PoseAdmit(selected);
        }
        ClockResult ReadPlayerBonePosition(const NativePedReferenceToken& selected, eBone bone, CVector& outputPosition, bool& found) noexcept override
        {
            std::size_t index{};
            found = PoseBoneIndex(bone, index) && poseBonePresent[index];
            if (found)
            {
                const auto& native = poseBoneMatrices[index].pos;
                outputPosition = CVector(native.x, native.y, native.z);
            }
            PoseCallback();
            return PoseAdmit(selected);
        }
        ClockResult WritePlayerBonePosition(const NativePedReferenceToken& selected, eBone bone, const CVector& requestedPosition,
                                            bool& applied) noexcept override
        {
            std::size_t index{};
            applied = PoseBoneIndex(bone, index) && poseBonePresent[index];
            if (applied)
            {
                if (!poseDontUpdateHierarchy)
                {
                    ++poseUpdates;
                    poseDontUpdateHierarchy = true;
                }
                auto& native = poseBoneMatrices[index].pos;
                native.x = requestedPosition.fX;
                native.y = requestedPosition.fY;
                native.z = requestedPosition.fZ;
                ++poseBonePositionWrites;
            }
            PoseCallback();
            return PoseAdmit(selected);
        }
        ClockResult ReadPlayerBoneRotation(const NativePedReferenceToken& selected, eBone bone, PlayerBoneQuaternion& rotation, bool& found) noexcept override
        {
            std::size_t index{};
            found = PoseBoneIndex(bone, index) && poseBonePresent[index];
            if (found)
                rotation = poseBoneRotations[index];
            PoseCallback();
            return PoseAdmit(selected);
        }
        ClockResult WritePlayerBoneRotation(const NativePedReferenceToken& selected, eBone bone, const PlayerBoneQuaternion& rotation,
                                            bool& applied) noexcept override
        {
            std::size_t index{};
            applied = PoseBoneIndex(bone, index) && poseBonePresent[index];
            if (applied)
            {
                poseBoneRotations[index] = rotation;
                poseDontUpdateHierarchy = false;
                ++poseBoneRotationWrites;
            }
            PoseCallback();
            return PoseAdmit(selected);
        }
        ClockResult ReadPlayerPedBonePosition(const NativePedReferenceToken& selected, eBone, CVector& outputPosition) noexcept override
        {
            if (poseHasClump)
                outputPosition = poseSafeFallback ? poseSafePosition : posePedBonePosition;
            PoseCallback();
            return PoseAdmit(selected);
        }
        ClockResult ReadPlayerTransformedBonePosition(const NativePedReferenceToken& selected, eBone, CVector& outputPosition) noexcept override
        {
            if (poseHasClump && poseHasHierarchy)
                outputPosition = poseSafeFallback ? poseSafePosition : poseTransformedBonePosition;
            PoseCallback();
            return PoseAdmit(selected);
        }
        ClockResult ReadPlayerPedIKInterface(const NativePedReferenceToken& selected, CPedIKSAInterface*& output) noexcept override
        {
            ++poseIKReads;
            output = poseIKInterface;
            PoseCallback();
            return PoseAdmit(selected);
        }
        ClockResult ReadPlayerPedNodeInterface(const NativePedReferenceToken& selected, std::int32_t nodeId, void*& output) noexcept override
        {
            ++poseNodeReads;
            output = nodeId >= 0 && static_cast<std::size_t>(nodeId) < poseNodes.size() ? poseNodes[nodeId] : nullptr;
            PoseCallback();
            return PoseAdmit(selected);
        }
        ClockResult CreatePlayerPedIK(const NativePedReferenceToken& selected, std::unique_ptr<CPedIK>& ik) noexcept override
        {
            ++poseIKCreates;
            try
            {
                ik = std::make_unique<PlayerPoseIK>(poseIKDestructions);
            }
            catch (...)
            {
                return ClockResult::WriteFailure;
            }
            PoseCallback();
            return PoseAdmit(selected);
        }
