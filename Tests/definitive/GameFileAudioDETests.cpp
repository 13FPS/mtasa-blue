// Exercise the same file-audio override used in the DE startup game through CGame.
#include "../../Client/game_de/CGameModelLodResetDE.h"
#include "AudioContainerSyntheticArchives.h"
#include <cstdio>
#include <cstring>
#include <sstream>
#include <stdexcept>
#include <bass.h>
#pragma warning(push)
#pragma warning(disable : 4100)  // Unrelated SDK fixture methods cannot consume their parameters.
#include "OtherGameMethods.generated.h"
#pragma warning(pop)

using Game = mta::game_de::CGameFileAudioDE<OtherGameMethods>;
template <class Base>
constexpr bool UsesFileAudio(CAudioContainer* (mta::game_de::CGameFileAudioDE<Base>::*)())
{
    return true;
}
static_assert(UsesFileAudio(&mta::game_de::CGameModelLodResetDE::GetAudioContainer));

void Check(bool condition, const char* message)
{
    if (!condition)
        throw std::runtime_error(message);
}

void SelectRoot(const std::filesystem::path& root)
{
    Check(_wputenv_s(L"MTA_DE_AUDIO_ROOT", root.c_str()) == 0, "select fixture archive root");
}

#include "GTASfxPlaybackFixture.h"

void CheckUnavailable(CGame& game)
{
    CAudioContainer* container = game.GetAudioContainer();
    int              sentinel = 0;
    void*            memory = &sentinel;
    unsigned         length = 47;
    Check(container && !container->ValidateContainer(AUDIO_LOOKUP_FEET), "unconfigured SFX unavailable");
    Check(!container->GetAudioData(AUDIO_LOOKUP_FEET, 0, 0, memory, length) && memory == &sentinel && length == 47, "unconfigured SFX preserves outputs");
    Check(!container->GetRadioAudioData(RADIO_STREAM_POLICE, 1, memory, length) && memory == &sentinel && length == 47, "unconfigured radio preserves outputs");
}

void CheckAvailable(CGame& game, bool fixture)
{
    auto* container = game.GetAudioContainer();
    Check(container && container == game.GetAudioContainer(), "one stable audio container per game");
    Check(container->ValidateContainer(AUDIO_LOOKUP_FEET), "validate the selected archive");
    void*    memory = nullptr;
    unsigned length = 0;
    Check(container->GetAudioData(AUDIO_LOOKUP_FEET, 0, 0, memory, length), "read first FEET SFX via game SDK");
    std::unique_ptr<unsigned char[]> wave(static_cast<unsigned char*>(memory));
    Check(length > 44 && !std::memcmp(wave.get(), "RIFF", 4) && !std::memcmp(wave.get() + 8, "WAVE", 4), "valid nonempty RIFF/WAVE");
    if (fixture)
        Check(length == 48 && !std::memcmp(wave.get() + 44, "SFX!", 4), "exact synthetic PCM payload");
    std::printf("SFX RIFF/WAVE: %u bytes\n", length);
    Check(container->GetRadioAudioData(RADIO_STREAM_POLICE, 1, memory, length), "read first police radio track via game SDK");
    std::unique_ptr<unsigned char[]> radio(static_cast<unsigned char*>(memory));
    Check(length > 4500 && !std::memcmp(radio.get(), "OggS", 4), "nonempty Ogg stream");
    if (fixture)
        Check(length == 5000 && radio[4999] == 17, "exact synthetic radio tail");
    std::printf("Police radio Ogg: %u bytes\n", length);
}

void CheckArchiveStatus(const std::filesystem::path& root, bool available, int bank = 0, int sample = 0)
{
    SelectRoot(root);
    Game                       game;
    sfx_playback_fixture::Game settings{game};
    sfx_playback_fixture::g_pGame = &settings;
    sfx_playback_fixture::CClientSoundManager manager;
    manager.InitializeArchiveStatus();
    Check(manager.GetSFXStatus(AUDIO_LOOKUP_FEET) == available, "cached FEET status agrees with the indexed archive");
    Check(!manager.GetSFXStatus(AUDIO_LOOKUP_GENRL), "unconfigured GENRL unavailable");
    Check((manager.PlayGTASFX(AUDIO_LOOKUP_FEET, bank, sample, false) != nullptr) == available, "2D playback agrees with FEET status");
    Check((manager.PlayGTASFX3D(AUDIO_LOOKUP_FEET, bank, sample, {}, false) != nullptr) == available, "3D playback agrees with FEET status");
    sfx_playback_fixture::g_pGame = nullptr;
}

