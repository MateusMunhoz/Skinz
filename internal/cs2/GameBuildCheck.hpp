#pragma once
#include "Build14201.hpp"
#include <windows.h>
#include <algorithm>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace cs2 {
// Parse bytes only. Game modules are never loaded or executed by this check.
class FileImage {
    std::vector<unsigned char> bytes_;
    IMAGE_NT_HEADERS64 nt_{};
    std::vector<IMAGE_SECTION_HEADER> sections_;
    template<class T> T At(std::size_t offset) const {
        if (offset > bytes_.size() || sizeof(T) > bytes_.size() - offset)
            throw std::runtime_error("Truncated PE file");
        T value{};
        std::memcpy(&value, bytes_.data() + offset, sizeof(value));
        return value;
    }
public:
    explicit FileImage(std::vector<unsigned char> bytes) : bytes_(std::move(bytes)) {
        const auto dos = At<IMAGE_DOS_HEADER>(0);
        if (dos.e_magic != IMAGE_DOS_SIGNATURE || dos.e_lfanew < sizeof(dos))
            throw std::runtime_error("Invalid DOS header");
        nt_ = At<IMAGE_NT_HEADERS64>(static_cast<std::size_t>(dos.e_lfanew));
        if (nt_.Signature != IMAGE_NT_SIGNATURE || nt_.FileHeader.Machine != IMAGE_FILE_MACHINE_AMD64 ||
            nt_.OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC ||
            nt_.FileHeader.SizeOfOptionalHeader != sizeof(IMAGE_OPTIONAL_HEADER64) ||
            !nt_.FileHeader.NumberOfSections || nt_.FileHeader.NumberOfSections > 96 ||
            nt_.OptionalHeader.SizeOfHeaders > bytes_.size())
            throw std::runtime_error("Expected a Windows x64 PE image");
        const auto start = static_cast<std::size_t>(dos.e_lfanew) + sizeof(nt_);
        for (unsigned i = 0; i < nt_.FileHeader.NumberOfSections; ++i) {
            const auto section = At<IMAGE_SECTION_HEADER>(start + i * sizeof(IMAGE_SECTION_HEADER));
            if (section.PointerToRawData > bytes_.size() || section.SizeOfRawData > bytes_.size() - section.PointerToRawData ||
                section.VirtualAddress > nt_.OptionalHeader.SizeOfImage ||
                section.Misc.VirtualSize > nt_.OptionalHeader.SizeOfImage - section.VirtualAddress)
                throw std::runtime_error("Invalid PE section extent");
            sections_.push_back(section);
        }
    }
    static FileImage Open(const std::filesystem::path& path) {
        std::ifstream input(path, std::ios::binary | std::ios::ate);
        if (!input) throw std::runtime_error("Could not open game binary: " + path.string());
        const auto size = input.tellg();
        if (size <= 0 || size > 512 * 1024 * 1024) throw std::runtime_error("Invalid game binary size");
        std::vector<unsigned char> bytes(static_cast<std::size_t>(size));
        input.seekg(0);
        if (!input.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size())))
            throw std::runtime_error("Could not read complete game binary");
        return FileImage(std::move(bytes));
    }
    const IMAGE_NT_HEADERS64& Headers() const noexcept { return nt_; }
    const unsigned char* Rva(std::uint32_t rva, std::size_t size) const {
        const unsigned char* found = nullptr;
        for (const auto& section : sections_) {
            if (rva < section.VirtualAddress) continue;
            const auto offset = rva - section.VirtualAddress;
            if (offset > section.SizeOfRawData || size > section.SizeOfRawData - offset) continue;
            if (found) throw std::runtime_error("Ambiguous PE section mapping");
            found = bytes_.data() + section.PointerToRawData + offset;
        }
        if (!found) throw std::runtime_error("Expected RVA has no complete file mapping");
        return found;
    }
    template<class T> T Value(std::uint32_t rva) const {
        T result{};
        std::memcpy(&result, Rva(rva, sizeof(T)), sizeof(T));
        return result;
    }
    template<std::size_t N> void Expect(std::uint32_t rva, const std::array<unsigned char, N>& expected, const char* name) const {
        if (std::memcmp(Rva(rva, N), expected.data(), N))
            throw std::runtime_error(std::string("Game binding mismatch: ") + name);
    }
};

inline void CheckGameFiles(const std::filesystem::path& clientPath, const std::filesystem::path& enginePath) {
    using namespace build14201;
    const auto client = FileImage::Open(clientPath);
    const auto engine = FileImage::Open(enginePath);
    const auto headerMatches = [](const FileImage& image, DWORD timestamp, DWORD size) {
        return image.Headers().FileHeader.TimeDateStamp == timestamp && image.Headers().OptionalHeader.SizeOfImage == size;
    };
    if (!headerMatches(client, ClientTimestamp, ClientImageSize) || !headerMatches(engine, EngineTimestamp, EngineImageSize))
        throw std::runtime_error("Game version mismatch: this build requires the verified CS2 1.42.0.1 binaries");
    client.Expect(FrameStageNotify, FramePrologue, "FrameStageNotify");
    client.Expect(InitializeAttributes, AttributePrologue, "InitializeAttributes");
    client.Expect(SetAttributeByName, SetAttributePrologue, "SetAttributeByName");
    client.Expect(SetMeshGroupMask, MeshPrologue, "SetMeshGroupMask");
    client.Expect(RefreshWeapon, RefreshWeaponPrologue, "RefreshWeapon");
    client.Expect(InvalidateMaterials, InvalidateMaterialsPrologue, "InvalidateMaterials");
    client.Expect(SetModel, SetModelPrologue, "SetModel");
    client.Expect(UpdateSubclass, SubclassPrologue, "UpdateSubclass");
    engine.Expect(LoopbackBranch, LoopbackBranchBytes, "LoopbackBranch");
    if (client.Value<std::uint64_t>(ClientVtable + FrameStageSlot * sizeof(std::uint64_t)) !=
            client.Headers().OptionalHeader.ImageBase + FrameStageNotify)
        throw std::runtime_error("Game interface table mismatch");
    // BuildNumber is initialized from steam.inf after the engine starts.
    // CS2Bindings checks its runtime value before installing the integration.
}
} // namespace cs2
