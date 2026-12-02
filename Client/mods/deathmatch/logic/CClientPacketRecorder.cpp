/*****************************************************************************
 *
 *  PROJECT:     Multi Theft Auto v1.0
 *               (Shared logic for modifications)
 *  LICENSE:     See LICENSE in the top level directory
 *  FILE:        mods/shared_logic/CClientPacketRecorder.cpp
 *  PURPOSE:     Client packet recorder and "demo" replay class
 *
 *****************************************************************************/

#include <StdInc.h>

#include <stdexcept>
#include <type_traits>

namespace
{
    // Legacy 0xFE records have no length field. On foot only the header is
    // present. In a vehicle the payload is 19 floats followed by the raw pad.
    struct LocalVehicleRecord
    {
        CMatrix          matrix;
        CVector          moveSpeed;
        CVector          turnSpeed;
        float            health;
        CControllerState controls;
    };
    static_assert(std::is_trivially_copyable_v<LocalVehicleRecord>);
    static_assert(sizeof(CVector) == 3 * sizeof(float) && sizeof(CMatrix) == 4 * sizeof(CVector));
    static_assert(sizeof(CControllerState) == 48 && sizeof(LocalVehicleRecord) == 19 * sizeof(float) + 48);
}

CClientPacketRecorder::CClientPacketRecorder(CClientManager* pManager)
{
    // Init
    m_pManager = pManager;
    m_szFilename = NULL;
    m_pfnPacketHandler = NULL;

    m_lRelative = 0;
    m_lFrames = 0;
    m_bPlaying = false;
    m_bRecording = false;
    m_bFrameBased = false;

    m_ulCurrentOffset = 0;
    m_lNextPacketTime = 0;
    m_uiFrameSkip = 1;
}

CClientPacketRecorder::~CClientPacketRecorder()
{
    Stop();
}

void CClientPacketRecorder::SetPacketHandler(PPACKETHANDLER pfnPacketHandler)
{
    m_pfnPacketHandler = pfnPacketHandler;
}

void CClientPacketRecorder::StartPlayback(const char* szInput, bool bFrameBased)
{
    // Delete the filename
    if (m_szFilename)
    {
        delete[] m_szFilename;
        m_szFilename = NULL;
    }

    // Did we get a filename?
    if (szInput)
    {
        // Create a new filename
        m_szFilename = new char[strlen(szInput) + 1];
        strcpy(m_szFilename, szInput);

        // Set the relative time/frame
        if (bFrameBased)
        {
            m_lRelative = m_lFrames;
        }
        else
        {
            m_lRelative = CClientTime::GetTime();
        }

        // We're now playing
        m_bPlaying = true;
        m_bFrameBased = bFrameBased;
    }
}

void CClientPacketRecorder::StartRecord(const char* szOutput, bool bFrameBased)
{
    // Delete the filename
    if (m_szFilename)
    {
        delete[] m_szFilename;
        m_szFilename = NULL;
    }

    // Did we get a filename?
    if (szOutput)
    {
        // Create a new filename
        m_szFilename = new char[strlen(szOutput) + 1];
        strcpy(m_szFilename, szOutput);

        // Empty the file
        FILE* pFile = fopen(szOutput, "w+");
        if (pFile)
        {
            fclose(pFile);
        }

        // Set the relative time/frame
        if (bFrameBased)
        {
            m_lRelative = m_lFrames;
        }
        else
        {
            m_lRelative = CClientTime::GetTime();
        }

        // We're now recording
        m_bRecording = true;
        m_bFrameBased = bFrameBased;
    }
}

void CClientPacketRecorder::Stop()
{
    // Delete the filename
    if (m_szFilename)
    {
        delete[] m_szFilename;
        m_szFilename = NULL;
    }

    // Reset
    m_lRelative = 0;
    m_bPlaying = false;
    m_bRecording = false;
    m_bFrameBased = false;
    m_ulCurrentOffset = 0;
    m_lNextPacketTime = 0;
}

bool CClientPacketRecorder::IsPlaying()
{
    return m_bPlaying;
}

bool CClientPacketRecorder::IsRecording()
{
    return m_bRecording;
}

bool CClientPacketRecorder::IsPlayingOrRecording()
{
    return m_bPlaying || m_bRecording;
}

bool CClientPacketRecorder::IsFrameBased()
{
    return m_bFrameBased;
}

void CClientPacketRecorder::SetFrameSkip(unsigned int uiFrameSkip)
{
    m_uiFrameSkip = uiFrameSkip;
}

