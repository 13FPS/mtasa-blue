// Exercises the shipping recorder, raw pad helpers and network-trouble branch.
#include <array>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <vector>
#include <windows.h>
#include <SharedUtil.Defines.h>
#include <CMatrix.h>
#include <game/CPad.h>

struct Pad : CPad
{
    CControllerState  current, last;
    char              refuse{};
    bool              disabled{};
    std::string       calls;
    CControllerState* GetCurrentControllerState(CControllerState* out) override
    {
        calls += 'R';
        *out = current;
        if (refuse == 'R')
            throw std::runtime_error("unavailable");
        return out;
    }
    CControllerState* GetLastControllerState(CControllerState*) override { std::abort(); }
    void              SetCurrentControllerState(CControllerState* state) override
    {
        calls += 'C';
        if (refuse == 'C')
            throw std::runtime_error("unavailable");
        current = *state;
    }
    void SetLastControllerState(CControllerState* state) override
    {
        calls += 'L';
        if (refuse == 'L')
            throw std::runtime_error("unavailable");
        last = *state;
    }
    void Disable(bool value) override
    {
        calls += 'D';
        if (refuse == 'D')
            throw std::runtime_error("unavailable");
        disabled = value;
    }
    bool          IsEnabled() override { return !disabled; }
    void          Clear() override { std::abort(); }
    void          Restore() override { std::abort(); }
    void          Store() override { std::abort(); }
    void          SetHornHistoryValue(bool) override { std::abort(); }
    void          SetLastTimeTouched(DWORD) override { std::abort(); }
    short         GetShakeDur() override { std::abort(); }
    unsigned char GetShakeFreq() override { std::abort(); }
    void          SetShakeDur(short) override { std::abort(); }
} pad;
struct Game
{
    CPad* provider{};
    CPad* GetPad() { return provider; }
} game, *g_pGame = &game;
struct CClientPad
{
    static CPad* GetLocalPad() noexcept;
    static CPad* ReadLocalState(CControllerState&, bool = false) noexcept;
    static bool  WriteLocalState(CPad*, const CControllerState&, bool = false) noexcept;
};
#include "PadCalls.inl"
struct CClientVehicle
{
    CMatrix matrix;
    CVector move, turn;
    float   health{};
    int     writes{};
    void    GetMatrix(CMatrix& out) { out = matrix; }
    void    GetMoveSpeed(CVector& out) { out = move; }
    void    GetTurnSpeed(CVector& out) { out = turn; }
    float   GetHealth() { return health; }
    void    SetMatrix(const CMatrix& value)
    {
        matrix = value;
        ++writes;
    }
    void SetMoveSpeed(const CVector& value)
    {
        move = value;
        ++writes;
    }
    void SetTurnSpeed(const CVector& value)
    {
        turn = value;
        ++writes;
    }
    void SetHealth(float value)
    {
        health = value;
        ++writes;
    }
    void SetPosition(const CVector& value)
    {
        matrix.vPos = value;
        ++writes;
    }
    void SetRotationDegrees(const CVector&) { ++writes; }
} vehicle;
struct CClientPlayer
{
    CClientVehicle* occupied = &vehicle;
    int             seat{}, writes{};
    bool            m_bIsGettingIntoVehicle{};
    CVector         position;
    bool            IsDead() { return false; }
    bool            IsDying() { return false; }
    CClientVehicle* GetOccupiedVehicle() { return occupied; }
    int             GetOccupiedVehicleSeat() { return seat; }
    void            SetMoveSpeed(const CVector&) { ++writes; }
    void            SetPosition(const CVector& value)
    {
        position = value;
        ++writes;
    }
} player;
struct ClientGame
{
    CClientPlayer* GetLocalPlayer() { return &player; }
    bool           IsDownloadingBigPacket() { return false; }
} clientGame, *g_pClientGame = &clientGame;
struct CClientTime
{
    static unsigned GetTime() { return 20000; }
};
struct CClientPacketRecorder;
struct CClientManager
{
    ClientGame* GetPlayerManager() { return &clientGame; }
    void        Pulse(CClientPacketRecorder&);
} manager;
struct NetBitStreamInterface
{
    std::vector<char> bytes;
    size_t            read{};
    size_t            GetNumberOfBytesUsed() { return bytes.size(); }
    void              Read(char& b) { b = bytes.at(read++); }
    void              Write(char b) { bytes.push_back(b); }
    void              ResetReadPointer() { read = 0; }
};
struct Net
{
    int                    allocated{};
    NetBitStreamInterface* AllocateNetBitStream()
    {
        ++allocated;
        return new NetBitStreamInterface;
    }
    void DeallocateNetBitStream(NetBitStreamInterface* p)
    {
        --allocated;
        delete p;
    }
} net, *g_pNet = &net;
using PPACKETHANDLER = bool (*)(unsigned char, NetBitStreamInterface&);
#include "CClientPacketRecorder.h"
#include "CClientPacketRecorder.cpp"
void CClientManager::Pulse(CClientPacketRecorder& r)
{
    r.DoPulse();
}

