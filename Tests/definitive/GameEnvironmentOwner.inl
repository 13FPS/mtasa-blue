        static constexpr std::size_t                  EnvironmentBooleanCount = static_cast<std::size_t>(NativeGameEnvironmentBoolean::Count);
        std::array<bool, EnvironmentBooleanCount>     environmentBooleans{};
        std::array<unsigned, EnvironmentBooleanCount> environmentBooleanReads{}, environmentBooleanWrites{};
        std::uint8_t                                  environmentBlurLevel{};
        float                                         environmentGravity{};
        ClockResult                                   environmentReadStatus = ClockResult::Ok;
        ClockResult                                   environmentWriteStatus = ClockResult::Ok;
        ClockResult                                   environmentBlurReadStatus = ClockResult::Ok;
        ClockResult                                   environmentBlurWriteStatus = ClockResult::Ok;
        ClockResult                                   environmentGravityWriteStatus = ClockResult::Ok;
        bool                                          retireDuringEnvironmentRead{}, retireDuringEnvironmentWrite{}, retireDuringEnvironmentBlurRead{};
        bool                                          retireDuringEnvironmentBlurWrite{}, retireDuringEnvironmentGravityWrite{};
        bool                                          omitEnvironmentBooleanRead{}, omitEnvironmentBooleanReadback{};
        bool                                          overrideEnvironmentBooleanReadback{}, environmentBooleanReadback{};
        std::function<void()>                         onEnvironmentBoolean, onEnvironmentBlurRead, onEnvironmentBlurWrite, onEnvironmentGravityWrite;

        ClockResult ReadBoolean(std::uint64_t generation, NativeGameEnvironmentBoolean property, NativeGameEnvironmentValue<bool>& output) noexcept override
        {
            const auto index = static_cast<std::size_t>(property);
            if (index >= EnvironmentBooleanCount)
                return ClockResult::InvalidArgument;
            ++environmentBooleanReads[index];
            if (!generation || generation != current.generation)
                return ClockResult::OwnerConflict;
            output = {!omitEnvironmentBooleanRead, environmentBooleans[index]};
            if (retireDuringEnvironmentRead)
            {
                retireDuringEnvironmentRead = false;
                ++current.generation;
            }
            if (auto callback = std::exchange(onEnvironmentBoolean, {}))
                callback();
            return environmentReadStatus;
        }

        ClockResult SetBoolean(std::uint64_t generation, NativeGameEnvironmentBoolean property, bool value,
                               NativeGameEnvironmentValue<bool>& readback) noexcept override
        {
            const auto index = static_cast<std::size_t>(property);
            if (index >= EnvironmentBooleanCount)
                return ClockResult::InvalidArgument;
            ++environmentBooleanWrites[index];
            if (!generation || generation != current.generation)
                return ClockResult::OwnerConflict;
            if (environmentWriteStatus != ClockResult::Ok)
                return environmentWriteStatus;
            environmentBooleans[index] = value;
            readback = {!omitEnvironmentBooleanReadback, overrideEnvironmentBooleanReadback ? environmentBooleanReadback : environmentBooleans[index]};
            if (retireDuringEnvironmentWrite)
            {
                retireDuringEnvironmentWrite = false;
                ++current.generation;
            }
            if (auto callback = std::exchange(onEnvironmentBoolean, {}))
                callback();
            return ClockResult::Ok;
        }

        ClockResult ReadBlurLevel(std::uint64_t generation, NativeGameEnvironmentValue<std::uint8_t>& output) noexcept override
        {
            if (!generation || generation != current.generation)
                return ClockResult::OwnerConflict;
            output = {true, environmentBlurLevel};
            if (retireDuringEnvironmentBlurRead)
            {
                retireDuringEnvironmentBlurRead = false;
                ++current.generation;
            }
            if (auto callback = std::exchange(onEnvironmentBlurRead, {}))
                callback();
            return environmentBlurReadStatus;
        }

        ClockResult SetBlurLevel(std::uint64_t generation, std::uint8_t value, NativeGameEnvironmentValue<std::uint8_t>& readback) noexcept override
        {
            if (!generation || generation != current.generation)
                return ClockResult::OwnerConflict;
            if (environmentBlurWriteStatus != ClockResult::Ok)
                return environmentBlurWriteStatus;
            environmentBlurLevel = value;
            readback = {true, environmentBlurLevel};
            if (retireDuringEnvironmentBlurWrite)
            {
                retireDuringEnvironmentBlurWrite = false;
                ++current.generation;
            }
            if (auto callback = std::exchange(onEnvironmentBlurWrite, {}))
                callback();
            return ClockResult::Ok;
        }

        ClockResult SetGravity(std::uint64_t generation, float value, NativeGameEnvironmentValue<float>& readback) noexcept override
        {
            if (!generation || generation != current.generation)
                return ClockResult::OwnerConflict;
            if (environmentGravityWriteStatus != ClockResult::Ok)
                return environmentGravityWriteStatus;
            environmentGravity = value;
            readback = {true, environmentGravity};
            if (retireDuringEnvironmentGravityWrite)
            {
                retireDuringEnvironmentGravityWrite = false;
                ++current.generation;
            }
            if (auto callback = std::exchange(onEnvironmentGravityWrite, {}))
                callback();
            return ClockResult::Ok;
        }