void CheckArchiveFailures(const std::filesystem::path& root)
{
    using namespace audio_files_fixture;
    const auto lookup = root / "CONFIG" / "BankLkup.dat";
    const auto archive = root / "SFX" / "FEET";
    CreateSfx(root, {{1, 2}}, {22050});
    const auto indexed = ReadBytes(lookup);
    std::filesystem::remove(lookup);
    CheckArchiveStatus(root, false);
    WriteBytes(lookup, {0});
    CheckArchiveStatus(root, false);
    auto otherContainer = indexed;
    otherContainer[0] = AUDIO_LOOKUP_GENRL;
    WriteBytes(lookup, otherContainer);
    CheckArchiveStatus(root, false);
    CreateSfx(root, {{}, {1}, {1, 2}}, {22050, 22050, 0});
    CheckArchiveStatus(root, false);
    CreateSfx(root, {{1, 2}}, {22050});
    std::filesystem::resize_file(archive, SfxHeaderBytes + 1);
    CheckArchiveStatus(root, false);
    CreateSfx(root, {{}, {5, 6}}, {0, 11025}, AUDIO_LOOKUP_FEET, 13);
    auto good = ReadBytes(lookup);
    auto banks = good;
    SetU32(banks, 4, 0xffffffff);
    banks.insert(banks.end(), good.begin(), good.end());
    WriteBytes(lookup, banks);
    CheckArchiveStatus(root, true, 1, 1);
    SelectRoot(root);
    Game     mixed;
    void*    memory = nullptr;
    unsigned length = 99;
    Check(!mixed.GetAudioContainer()->GetAudioData(AUDIO_LOOKUP_FEET, 1, 0, memory, length) && !memory && length == 99,
          "unplayable entry in an available archive preserves caller outputs");
    std::puts("SFX status and 2D/3D playback checked with missing, malformed, truncated and mixed banks");
}

void CheckCooked(const std::filesystem::path& root, const std::filesystem::path& expected)
{
    SelectRoot(root);
    Game             game;
    CAudioContainer* sdk = game.GetAudioContainer();
    Check(sdk && sdk == game.GetAudioContainer() && sdk->ValidateContainer(AUDIO_LOOKUP_FEET), "cooked FEET status through CGame");
    for (unsigned index = 0; index != 3; ++index)
    {
        void*    data = nullptr;
        unsigned length = 0;
        bool     ok = index == 2 ? sdk->GetRadioAudioData(RADIO_STREAM_POLICE, 1, data, length) : sdk->GetAudioData(AUDIO_LOOKUP_FEET, index, 0, data, length);
        std::unique_ptr<unsigned char[]> owner(static_cast<unsigned char*>(data));
        const auto                       reference = audio_files_fixture::ReadBytes(expected / (std::to_string(index) + ".ogg"));
        Check(ok && owner && length == reference.size() && std::equal(reference.begin(), reference.end(), owner.get()),
              "exact cooked Ogg bytes for authored index");
        std::printf("Matched cooked Ogg entry %u (%u bytes)\n", index, length);
    }

    int      sentinel = 0;
    void*    data = &sentinel;
    unsigned length = 47;
    Check(!sdk->GetAudioData(AUDIO_LOOKUP_FEET, -1, 0, data, length) && !sdk->GetAudioData(AUDIO_LOOKUP_FEET, 0, -1, data, length) &&
              !sdk->GetAudioData(AUDIO_LOOKUP_FEET, 0, 900, data, length) && !sdk->GetAudioData(AUDIO_LOOKUP_FEET, 900, 0, data, length) &&
              !sdk->GetRadioAudioData(RADIO_STREAM_POLICE, 900, data, length) && data == &sentinel && length == 47,
          "out-of-range SFX and radio preserve caller outputs");

#ifdef MTA_TEST_BASS_DECODE
    Check(BASS_Init(0, 44100, 0, nullptr, nullptr) != 0, "start BASS without an output device");
    sfx_playback_fixture::Run(game, true, true);
    Check(BASS_Free() != 0, "release BASS");
#else
    sfx_playback_fixture::Run(game, false, true);
#endif
}