static bool Trouble(CClientPlayer* pPlayer)
{
    auto*          pVehicle = pPlayer->GetOccupiedVehicle();
    const unsigned ulCurrentTime = 20000, m_ulLastPuresyncTime = 19900, m_ulLastSyncReturnTime = 1;
    const bool     m_bStoredReturnSync = true, m_bIncreaseTimeoutTime = false, m_bVehicleLastReturn = true;
    CVector        m_vecLastReturnPosition(1, 2, 3), m_vecLastReturnRotation;
    bool           m_bIsNetworkTrouble = false;
#include "NetworkTrouble.inl"
    return m_bIsNetworkTrouble;
}

using Bytes = std::vector<char>;
static const char* fileName = "demo.rec";
static unsigned    dispatched = 0;
static bool        Packet(unsigned char id, NetBitStreamInterface& stream)
{
    ++dispatched;
    return id == 3 && stream.bytes == Bytes{'m', 't', 'a'} ? true : throw std::runtime_error("misaligned packet");
}
static void Check(const char* label, bool yes)
{
    std::printf("%s %s\n", yes ? "PASS" : "FAIL", label);
    if (!yes)
        std::exit(1);
}
template <class T>
static void Append(Bytes& bytes, const T& value)
{
    const char* p = reinterpret_cast<const char*>(&value);
    bytes.insert(bytes.end(), p, p + sizeof(value));
}
static Bytes Golden(bool inVehicle, const CControllerState& controls)
{
    Bytes bytes;
    Append(bytes, std::int32_t(0));
    bytes.push_back(static_cast<char>(0xfe));
    if (inVehicle)
    {
        for (int i = 1; i <= 19; ++i)
            Append(bytes, static_cast<float>(i));
        Append(bytes, controls);
    }
    return bytes;
}
static Bytes WithPacket(Bytes bytes)
{
    Append(bytes, std::int32_t(0));
    bytes.push_back(3);
    Append(bytes, std::uint32_t(3));
    bytes.insert(bytes.end(), {'m', 't', 'a'});
    return bytes;
}
static void WriteFile(const Bytes& data)
{
    std::ofstream out(fileName, std::ios::binary);
    out.write(data.data(), data.size());
    if (!out)
        throw std::runtime_error("demo write");
}
static Bytes ReadFile()
{
    std::ifstream in(fileName, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}
static void Record()
{
    CClientPacketRecorder r(&manager);
    r.StartRecord(fileName, true);
    r.RecordLocalData(&player);
    NetBitStreamInterface s;
    s.bytes = {'m', 't', 'a'};
    r.RecordPacket(3, s);
}
static void Play()
{
    CClientPacketRecorder r(&manager);
    r.SetPacketHandler(Packet);
    r.StartPlayback(fileName, true);
    manager.Pulse(r);
    if (r.IsPlaying() || net.allocated)
        throw std::runtime_error("replay did not stop cleanly");
}
int main()
{
    vehicle.matrix.vRight = CVector(1, 2, 3);
    vehicle.matrix.vFront = CVector(4, 5, 6);
    vehicle.matrix.vUp = CVector(7, 8, 9);
    vehicle.matrix.vPos = CVector(10, 11, 12);
    vehicle.move = CVector(13, 14, 15);
    vehicle.turn = CVector(16, 17, 18);
    vehicle.health = 19;
    const CClientVehicle original = vehicle;
    CControllerState     controls;
    controls.LeftStickX = -82;
    controls.ButtonCross = 256;
    controls.m_bRadioTrackSkip = 22;
    const auto golden = Golden(true, controls), neutral = WithPacket(Golden(true, {}));
    Record();
    Check("missing-pad-records-neutral-and-keeps-packet-aligned", ReadFile() == neutral);
    game.provider = &pad;
    pad.current = controls;
    Record();
    Check("present-pad-bytes-match-legacy-format", ReadFile() == WithPacket(golden));
    pad.refuse = 'R';
    Record();
    Check("partial-refused-read-records-neutral", ReadFile() == neutral);
    player.occupied = nullptr;
    Record();
    Check("on-foot-marker-is-header-only", ReadFile() == WithPacket(Golden(false, {})));
    Play();
    Check("on-foot-replay-dispatches-next-packet", dispatched == 1);
    player.occupied = &vehicle;
    for (char mode : std::string("-RDLCS"))
    {
        game.provider = mode == '-' ? nullptr : &pad;
        pad.refuse = mode;
        pad.calls.clear();
        pad.current = {};
        pad.current.LeftStickX = 25;
        pad.last = {};
        vehicle = {};
        WriteFile(WithPacket(golden));
        auto before = dispatched;
        Play();
        std::string label = "vehicle-and-packet-survive-pad-mode-";
        label += mode;
        Check(label.c_str(), dispatched == before + 1 && vehicle.writes == 4 && vehicle.matrix.To4x4Array() == original.matrix.To4x4Array() &&
                                 vehicle.move == original.move && vehicle.turn == original.turn && vehicle.health == 19);
        const char* expected = mode == '-' ? "" : mode == 'R' ? "R" : mode == 'D' ? "RD" : mode == 'L' ? "RDL" : "RDLC";
        Check(("pad-calls-" + std::string(1, mode)).c_str(), pad.calls == expected);
        if (mode == 'S')
            Check("previous-and-current-preserved", pad.last.LeftStickX == 25 && std::memcmp(&pad.current, &controls, sizeof(controls)) == 0);
    }
    auto before = dispatched;
    vehicle.writes = 0;
    pad.calls.clear();
    for (size_t n = 0; n < golden.size(); ++n)
    {
        WriteFile(Bytes(golden.begin(), golden.begin() + n));
        Play();
    }
    Check("every-truncated-local-frame-prefix-is-atomic", !vehicle.writes && pad.calls.empty() && dispatched == before);
    const auto packet = WithPacket({});
    for (size_t n = 0; n < packet.size(); ++n)
    {
        WriteFile(Bytes(packet.begin(), packet.begin() + n));
        Play();
    }
    Check("incomplete-following-packet-is-never-dispatched", dispatched == before);
    std::remove(fileName);
    Play();
    Check("missing-demo-stops-without-spinning", dispatched == before);
    game.provider = nullptr;
    vehicle.writes = 0;
    Check("driver-freezes-and-reports-trouble-without-pad", Trouble(&player) && vehicle.writes == 4 && vehicle.matrix.vPos == CVector(1, 2, 3));
    player.occupied = nullptr;
    game.provider = &pad;
    pad.refuse = 'C';
    pad.calls.clear();
    Check("on-foot-freezes-even-when-pad-refuses", Trouble(&player) && pad.calls == "C" && player.writes == 2 && player.position == CVector(1, 2, 3));
    pad.refuse = 0;
    Check("working-pad-is-cleared", Trouble(&player) && pad.current.LeftStickX == 0 && pad.current.ButtonCross == 0);
    player.occupied = &vehicle;
    player.seat = 1;
    pad.calls.clear();
    vehicle.writes = 0;
    Check("passenger-reports-trouble-without-freezing", Trouble(&player) && !vehicle.writes && pad.calls.empty());
}
