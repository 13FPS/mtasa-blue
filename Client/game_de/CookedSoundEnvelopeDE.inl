/*****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Read cooked SoundNodeEnveloper curves and their child wave player
 ****************************************************************************/

std::vector<std::pair<float, float>> ReadEnvelopeCurve(Reader& data, const Names& names, const Property& curve)
{
    Require(curve.type == "StructProperty" && curve.inner == "RuntimeFloatCurve" && !curve.arrayIndex);
    const auto afterCurve = data.remaining - curve.size;
    Property   prop;
    Require(ReadProperty(data, names, prop) && prop.name == "EditorCurveData" && prop.type == "StructProperty" && prop.inner == "RichCurve" &&
            !prop.arrayIndex);
    const auto afterRichCurve = data.remaining - prop.size;
    Require(ReadProperty(data, names, prop) && prop.name == "Keys" && prop.type == "ArrayProperty" && prop.inner == "StructProperty" && !prop.arrayIndex);
    const auto afterArray = data.remaining - prop.size;
    const auto count = data.U32();
    Require(ReadProperty(data, names, prop) && prop.name == "Keys" && prop.type == "StructProperty" && prop.inner == "RichCurveKey" && !prop.arrayIndex &&
            count && static_cast<std::uint64_t>(count) * 27 == prop.size && data.remaining - prop.size == afterArray);

    std::vector<std::pair<float, float>> keys;
    keys.reserve(count);
    for (std::uint32_t i = 0; i < count; ++i)
    {
        Require(data.U8() == 0 && data.U8() == 0 && data.U8() == 0);  // linear interpolation, auto tangent, no weights
        const float time = ReadFloat(data);
        const float value = ReadFloat(data);
        Require(std::isfinite(time) && std::isfinite(value) && value >= 0 && (keys.empty() || time > keys.back().first));
        keys.emplace_back(time, value);
        data.Skip(4 * sizeof(float));  // tangent values and weights are unused for linear keys
    }
    Require(!ReadProperty(data, names, prop) && data.remaining == afterRichCurve);
    Require(!ReadProperty(data, names, prop) && data.remaining == afterCurve);
    return keys;
}

void CheckEnvelopeWaveImport(fs::path asset, const Names& names, std::uint32_t reference, const fs::path& wave)
{
    Reader header(asset.replace_extension(".uasset"));
    header.Seek(28);
    const auto folderBytes = header.U32();
    header.Skip(folderBytes + std::uint64_t{28});  // flags, name/gatherable tables and exports
    const auto count = header.U32();
    const auto offset = header.U32();
    auto       seekImport = [&](std::uint32_t index)
    {
        const std::uint32_t row = ~index;
        Require(index >= 0x80000000u && row < count);
        header.Seek(offset + static_cast<std::uint64_t>(row) * 28);
    };
    seekImport(reference);
    Require(header.Name(names) == "/Script/Engine" && header.Name(names) == "SoundWave");
    const auto package = header.U32();
    Require(header.Name(names) == wave.filename().string());
    seekImport(package);
    Require(header.Name(names) == "/Script/CoreUObject" && header.Name(names) == "Package" && header.U32() == 0 &&
            header.Name(names) == "/Game/SanAndreas/Audio/" + wave.generic_string());
}

void ReadSoundEnvelope(Reader& data, const Names& names, const std::vector<std::uint64_t>& exportEnds, std::vector<CookedCuePartDE>& parts,
                       std::vector<fs::path>& paths, const fs::path& asset)
{
    CookedCuePartDE part;
    Property        prop;
    bool            hasPitch = false, hasChild = false;
    while (ReadProperty(data, names, prop))
    {
        if (prop.name == "VolumeCurve")
        {
            Require(part.gains.empty());
            part.gains = ReadEnvelopeCurve(data, names, prop);
        }
        else if (prop.name == "PitchCurve")
        {
            Require(!hasPitch);
            const auto pitch = ReadEnvelopeCurve(data, names, prop);
            Require(std::all_of(pitch.begin(), pitch.end(), [](const auto& key) { return key.second == 1.0f; }));
            hasPitch = true;
        }
        else
        {
            Require(!hasChild && prop.name == "ChildNodes" && prop.type == "ArrayProperty" && prop.inner == "ObjectProperty" && !prop.arrayIndex &&
                    prop.size == 8 && data.U32() == 1 && data.U32() == 3);
            hasChild = true;
        }
    }
    Require(!part.gains.empty() && hasPitch && hasChild);
    FinishCueObject(data, exportEnds[1]);

    fs::path wave;
    bool     hasLoopFlag = false;
    while (ReadProperty(data, names, prop))
    {
        if (prop.name == "SoundWaveAssetPtr")
        {
            Require(wave.empty() && prop.type == "SoftObjectProperty" && !prop.arrayIndex && prop.size == 12);
            wave = ReadSoftPath(data, names);
            Require(!wave.empty());
        }
        else
        {
            Require(!hasLoopFlag && prop.name == "bLooping" && prop.type == "BoolProperty" && !prop.arrayIndex && !prop.size);
            hasLoopFlag = true;  // return one cycle for the requesting audio session
        }
    }
    Require(!wave.empty() && exportEnds[2] >= 4);
    FinishCueObject(data, exportEnds[2] - 4);
    CheckEnvelopeWaveImport(asset, names, data.U32(), wave);
    paths.push_back(std::move(wave));
    parts.push_back(std::move(part));
}