void CheckCookedCatalog(const std::filesystem::path& root, const std::filesystem::path& expected)
{
    SelectRoot(root);
    Game                       game;
    sfx_playback_fixture::Game settings{game};
    sfx_playback_fixture::g_pGame = &settings;
    sfx_playback_fixture::CClientSoundManager manager;
    manager.InitializeArchiveStatus();
#ifdef MTA_TEST_BASS_DECODE
    Check(BASS_Init(0, 44100, 0, nullptr, nullptr) != 0, "start BASS without an output device");
#endif
    std::ifstream plan(expected / "slots.txt");
    Check(plan.good(), "open the independently selected authored slots");
    int      id, group, bank, index, referenceId;
    unsigned tested = 0;
    while (plan >> id >> group >> bank >> index >> referenceId)
    {
        const bool radio = group >= AUDIO_LOOKUP_RADIO;
        auto       container = radio ? AUDIO_LOOKUP_RADIO : static_cast<eAudioLookupIndex>(group);
        auto*      sound = radio ? manager.PlayGTASFX3D(container, bank, index, {}, false) : manager.PlayGTASFX(container, bank, index, false);
        if (referenceId < 0)
        {
            unsigned char sentinel = 0;
            void*         data = &sentinel;
            unsigned      length = 61;
            auto*         audio = game.GetAudioContainer();
            const bool    read = radio ? audio->GetRadioAudioData(static_cast<eRadioStreamIndex>(bank), index, data, length)
                                       : audio->GetAudioData(container, bank, index, data, length);
            Check(!sound && !read && data == &sentinel && length == 61, "missing or null authored slot preserved outputs");
            std::printf("Rejected source slot %d\n", id);
        }
        else
        {
            const auto reference = audio_files_fixture::ReadBytes(expected / (std::to_string(referenceId) + ".ogg"));
            Check(sound && manager.buffer && manager.length == reference.size() && std::equal(reference.begin(), reference.end(), manager.buffer.get()),
                  "catalog sample matched original Ogg page sequence");
            std::printf("Matched source slot %d (%u bytes)\n", id, manager.length);
#ifdef MTA_TEST_BASS_DECODE
            sfx_playback_fixture::Decode(manager, BASS_CTYPE_STREAM_OGG);
#endif
        }
        ++tested;
    }
    Check(plan.eof() && tested, "exercised the selected authored slots");
#ifdef MTA_TEST_BASS_DECODE
    Check(BASS_Free() != 0, "release BASS");
#endif
    sfx_playback_fixture::g_pGame = nullptr;
}

void CheckRejectedCooked(const std::filesystem::path& root, bool laterSampleAvailable)
{
    SelectRoot(root);
    Game     game;
    auto*    sdk = game.GetAudioContainer();
    int      sentinel = 0;
    void*    data = &sentinel;
    unsigned length = 47;
    Check(!sdk->GetAudioData(AUDIO_LOOKUP_FEET, 0, 0, data, length) && data == &sentinel && length == 47, "invalid cooked target preserves output");
    Check(sdk->ValidateContainer(AUDIO_LOOKUP_FEET) == laterSampleAvailable, "cooked archive status reflects remaining valid samples");
    if (laterSampleAvailable)
    {
        Check(sdk->GetAudioData(AUDIO_LOOKUP_FEET, 0, 1, data, length) && length > 4, "next sample retains its authored index after a null reference");
        std::unique_ptr<unsigned char[]> owner(static_cast<unsigned char*>(data));
    }
}

