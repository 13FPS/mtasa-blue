        // This local state models only values and acknowledgments for the
        // controlled fixture. Production owners still resolve a native token
        // and perform the real callbacks and readback themselves.
        CMatrix                 motionMatrix{};
        CVector                 motionPosition{}, motionLinear{}, motionAngular{}, motionCollisionVelocity{}, motionCollisionPosition{};
        CVector                 motionEuler{0.25f, -0.5f, 1.0f};
        eEntityStatus           motionEntityStatus = STATUS_PLAYER;
        float                   motionBuoyancy = 4.5f, motionDamageImpulse = 9.25f, motionLighting = 0.75f;
        std::uintptr_t          motionDamagedEntity = 0x1234;
        std::uint32_t           motionCollisionFlags = 0x55;
        bool                    motionMatrixPresent = true, motionIgnoreWrites = false, motionAcknowledgeIgnoredWrites = false;
        int                     motionEulerUnknown{};
        unsigned                motionCalls{}, motionControlCalls{}, motionCollisionCalls{}, motionMovingListCalls{}, motionBoatFixCalls{};
        NativePedReferenceToken motionObserved{};
        std::string             motionOrder;
        std::function<void()>   onMotionCall;

        ClockResult BeginMotion(const NativePedReferenceToken& selected) noexcept
        {
            ++motionCalls;
            motionObserved = selected;
            return Admit(selected);
        }
        ClockResult FinishMotion(const NativePedReferenceToken& selected, char phase) noexcept
        {
            motionOrder += phase;
            if (onMotionCall)
            {
                auto callback = std::move(onMotionCall);
                callback();
            }
            return Admit(selected);
        }
        static bool MotionSameVector(const CVector& first, const CVector& second) noexcept
        {
            return first.fX == second.fX && first.fY == second.fY && first.fZ == second.fZ;
        }
        static bool MotionSameMatrix(const CMatrix& first, const CMatrix& second) noexcept
        {
            return MotionSameVector(first.vRight, second.vRight) && MotionSameVector(first.vFront, second.vFront) && MotionSameVector(first.vUp, second.vUp) &&
                   MotionSameVector(first.vPos, second.vPos);
        }
        ClockResult MotionWriteback(bool matches) const noexcept
        {
            return matches || (motionIgnoreWrites && motionAcknowledgeIgnoredWrites) ? ClockResult::Ok : ClockResult::WriteFailure;
        }

        ClockResult ReadReferencedPedEntityStatus(const NativePedReferenceToken& selected, eEntityStatus& result) noexcept override
        {
            const auto admitted = BeginMotion(selected);
            if (admitted != ClockResult::Ok)
                return admitted;
            result = motionEntityStatus;
            return FinishMotion(selected, 's');
        }
        ClockResult WriteReferencedPedEntityStatus(const NativePedReferenceToken& selected, eEntityStatus requested) noexcept override
        {
            const auto admitted = BeginMotion(selected);
            if (admitted != ClockResult::Ok)
                return admitted;
            if (!motionIgnoreWrites)
                motionEntityStatus = requested;
            const auto result = FinishMotion(selected, 'S');
            if (result != ClockResult::Ok)
                return result;
            return MotionWriteback(!motionIgnoreWrites && motionEntityStatus == requested);
        }
        ClockResult ReadReferencedPedBuoyancyConstant(const NativePedReferenceToken& selected, float& result) noexcept override
        {
            const auto admitted = BeginMotion(selected);
            if (admitted != ClockResult::Ok)
                return admitted;
            result = motionBuoyancy;
            return FinishMotion(selected, 'b');
        }
        ClockResult WriteReferencedPedBuoyancyConstant(const NativePedReferenceToken& selected, float requested) noexcept override
        {
            const auto admitted = BeginMotion(selected);
            if (admitted != ClockResult::Ok)
                return admitted;
            if (!motionIgnoreWrites)
                motionBuoyancy = requested;
            const auto result = FinishMotion(selected, 'B');
            if (result != ClockResult::Ok)
                return result;
            return MotionWriteback(!motionIgnoreWrites && motionBuoyancy == requested);
        }
        ClockResult ReadReferencedPedDamageImpulseMagnitude(const NativePedReferenceToken& selected, float& result) noexcept override
        {
            const auto admitted = BeginMotion(selected);
            if (admitted != ClockResult::Ok)
                return admitted;
            result = motionDamageImpulse;
            return FinishMotion(selected, 'd');
        }
        ClockResult WriteReferencedPedDamageImpulseMagnitude(const NativePedReferenceToken& selected, float requested) noexcept override
        {
            const auto admitted = BeginMotion(selected);
            if (admitted != ClockResult::Ok)
                return admitted;
            if (!motionIgnoreWrites)
                motionDamageImpulse = requested;
            const auto result = FinishMotion(selected, 'D');
            if (result != ClockResult::Ok)
                return result;
            return MotionWriteback(!motionIgnoreWrites && motionDamageImpulse == requested);
        }
        ClockResult ReadReferencedPedLighting(const NativePedReferenceToken& selected, float& result) noexcept override
        {
            const auto admitted = BeginMotion(selected);
            if (admitted != ClockResult::Ok)
                return admitted;
            result = motionLighting;
            return FinishMotion(selected, 'l');
        }
        ClockResult WriteReferencedPedLighting(const NativePedReferenceToken& selected, float requested) noexcept override
        {
            const auto admitted = BeginMotion(selected);
            if (admitted != ClockResult::Ok)
                return admitted;
            if (!motionIgnoreWrites)
                motionLighting = requested;
            const auto result = FinishMotion(selected, 'L');
            if (result != ClockResult::Ok)
                return result;
            return MotionWriteback(!motionIgnoreWrites && motionLighting == requested);
        }
        ClockResult SetReferencedPedMatrix(const NativePedReferenceToken& selected, const CMatrix& matrix, bool& placementCommitted) noexcept override
        {
            placementCommitted = false;
            const auto admitted = BeginMotion(selected);
            if (admitted != ClockResult::Ok)
                return admitted;
            if (!motionMatrixPresent)
                return Admit(selected);
            if (!motionIgnoreWrites)
            {
                motionMatrix = matrix;
                motionPosition = matrix.vPos;
                placementCommitted = true;
            }
            const auto result = FinishMotion(selected, 'M');
            if (result != ClockResult::Ok)
                return result;
            return placementCommitted && MotionSameMatrix(motionMatrix, matrix) ? ClockResult::Ok : ClockResult::WriteFailure;
        }
        ClockResult ConvertReferencedPedMatrixFromEulerAngles(const NativePedReferenceToken& selected, float x, float y, float z, int unknown,
                                                              bool& converted) noexcept override
        {
            converted = false;
            const auto admitted = BeginMotion(selected);
            if (admitted != ClockResult::Ok)
                return admitted;
            if (!motionMatrixPresent)
                return Admit(selected);
            if (!motionIgnoreWrites)
            {
                motionEuler = CVector(x, y, z);
                motionEulerUnknown = unknown;
                converted = true;
            }
            const auto result = FinishMotion(selected, 'e');
            if (result != ClockResult::Ok)
                return result;
            return converted && motionEuler.fX == x && motionEuler.fY == y && motionEuler.fZ == z && motionEulerUnknown == unknown ? ClockResult::Ok
                                                                                                                                   : ClockResult::WriteFailure;
        }
        ClockResult ConvertReferencedPedMatrixToEulerAngles(const NativePedReferenceToken& selected, int unknown, CVector& result,
                                                            bool& converted) noexcept override
        {
            converted = false;
            const auto admitted = BeginMotion(selected);
            if (admitted != ClockResult::Ok)
                return admitted;
            if (!motionMatrixPresent)
                return Admit(selected);
            result = motionEuler;
            motionEulerUnknown = unknown;
            converted = true;
            return FinishMotion(selected, 'E');
        }
        ClockResult ResetReferencedPedLastDamage(const NativePedReferenceToken& selected) noexcept override
        {
            const auto admitted = BeginMotion(selected);
            if (admitted != ClockResult::Ok)
                return admitted;
            if (!motionIgnoreWrites)
            {
                motionDamageImpulse = 0.f;
                motionDamagedEntity = 0;
            }
            const auto result = FinishMotion(selected, 'R');
            if (result != ClockResult::Ok)
                return result;
            return motionIgnoreWrites || motionDamageImpulse != 0.f || motionDamagedEntity ? ClockResult::WriteFailure : ClockResult::Ok;
        }
        ClockResult ResetReferencedPedPhysicsCollisionState(const NativePedReferenceToken& selected) noexcept override
        {
            const auto admitted = BeginMotion(selected);
            if (admitted != ClockResult::Ok)
                return admitted;
            if (!motionIgnoreWrites)
            {
                motionCollisionFlags = 0;
                motionDamageImpulse = 0.f;
                motionCollisionVelocity = CVector();
                motionCollisionPosition = CVector();
            }
            const auto result = FinishMotion(selected, 'C');
            if (result != ClockResult::Ok)
                return result;
            return motionIgnoreWrites || motionCollisionFlags || motionDamageImpulse != 0.f || !MotionSameVector(motionCollisionVelocity, CVector()) ||
                           !MotionSameVector(motionCollisionPosition, CVector())
                       ? ClockResult::WriteFailure
                       : ClockResult::Ok;
        }
        ClockResult ProcessReferencedPedControl(const NativePedReferenceToken& selected) noexcept override
        {
            const auto admitted = BeginMotion(selected);
            if (admitted != ClockResult::Ok)
                return admitted;
            ++motionControlCalls;
            return FinishMotion(selected, 't');
        }
        ClockResult ProcessReferencedPedCollision(const NativePedReferenceToken& selected) noexcept override
        {
            const auto admitted = BeginMotion(selected);
            if (admitted != ClockResult::Ok)
                return admitted;
            ++motionCollisionCalls;
            return FinishMotion(selected, 'q');
        }
        ClockResult AddReferencedPedToMovingList(const NativePedReferenceToken& selected) noexcept override
        {
            const auto admitted = BeginMotion(selected);
            if (admitted != ClockResult::Ok)
                return admitted;
            ++motionMovingListCalls;
            return FinishMotion(selected, 'g');
        }
        ClockResult FixReferencedPedBoatOrientation(const NativePedReferenceToken& selected) noexcept override
        {
            const auto admitted = BeginMotion(selected);
            if (admitted != ClockResult::Ok)
                return admitted;
            ++motionBoatFixCalls;
            return FinishMotion(selected, 'f');
        }
        ClockResult ReadReferencedPedTransform(const NativePedReferenceToken& selected, NativePedTransformReader::Value& result) noexcept override
        {
            const auto admitted = BeginMotion(selected);
            if (admitted != ClockResult::Ok)
                return admitted;
            result.ped = value;
            result.matrix = motionMatrixPresent ? 1 : 0;
            result.positionAddress = reinterpret_cast<std::uintptr_t>(&motionPosition);
            result.position = motionPosition;
            result.velocity = motionLinear;
            result.matrixRows[0] = motionMatrix.vRight;
            result.matrixRows[1] = motionMatrix.vFront;
            result.matrixRows[2] = motionMatrix.vUp;
            result.matrixRows[3] = motionMatrix.vPos;
            return FinishMotion(selected, 'o');
        }
        ClockResult BorrowReferencedPedPosition(const NativePedReferenceToken& selected, CVector*& result) noexcept override
        {
            const auto admitted = BeginMotion(selected);
            if (admitted != ClockResult::Ok)
                return admitted;
            result = &motionPosition;
            return FinishMotion(selected, 'p');
        }
        ClockResult ReadReferencedPedVelocity(const NativePedReferenceToken& selected, NativePedVelocityKind kind, CVector& result) noexcept override
        {
            const auto admitted = BeginMotion(selected);
            if (admitted != ClockResult::Ok)
                return admitted;
            result = kind == NativePedVelocityKind::Linear ? motionLinear : motionAngular;
            return FinishMotion(selected, 'v');
        }
        ClockResult SetReferencedPedPosition(const NativePedReferenceToken& selected, const CVector& requested) noexcept override
        {
            const auto admitted = BeginMotion(selected);
            if (admitted != ClockResult::Ok)
                return admitted;
            if (!motionIgnoreWrites)
            {
                motionPosition = requested;
                if (motionMatrixPresent)
                    motionMatrix.vPos = requested;
            }
            const auto result = FinishMotion(selected, 'P');
            if (result != ClockResult::Ok)
                return result;
            return motionIgnoreWrites || !MotionSameVector(motionPosition, requested) ? ClockResult::WriteFailure : ClockResult::Ok;
        }
        ClockResult SetReferencedPedVelocity(const NativePedReferenceToken& selected, NativePedVelocityKind kind, const CVector& velocity) noexcept override
        {
            const auto admitted = BeginMotion(selected);
            if (admitted != ClockResult::Ok)
                return admitted;
            CVector* destination = kind == NativePedVelocityKind::Linear ? &motionLinear : &motionAngular;
            if (!motionIgnoreWrites)
                *destination = velocity;
            const auto result = FinishMotion(selected, kind == NativePedVelocityKind::Angular ? 'A' : 'L');
            if (result != ClockResult::Ok)
                return result;
            return motionIgnoreWrites || !MotionSameVector(*destination, velocity) ? ClockResult::WriteFailure : ClockResult::Ok;
        }
