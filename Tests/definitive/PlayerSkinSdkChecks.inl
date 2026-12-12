/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Test Deathmatch reuse against the registered player's live model
 ****************************************************************************/
{
    const auto priorModel = owner.modelIndex;
    const auto priorRender = owner.render;
    const auto priorRequest = owner.requestedModel;
    const auto priorSource = owner.allocation;
    const auto priorModelRender = owner.modelRender;
    const auto has = [&](unsigned long model) { return MtaClient::HasInstalledLocalSkin(player, model, true, [] { return true; }); };
    const auto refused = [&](ClockResult expected)
    {
        bool       repair = false;
        const auto failure = Refused([&] { repair = !has(7); }, expected);
        return failure && !repair && !owner.installs;
    };

    owner.modelIndex = 0;
    owner.render = owner.value.objects + 24;
    Check(dynamic_cast<MtaGame::CLocalPlayerSkinObservation*>(player) && has(0) && !has(7) && !owner.installs,
          "reuse must distinguish a live CJ from another requested skin without replacing the clump");
    owner.modelIndex = 7;
    owner.render = 0;
    Check(!has(7), "a stable matching skin without actor geometry must permit repair");
    owner.render = owner.value.objects + 24;
    owner.skinLoaded = false;
    Check(refused(ClockResult::NotInitialized), "a residual clump must not confirm an unloaded skin or authorize a new install");
    owner.skinLoaded = true;
    owner.streamingResult = ClockResult::Busy;
    Check(refused(ClockResult::Busy), "a refused stock streaming read must preserve the current actor");
    owner.streamingResult = ClockResult::Ok;
    owner.wrongStreamingRow = true;
    Check(refused(ClockResult::BindingChanged), "a different streaming row must not confirm actor reuse");
    owner.wrongStreamingRow = false;
    owner.pedModel = false;
    Check(refused(ClockResult::InvalidArgument), "a non-ped model cannot confirm a matching skin ID");
    owner.pedModel = true;
    owner.stockPlayer = false;
    Check(refused(ClockResult::InvalidArgument), "a stock ID still needs the actual stock player predicate");
    owner.modelIndex = 8;
    owner.streamingResult = ClockResult::Busy;
    Check(has(8) && owner.requestedModel == 8, "custom source reuse must not require a stock collision predicate or streaming row");
    owner.modelIndex = 7;
    owner.stockPlayer = true;
    owner.streamingResult = ClockResult::Ok;

    owner.onSkinStream = [&] { ++owner.allocation; };
    Check(refused(ClockResult::BindingChanged), "the model bank changed during the streaming read");
    owner.onSkinStream = [&] { owner.onSkinStream = [&] { ++owner.modelRender; }; };
    Check(refused(ClockResult::BindingChanged), "a changed render source cannot confirm the first observation");
    owner.onSkinStream = [&] { ++owner.render; };
    Check(refused(ClockResult::BindingChanged), "a replacement actor clump cannot inherit a loaded source read");
    owner.onSkinStream = [&] { owner.modelIndex = 0; };
    Check(refused(ClockResult::BindingChanged), "the same actor changed skin during source validation");
    owner.modelIndex = 7;
    owner.onSkinStream = [&]
    {
        pools.InvalidateLocalPlayerClientEntity();
        pools.AssociateLocalPlayer(game, &second);
    };
    Check(refused(ClockResult::BindingChanged) && pools.GetLocalPlayerRow()->pClientEntity == &second && has(7),
          "a same-address client reclaim must end the current read and allow a fresh one");

    owner.modelIndex = priorModel;
    owner.render = priorRender;
    owner.requestedModel = priorRequest;
    owner.allocation = priorSource;
    owner.modelRender = priorModelRender;
    std::puts("SDK player installed skin observation completed");
}