#ifdef MTA_TEST_BASS_DECODE
void CheckAllCookedSlots(const std::filesystem::path& root, const std::filesystem::path& planPath)
{
    SelectRoot(root);
    Check(BASS_Init(0, 44100, 0, nullptr, nullptr) != 0, "initialize the exhaustive catalog decoder");
    Game          game;
    auto*         audio = game.GetAudioContainer();
    std::ifstream plan(planPath);
    Check(audio && plan.good(), "open the audio container and slot plan");
    unsigned           slots = 0, absent = 0, ogg = 0, riff = 0, failures = 0;
    unsigned long long bytes = 0;
    std::string        line;
    while (std::getline(plan, line))
    {
        ++slots;
        try
        {
            std::istringstream row(line);
            int                group, bank, index, present;
            std::string        path;
            Check((row >> group >> bank >> index >> present) && std::getline(row >> std::ws, path) && !path.empty(), "invalid slot plan row");
            bool radio = group >= AUDIO_LOOKUP_RADIO;
            Check(group >= 0 && bank >= 0 && index >= (radio ? 1 : 0) && (!radio || (bank == group - AUDIO_LOOKUP_RADIO && bank <= RADIO_STREAM_WCTR)) &&
                      (present == 0 || present == 1),
                  "invalid SDK index or expected availability");
            unsigned char                    sentinel{};
            void*                            memory = &sentinel;
            unsigned                         length = 61;
            const bool                       got = radio ? audio->GetRadioAudioData(static_cast<eRadioStreamIndex>(bank), index, memory, length)
                                                         : audio->GetAudioData(static_cast<eAudioLookupIndex>(group), bank, index, memory, length);
            std::unique_ptr<unsigned char[]> owner(got && memory != &sentinel ? static_cast<unsigned char*>(memory) : nullptr);
            if (!present)
            {
                Check(!got && memory == &sentinel && length == 61, "expected absent slot with preserved outputs");
                ++absent;
                continue;
            }
            Check(got && owner && length >= 4, "expected available slot");
            const bool isOgg = !std::memcmp(owner.get(), "OggS", 4);
            Check(isOgg || (length >= 12 && !std::memcmp(owner.get(), "RIFF", 4) && !std::memcmp(owner.get() + 8, "WAVE", 4)), "unrecognized encoded format");
            const auto pcm = sfx_playback_fixture::DecodeSample(owner.get(), length, isOgg ? BASS_CTYPE_STREAM_OGG : BASS_CTYPE_STREAM_WAV_PCM, false);
            bytes += pcm.bytes;
            if (isOgg)
                ++ogg;
            else
                ++riff;
        }
        catch (const std::exception& error)
        {
            ++failures;
            std::fprintf(stderr, "Catalog failure row %u [%s]: %s\n", slots, line.c_str(), error.what());
        }
    }
    Check(plan.eof() && slots, "read the complete nonempty slot plan");
    std::printf("Catalog totals %u %u %u %u %u %llu\n", slots, ogg + riff, absent, ogg, riff, bytes);
    Check(BASS_Free() != 0, "release the exhaustive catalog decoder");
    Check(!failures, "one or more catalog slots failed");
}
#endif

#ifdef MTA_TEST_BASS_AVAILABLE
void CheckCue(const std::filesystem::path& root, int group, int bank, int index, const std::filesystem::path& output)
{
    SelectRoot(root);
    Game       game;
    auto*      audio = game.GetAudioContainer();
    const auto container = static_cast<eAudioLookupIndex>(group);
    int        sentinel = 0;
    void*      memory = &sentinel;
    unsigned   length = 61;
    Check(!audio->GetAudioData(container, bank, index, memory, length) && memory == &sentinel && length == 61,
          "uninitialized cue decoder preserved caller outputs");
    if (group == AUDIO_LOOKUP_FEET)
        Check(!audio->ValidateContainer(container), "cue-only pack before audio initialization");
    Check(BASS_Init(0, 44100, 0, nullptr, nullptr) != 0, "initialize the cue decoder");
    Check(audio->ValidateContainer(container), "cue available through the public container after initialization");
    sfx_playback_fixture::Game settings{game};
    sfx_playback_fixture::g_pGame = &settings;
    sfx_playback_fixture::CClientSoundManager manager;
    manager.InitializeArchiveStatus();
    Check(manager.PlayGTASFX(container, bank, index, true) && manager.looped && manager.buffer && manager.length, "loop request delivered a finite cue buffer");
    audio_files_fixture::WriteBytes(output, {manager.buffer.get(), manager.buffer.get() + manager.length});
    Check(BASS_Free() != 0, "release the cue decoder");
    sfx_playback_fixture::g_pGame = nullptr;
}
#endif

