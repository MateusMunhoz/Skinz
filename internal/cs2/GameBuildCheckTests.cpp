#include "GameBuildCheck.hpp"
#include <iostream>

namespace {
void Check(bool value, const char* message) { if (!value) throw std::runtime_error(message); }
template<class T> void Put(std::vector<unsigned char>& bytes, std::size_t offset, const T& value) {
    std::memcpy(bytes.data() + offset, &value, sizeof(value));
}
std::vector<unsigned char> Fixture() {
    std::vector<unsigned char> bytes(0x400);
    IMAGE_DOS_HEADER dos{}; dos.e_magic = IMAGE_DOS_SIGNATURE; dos.e_lfanew = 0x80;
    IMAGE_NT_HEADERS64 nt{}; nt.Signature = IMAGE_NT_SIGNATURE;
    nt.FileHeader.Machine = IMAGE_FILE_MACHINE_AMD64;
    nt.FileHeader.NumberOfSections = 1;
    nt.FileHeader.SizeOfOptionalHeader = sizeof(IMAGE_OPTIONAL_HEADER64);
    nt.OptionalHeader.Magic = IMAGE_NT_OPTIONAL_HDR64_MAGIC;
    nt.OptionalHeader.SizeOfImage = 0x2000;
    nt.OptionalHeader.SizeOfHeaders = 0x200;
    IMAGE_SECTION_HEADER section{};
    section.VirtualAddress = 0x1000; section.Misc.VirtualSize = 0x200;
    section.PointerToRawData = 0x200; section.SizeOfRawData = 0x200;
    Put(bytes, 0, dos); Put(bytes, 0x80, nt); Put(bytes, 0x80 + sizeof(nt), section);
    Put(bytes, 0x210, std::uint32_t{0x12345678});
    return bytes;
}
template<class F> void Reject(F operation, const char* message) {
    try { operation(); } catch (const std::runtime_error&) { return; }
    throw std::runtime_error(message);
}
}
int main() {
    try {
        auto bytes = Fixture();
        cs2::FileImage image(bytes);
        Check(image.Value<std::uint32_t>(0x1010) == 0x12345678, "RVA was treated as a file offset");
        Reject([&] { image.Value<std::uint64_t>(0x11FC); }, "Read crossed section boundary");
        Reject([&] { image.Value<unsigned char>(0x2000); }, "Unmapped RVA was accepted");
        Reject([&] { image.Expect(0x1010, std::array<unsigned char, 4>{0, 0, 0, 0}, "fixture"); },
               "Changed function fingerprint was accepted");
        bytes.resize(0x90);
        Reject([&] { cs2::FileImage truncated(bytes); }, "Truncated PE was accepted");
        bytes = Fixture(); Put(bytes, 0x84, std::uint16_t{IMAGE_FILE_MACHINE_I386});
        Reject([&] { cs2::FileImage wrongMachine(bytes); }, "x86 PE was accepted");
        bytes = Fixture();
        Put(bytes, 0x80 + sizeof(IMAGE_NT_HEADERS64) + offsetof(IMAGE_SECTION_HEADER, PointerToRawData), std::uint32_t{0x300});
        Reject([&] { cs2::FileImage invalidExtent(bytes); }, "Section extended beyond file");
        std::cout << "File compatibility parser checks passed\n";
        return 0;
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
