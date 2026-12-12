            {
                struct BooleanCase
                {
                    NativeGameEnvironmentBoolean property;
                    bool (*read)(CGame&);
                    void (*write)(CGame&, bool);
                };
                const std::array<BooleanCase, 14> cases{{
                    {NativeGameEnvironmentBoolean::RandomFoliage, [](CGame& value) { return value.IsRandomFoliageEnabled(); },
                     [](CGame& value, bool enabled) { value.SetRandomFoliageEnabled(enabled); }},
                    {NativeGameEnvironmentBoolean::MoonEasterEgg, [](CGame& value) { return value.IsMoonEasterEggEnabled(); },
                     [](CGame& value, bool enabled) { value.SetMoonEasterEggEnabled(enabled); }},
                    {NativeGameEnvironmentBoolean::ExtraAirResistance, [](CGame& value) { return value.IsExtraAirResistanceEnabled(); },
                     [](CGame& value, bool enabled) { value.SetExtraAirResistanceEnabled(enabled); }},
                    {NativeGameEnvironmentBoolean::UnderWorldWarp, [](CGame& value) { return value.IsUnderWorldWarpEnabled(); },
                     [](CGame& value, bool enabled) { value.SetUnderWorldWarpEnabled(enabled); }},
                    {NativeGameEnvironmentBoolean::VehicleSunGlare, [](CGame& value) { return value.IsVehicleSunGlareEnabled(); },
                     [](CGame& value, bool enabled) { value.SetVehicleSunGlareEnabled(enabled); }},
                    {NativeGameEnvironmentBoolean::CoronaZTest, [](CGame& value) { return value.IsCoronaZTestEnabled(); },
                     [](CGame& value, bool enabled) { value.SetCoronaZTestEnabled(enabled); }},
                    {NativeGameEnvironmentBoolean::WaterCreatures, [](CGame& value) { return value.IsWaterCreaturesEnabled(); },
                     [](CGame& value, bool enabled) { value.SetWaterCreaturesEnabled(enabled); }},
                    {NativeGameEnvironmentBoolean::BurnFlippedCars, [](CGame& value) { return value.IsBurnFlippedCarsEnabled(); },
                     [](CGame& value, bool enabled) { value.SetBurnFlippedCarsEnabled(enabled); }},
                    {NativeGameEnvironmentBoolean::FireballDestruct, [](CGame& value) { return value.IsFireballDestructEnabled(); },
                     [](CGame& value, bool enabled) { value.SetFireballDestructEnabled(enabled); }},
                    {NativeGameEnvironmentBoolean::ExtendedWaterCannons, [](CGame& value) { return value.IsExtendedWaterCannonsEnabled(); },
                     [](CGame& value, bool enabled) { value.SetExtendedWaterCannonsEnabled(enabled); }},
                    {NativeGameEnvironmentBoolean::RoadSignsText, [](CGame& value) { return value.IsRoadSignsTextEnabled(); },
                     [](CGame& value, bool enabled) { value.SetRoadSignsTextEnabled(enabled); }},
                    {NativeGameEnvironmentBoolean::TunnelWeatherBlend, [](CGame& value) { return value.IsTunnelWeatherBlendEnabled(); },
                     [](CGame& value, bool enabled) { value.SetTunnelWeatherBlendEnabled(enabled); }},
                    {NativeGameEnvironmentBoolean::IgnoreFireState, [](CGame& value) { return value.IsIgnoreFireStateEnabled(); },
                     [](CGame& value, bool enabled) { value.SetIgnoreFireStateEnabled(enabled); }},
                    {NativeGameEnvironmentBoolean::VehicleBurnExplosions, [](CGame& value) { return value.IsVehicleBurnExplosionsEnabled(); },
                     [](CGame& value, bool enabled) { value.SetVehicleBurnExplosionsEnabled(enabled); }},
                }};

                for (std::size_t index = 0; index != cases.size(); ++index)
                {
                    const auto propertyIndex = static_cast<std::size_t>(cases[index].property);
                    const bool expected = (index & 1u) != 0;
                    owner.environmentBooleans[propertyIndex] = expected;
                    Check(cases[index].read(sdk) == expected, "environment boolean getter read the wrong engine property");
                    cases[index].write(sdk, !expected);
                    Check(owner.environmentBooleans[propertyIndex] == !expected && cases[index].read(sdk) == !expected,
                          "environment boolean setter did not apply and read back its engine property");
                }

                bool       nestedReadRefused = false;
                const auto foliageReads = owner.environmentBooleanReads[static_cast<std::size_t>(NativeGameEnvironmentBoolean::RandomFoliage)];
                owner.onEnvironmentBoolean = [&] { nestedReadRefused = Refused([&] { (void)sdk.IsRandomFoliageEnabled(); }); };
                Check(sdk.IsRandomFoliageEnabled() == owner.environmentBooleans[static_cast<std::size_t>(NativeGameEnvironmentBoolean::RandomFoliage)] &&
                          nestedReadRefused &&
                          owner.environmentBooleanReads[static_cast<std::size_t>(NativeGameEnvironmentBoolean::RandomFoliage)] == foliageReads + 1,
                      "environment property callback allowed reentrant access");

                owner.environmentReadStatus = ClockResult::Busy;
                Check(Refused([&] { (void)sdk.IsRandomFoliageEnabled(); }), "failed environment read was reported as a value");
                owner.environmentBooleans[static_cast<std::size_t>(NativeGameEnvironmentBoolean::WaterCreatures)] = true;
                Check(!sdk.IsWaterCreaturesEnabled(), "const noexcept environment getter did not fail closed on provider refusal");
                owner.environmentReadStatus = ClockResult::Ok;
                owner.omitEnvironmentBooleanRead = true;
                Check(Refused([&] { (void)sdk.IsRandomFoliageEnabled(); }), "environment getter accepted an invalid native observation");
                owner.omitEnvironmentBooleanRead = false;
                owner.environmentWriteStatus = ClockResult::Busy;
                const bool beforeFailedWrite = owner.environmentBooleans[static_cast<std::size_t>(NativeGameEnvironmentBoolean::RandomFoliage)];
                Check(Refused([&] { sdk.SetRandomFoliageEnabled(!beforeFailedWrite); }) &&
                          owner.environmentBooleans[static_cast<std::size_t>(NativeGameEnvironmentBoolean::RandomFoliage)] == beforeFailedWrite,
                      "failed environment write changed or claimed an engine property");
                owner.environmentWriteStatus = ClockResult::Ok;
                owner.omitEnvironmentBooleanReadback = true;
                Check(Refused([&] { sdk.SetRandomFoliageEnabled(beforeFailedWrite); }), "environment setter accepted an invalid native readback");
                owner.omitEnvironmentBooleanReadback = false;

                owner.overrideEnvironmentBooleanReadback = true;
                owner.environmentBooleanReadback = !owner.environmentBooleans[static_cast<std::size_t>(NativeGameEnvironmentBoolean::MoonEasterEgg)];
                Check(
                    Refused([&]
                            { sdk.SetMoonEasterEggEnabled(owner.environmentBooleans[static_cast<std::size_t>(NativeGameEnvironmentBoolean::MoonEasterEgg)]); }),
                    "environment setter accepted a mismatched native readback");
                owner.overrideEnvironmentBooleanReadback = false;

                owner.environmentBlurLevel = 0;
                sdk.SetBlurLevel(255);
                Check(sdk.GetBlurLevel() == 255, "blur level did not preserve the full unsigned byte range");
                owner.environmentBlurReadStatus = ClockResult::Busy;
                Check(Refused([&] { (void)sdk.GetBlurLevel(); }), "failed blur read was reported as a value");
                owner.environmentBlurReadStatus = ClockResult::Ok;

                sdk.SetGravity(-0.75f);
                Check(owner.environmentGravity == -0.75f, "gravity setter rejected a Classic-supported negative value");
                owner.environmentGravity = 0.008f;

                owner.retireDuringEnvironmentRead = true;
                const auto preparedGeneration = owner.current.generation;
                Check(Refused([&] { (void)sdk.IsMoonEasterEggEnabled(); }), "environment read survived generation retirement during its callback");
                owner.current.generation = preparedGeneration;

                owner.retireDuringEnvironmentWrite = true;
                Check(Refused([&] { sdk.SetMoonEasterEggEnabled(false); }), "environment write survived generation retirement during its callback");
                owner.current.generation = preparedGeneration;
            }