int wmain(int argc, wchar_t** argv)
{
    try
    {
        if (argc == 5 && std::wstring(argv[1]) == L"--module-dll")
        {
            SelectRoot({});
            HMODULE module = LoadLibraryW(argv[2]);
            Check(module != nullptr, "load the separate test audio DLL");
            const auto symbol = GetProcAddress(module, "VerifyPreparedAudio");
            Check(symbol != nullptr, "locate the test DLL audio entry point");
            bool (*verify)(const wchar_t*, const unsigned char*, unsigned) = nullptr;
            static_assert(sizeof(verify) == sizeof(symbol));
            std::memcpy(&verify, &symbol, sizeof(verify));
            const auto reference = audio_files_fixture::ReadBytes(argv[4]);
            const bool matched = verify(argv[3], reference.data(), static_cast<unsigned>(reference.size()));
            Check(FreeLibrary(module) != 0, "unload the separate test audio DLL");
            Check(matched, "DLL anchor selected its own archive and original Ogg bytes");
            return 0;
        }
        if (argc == 3 && std::wstring(argv[1]) == L"--unavailable")
        {
            SelectRoot(argv[2]);
            Game game;
            CheckUnavailable(game);
            return 0;
        }
#ifdef MTA_TEST_BASS_DECODE
        if (argc == 4 && std::wstring(argv[1]) == L"--all-cooked-slots")
        {
            CheckAllCookedSlots(argv[2], argv[3]);
            return 0;
        }
#endif
#ifdef MTA_TEST_BASS_AVAILABLE
        if (argc == 7 && std::wstring(argv[1]) == L"--cue")
        {
            CheckCue(argv[2], std::stoi(argv[3]), std::stoi(argv[4]), std::stoi(argv[5]), argv[6]);
            return 0;
        }
        if (argc == 3 && std::wstring(argv[1]) == L"--reject-cue")
        {
            Check(BASS_Init(0, 44100, 0, nullptr, nullptr) != 0, "initialize the cue decoder for invalid graphs");
            CheckRejectedCooked(argv[2], false);
            Check(BASS_Free() != 0, "release the cue decoder");
            return 0;
        }
#endif
        if (argc == 4 && std::wstring(argv[1]) == L"--cooked-catalog")
        {
            CheckCookedCatalog(argv[2], argv[3]);
            return 0;
        }
        if (argc == 4 && (std::wstring(argv[1]) == L"--cooked" || std::wstring(argv[1]) == L"--synthetic-cooked"))
        {
            CheckCooked(argv[2], argv[3]);
            return 0;
        }
        if (argc == 4 && std::wstring(argv[1]) == L"--reject-cooked")
        {
            CheckRejectedCooked(argv[2], std::wstring(argv[3]) == L"mixed");
            return 0;
        }
        if (argc == 2)
        {
            SelectRoot(argv[1]);
            Game installed;
            CheckAvailable(installed, false);
#ifdef MTA_TEST_BASS_DECODE
            // Device zero is the BASS no-sound device. Decoding stays in memory.
            Check(BASS_Init(0, 44100, 0, nullptr, nullptr) != 0, "start BASS without an output device");
#endif
            sfx_playback_fixture::Run(installed, true);
#ifdef MTA_TEST_BASS_DECODE
            Check(BASS_Free() != 0, "release BASS");
#endif
            return 0;
        }
        const auto path = std::filesystem::current_path();
        audio_files_fixture::CreateSfx(path, {{'S', 'F', 'X', '!'}}, {22050});
        audio_files_fixture::Bytes track(5000, 17);
        std::memcpy(track.data(), "OggS", 4);
        audio_files_fixture::CreateRadio(path, {track});
        SelectRoot({});
        Game missing;
        CheckUnavailable(missing);
        SelectRoot(L".");
        Game relative;
        CheckUnavailable(relative);
        SelectRoot(path);
        Game   selected;
        CGame& sdk = selected;
        auto*  original = sdk.GetAudioContainer();
        SelectRoot({});
        Check(original == sdk.GetAudioContainer(), "later environment changes preserve a live game binding");
        CheckAvailable(sdk, true);
        sfx_playback_fixture::Run(sdk, false);
        CheckUnavailable(missing);
        Game next;
        CheckUnavailable(next);
        CheckArchiveFailures(path / "status");
        return 0;
    }
    catch (const std::exception& failure)
    {
        std::fprintf(stderr, "%s\n", failure.what());
        return 1;
    }
}