void CClientPacketRecorder::RecordPacket(unsigned char ucPacketID, NetBitStreamInterface& bitStream)
{
    if (m_bRecording && m_szFilename)
    {
        // Open our file
        FILE* pFile = fopen(m_szFilename, "ab+");
        if (pFile)
        {
            // Write our timestamp
            if (m_bFrameBased)
            {
                long lFrameStamp = m_lFrames - m_lRelative;
                fwrite(&lFrameStamp, sizeof(long), 1, pFile);
            }
            else
            {
                long lTimeStamp = CClientTime::GetTime() - m_lRelative;
                fwrite(&lTimeStamp, sizeof(long), 1, pFile);
            }
            //          fwrite ( &ulTimeStamp, sizeof ( unsigned long), 1, pFile );

            // Write the packet ID
            fputc(ucPacketID, pFile);

            // Write the size of the bitstream
            unsigned long ulSize = static_cast<unsigned long>(bitStream.GetNumberOfBytesUsed());
            fwrite(&ulSize, sizeof(unsigned long), 1, pFile);

            // Write the content of the bitstream to the file
            char c = 0;
            for (unsigned long i = 0; i < ulSize; i++)
            {
                bitStream.Read(c);
                fputc(c, pFile);
            }

            // Reset the readpointer so the client can use it
            bitStream.ResetReadPointer();

            // Close the file
            fclose(pFile);
        }
    }
}

void CClientPacketRecorder::RecordLocalData(CClientPlayer* pLocalPlayer)
{
    if (!m_bRecording || !m_szFilename || !pLocalPlayer)
        return;

    FILE* file = fopen(m_szFilename, "ab");
    if (!file)
        return;
    const long stamp = m_bFrameBased ? m_lFrames - m_lRelative : CClientTime::GetTime() - m_lRelative;
    if (fwrite(&stamp, sizeof(stamp), 1, file) == 1 && fputc(0xFE, file) != EOF)
    {
        if (CClientVehicle* vehicle = pLocalPlayer->GetOccupiedVehicle())
        {
            LocalVehicleRecord record{};
            vehicle->GetMatrix(record.matrix);
            vehicle->GetMoveSpeed(record.moveSpeed);
            vehicle->GetTurnSpeed(record.turnSpeed);
            record.health = vehicle->GetHealth();
            CClientPad::ReadLocalState(record.controls);
            fwrite(&record, sizeof(record), 1, file);
        }
    }
    const bool failed = ferror(file) != 0;
    if (fclose(file) != 0 || failed)
        Stop();
}

bool CClientPacketRecorder::ReadLocalData(FILE* file)
{
    CClientPlayer*  player = m_pManager->GetPlayerManager()->GetLocalPlayer();
    CClientVehicle* vehicle = player ? player->GetOccupiedVehicle() : nullptr;
    if (!vehicle)
        return true;

    LocalVehicleRecord record;
    if (fread(&record, sizeof(record), 1, file) != 1)
        return false;

    vehicle->SetMatrix(record.matrix);
    vehicle->SetMoveSpeed(record.moveSpeed);
    vehicle->SetTurnSpeed(record.turnSpeed);
    vehicle->SetHealth(record.health);

    CControllerState previous;
    if (CPad* pad = CClientPad::ReadLocalState(previous))
    {
        try
        {
            pad->Disable(true);
        }
        catch (const std::runtime_error&)
        {
            return true;
        }
        if (CClientPad::WriteLocalState(pad, previous, true))
            CClientPad::WriteLocalState(pad, record.controls);
    }
    return true;
}

void CClientPacketRecorder::DoPulse()
{
    // Count the frame
    m_lFrames += m_uiFrameSkip;

    // Are we playing?
    if (m_bPlaying && m_pfnPacketHandler && m_szFilename)
    {
        // Time to play the next packet?
        long lCurTime = (long)CClientTime::GetTime() - m_lRelative;
        // g_pCore->GetConsole()->Printf("current time:%u\n",lCurTime);
        while ((m_bFrameBased && (m_lFrames - m_lRelative >= m_lNextPacketTime)) || (!m_bFrameBased && (lCurTime >= m_lNextPacketTime)))
        {
            // Load the file
            FILE* pFile = fopen(m_szFilename, "rb");
            if (!pFile)
            {
                Stop();
                return;
            }

            unsigned long timeStamp;
            bool          valid = fseek(pFile, m_ulCurrentOffset, SEEK_SET) == 0 && fread(&timeStamp, sizeof(timeStamp), 1, pFile) == 1;
            const int     packetID = valid ? fgetc(pFile) : EOF;
            if (packetID == 0xFE)
            {
                valid = ReadLocalData(pFile);
            }
            else if (packetID == EOF || packetID == 0xFD)
            {
                valid = false;
            }
            else
            {
                unsigned long size;
                valid = fread(&size, sizeof(size), 1, pFile) == 1;
                auto* stream = valid && g_pNet ? g_pNet->AllocateNetBitStream() : nullptr;
                if (stream)
                {
                    for (unsigned long i = 0; i < size; ++i)
                    {
                        const int byte = fgetc(pFile);
                        if (byte == EOF)
                        {
                            valid = false;
                            break;
                        }
                        stream->Write(static_cast<char>(byte));
                    }
                    if (valid)
                        m_pfnPacketHandler(static_cast<unsigned char>(packetID), *stream);
                    g_pNet->DeallocateNetBitStream(stream);
                }
                else
                    valid = false;
            }

            const long next = ftell(pFile);
            valid = valid && next >= 0 && fread(&m_lNextPacketTime, sizeof(m_lNextPacketTime), 1, pFile) == 1;
            fclose(pFile);
            if (!valid || !m_bPlaying)
            {
                Stop();
                return;
            }
            m_ulCurrentOffset = static_cast<unsigned long>(next);
        }
    }
}
