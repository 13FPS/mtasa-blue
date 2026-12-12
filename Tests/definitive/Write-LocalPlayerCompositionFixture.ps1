# Reuse actual strict SDK definitions; generated concrete leaves remain test-only.
function Write-LocalPlayerCompositionFixture([string]$RepositoryRoot,[string]$OutputPath) {
    . (Join-Path $RepositoryRoot 'Tests/definitive/Write-PedRebuildFixture.ps1')
    . (Join-Path $RepositoryRoot 'Tests/definitive/Write-PedPoolRegistryFixture.ps1')
    $directory=Split-Path -Parent $OutputPath
    $rebuildPath=Join-Path $directory 'PedRebuildFixture.generated.h'
    $parent=Write-PedRebuildFixture $RepositoryRoot $rebuildPath
    $text=[IO.File]::ReadAllText($rebuildPath)
    $begin=$text.IndexOf('class PedRebuildFixture final :')
    if($begin -lt 0){throw 'Strict rebuild class is missing.'}
    $prefix=$text.Substring(0,$begin).Replace('namespace ped_rebuild_fixture {',"namespace local_player_composition_fixture {`n[[noreturn]] inline void Unqualified(const char*) noexcept {std::abort();}")
    # The production composition now supplies every SDK and physics override.
    # This fixture adds instrumentation only. Any new pure slot must fail the
    # compiler check, never acquire a generated abort implementation.
    $animationHeader=[IO.File]::ReadAllText((Join-Path $RepositoryRoot 'Client/sdk/game/CAnimManager.h'))
    $animationHeader=[regex]::Replace($animationHeader,'(?s)/\*.*?\*/|//[^\r\n]*','')
    $animationManagerRejectors=@(foreach($match in [regex]::Matches($animationHeader,'virtual\s+(?<signature>[^;{}]+?)\s*=\s*0\s*;')) {
        $signature=[regex]::Replace($match.Groups['signature'].Value,'\s+',' ').Trim()
        if($signature -notmatch '\bRpAnimBlendClumpGetAssociation\s*\(\s*RpClump\s*\*\s*[^,]+,\s*const char\s*\*\s*\w+\s*\)'){
            $signature+' override {Unqualified("AnimationManager::unsupported");}'
        }
    })
    if(-not $animationHeader.Contains('RpAnimBlendClumpGetAssociation(RpClump* pClump, const char* szAnimName)')){
        throw 'Regular clump animation-name lookup signature changed.'
    }
    $animationManagerBase=@('class AnimationManagerBase : public CAnimManager {public:')+$animationManagerRejectors+@('};')
    $weaponHeader=[IO.File]::ReadAllText((Join-Path $RepositoryRoot 'Client/sdk/game/CWeapon.h'))
    $rejectingWeaponMethods=@(foreach($match in [regex]::Matches($weaponHeader,'virtual\s+(?<signature>[^;{}]+?)\s*=\s*0\s*;')) {
        $signature=[regex]::Replace($match.Groups['signature'].Value,'\s+',' ').Trim()
        if($signature -notmatch '\b(?:GetPed|GetSlot|SetAmmoInClip|SetAmmoTotal|Remove)\s*\('){$signature+' override {Unqualified("Weapon");}'}
    })
    $body=@($prefix)+$animationManagerBase+@('class WeaponBase : public CWeapon {public:')+@($rejectingWeaponMethods)+@('};',
        'class Player final : public mta::game_de::CPlayerPedCompositionDE { public:',
        'Player(mta::game_de::NativeGameTimingAccess& owner,const mta::game_de::NativePedReferenceToken& token,CGame& game,mta::game_de::CPoolsDE& pools,CWanted* wanted,std::uint32_t wrapperType,unsigned* destroyed=nullptr) : CPlayerPedCompositionDE(owner,token,game,pools,wanted,wrapperType),destructionCount(destroyed) {}',
        '~Player() override {if(destructionCount)++*destructionCount;}',
        'using CPlayerPedCompositionDE::BindPedIntelligence;',
        'using CPlayerPedCompositionDE::HasPedIntelligence;',
        'const mta::game_de::NativePedReferenceToken* FixtureTokenAddress() const noexcept {return &ReferenceToken();}',
        'void FixtureCustomMoveAnim(int value) noexcept {m_iCustomMoveAnim=value;}',
        'using CPlayerPedCompositionDE::BindWeaponSlots;',
        'using CPlayerPedCompositionDE::BindPedSound;',
        'private:unsigned* destructionCount;','};',
        'static_assert(!std::is_abstract_v<mta::game_de::CPlayerPedCompositionDE>);',
        'static_assert(!std::is_abstract_v<Player>);',
        'static_assert(std::is_convertible_v<Player*,CPed*> && std::is_convertible_v<Player*,CPlayerPed*>);',
        'static_assert(std::is_convertible_v<Player*,mta::game_de::CPedVitalsDE*>);')
    $body+='}'
    $poolPath=Join-Path $directory 'PedPoolRegistryFixture.generated.h'
    $poolReceipt=Write-PedPoolRegistryFixture $RepositoryRoot $poolPath
    $pools=[regex]::Match([IO.File]::ReadAllText($poolPath),'(?s)class Pools final :.*?\r?\n};')
    if(-not $pools.Success){throw 'Strict controlled pool definition is missing.'}
    # The reused pool leaf previously owned a zero-argument abort helper.
    # Its rejectors now share this fixture's descriptive-reason helper.
    $poolText=$pools.Value.Replace('Unqualified();','Unqualified("Pools::unsupported");')
    $body+=@('namespace local_player_composition_fixture {',$poolText,'}')
    $body=@('#pragma once','#if defined(_MSC_VER)','#pragma warning(push)','#pragma warning(disable : 4100 4250)','#endif')+$body+@('#if defined(_MSC_VER)','#pragma warning(pop)','#endif')
    [IO.File]::WriteAllLines($OutputPath,$body,[Text.UTF8Encoding]::new($false))
    [ordered]@{path=$OutputPath;sha256=(Get-FileHash -LiteralPath $OutputPath -Algorithm SHA256).Hash.ToLowerInvariant();
        inheritedSdkSignatures=169;rejectingPedSdkSignatures=0;rejectingPlayerSdkSignatures=0;rejectingBackendHooks=0;
        pureOmissionProbes=0;animationManagerRejectors=$animationManagerRejectors.Count;historicalTestsExecuted=$false;productionFactoryPublished=$false;
        parentRebuild=$parent;parentPools=$poolReceipt}
}
